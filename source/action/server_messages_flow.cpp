// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/server_messages_flow.hpp"

#if __has_include(<lantern/rich_messages.hpp>)   // an app without it compiles this file to nothing

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/ui/hooks.hpp>
#include <aurore/cadran/ui/live_prefs.hpp>
#include <aurore/cadran/util/text.hpp>

#include "action/message_flow.hpp"
#include "action/notices.hpp"
#include "action/sharing_flow.hpp"
#include "activity/message_settings_activity.hpp"
#include "activity/server_messages_activity.hpp"
#include "core/platform.h"
#include "core/sysinfo.h"
#include "kit_text.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/server_messages.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "ui/wait_ui.hpp"
#include "util/klog.hpp"
#include "util/seen_messages.hpp"

namespace server_messages_flow
{

namespace
{
using lantern_kit::Server;
using rich_message::Button;
using server_space::Got;
using Clock = std::chrono::steady_clock;

constexpr auto LOOK_EVERY = std::chrono::minutes(5);
constexpr auto RETRY = std::chrono::minutes(1);   // look(), after no answer
constexpr int  CONVERSATION_EVERY = 45;           // seconds, while it is the screen in use
// Two toasts of message_flow are a minute apart, the second one put off by
// itself, over whatever is there then: what comes sooner waits here.
constexpr auto SHOW_EVERY = std::chrono::seconds(90);

// An image read with the messages that ask for it, so that a poster opens at
// once: over the screen that was looked at, not one opened meanwhile.
struct Images
{
    std::mutex                                                  lock;
    std::optional<std::pair<std::string, std::vector<uint8_t>>> ready;
};

struct State   // of a server
{
    unsigned                           turn = 0;          // an answer asked for before a change is dropped
    bool                               offered = false;   // it has messages for this console
    bool                               again = false;     // and would, once signed in to again
    bool                               asked = false;     // signed in to again, its answer awaited: the line stays
    bool                               asking = false;    // a look is under way
    bool                               answered = false;
    std::optional<Clock::time_point>   looked;
    std::vector<server_space::Message> messages;          // the newest, sanitized
    std::optional<bool>                views;             // the account's agreement; absent: not asked
    std::shared_ptr<server_messages::Shelf> shelf = std::make_shared<server_messages::Shelf>();
    std::shared_ptr<Images>            images = std::make_shared<Images>();
    std::vector<std::function<void()>> changed;           // whom the look under way answers
};

App                              s_app;
bool                             s_started = false;
std::map<std::string, State>     s_states;   // by the server's id
unsigned                         s_turns = 0;
std::optional<Clock::time_point> s_shown_at;
bool                             s_waiting = false;   // messages came that show() was not given yet
bool                             s_opening = false;   // the first looks are under way: a poster may come of them
std::mutex                       s_seen_lock;         // seen_messages' file

std::vector<Server> servers() { return s_app.servers ? s_app.servers() : std::vector<Server>(); }

State& state_of(const std::string& id)
{
    const auto [it, made] = s_states.try_emplace(id);
    if (made) it->second.turn = ++s_turns;
    return it->second;
}
// `id`'s as long as nothing changed since `turn`; else nullptr.
State* still(const std::string& id, unsigned turn)
{
    const auto it = s_states.find(id);
    return it != s_states.end() && it->second.turn == turn ? &it->second : nullptr;
}

// Runs `call` with the server as servers.json has it now and a world of its
// own; `none` when there is no way to it. Blocks, off the UI thread.
template <class T, class Call>
T with_server(const std::string& id, T none, Call call)
{
    const auto          all = servers();
    const Server* const server = lantern_kit::find_server(all, id);
    if (!server) return none;
    const lantern_kit::SignInWorld world = lantern_kit::make_world();
    if (!world.problem.empty()) {
        klog::warn("messages", "no connection to a server: {}", world.problem);
        return none;
    }
    return call(server_messages::With{ *server, *world.env, *world.store });
}

// ------------------------------------------------------------ what was seen

// Changes what is kept to be said; the ids left there. Off the UI thread.
std::vector<std::string> keep_seen(const std::string& uid, const std::function<bool(seen_messages::Kept&)>& change)
{
    const std::lock_guard hold(s_seen_lock);
    seen_messages::Kept   kept = seen_messages::load(uid);
    std::string           why;
    if (change(kept) && !seen_messages::save(kept, &why)) klog::warn("messages", "what was seen is not kept: {}", why);
    return kept.ids;
}

void say_seen(const std::string& id, const std::string& uid, const std::vector<std::string>& ids)
{
    if (ids.empty()) return;
    using server_messages::Told;
    const Told told = with_server(id, Told::NOT_YET, [&](const server_messages::With& with) { return server_messages::say_seen(with, ids); });
    if (told == Told::NOT_YET) return klog::debug("messages", "{} seen message(s) to say later", ids.size());
    (void)keep_seen(uid, [&](seen_messages::Kept& k) { return told == Told::YES ? seen_messages::said(k, ids) : seen_messages::agree(k, false); });
}

// ------------------------------------------------------------ what a message may do

void guarded(std::function<void()> then)
{
    if (s_app.guard) s_app.guard(std::move(then));
    else then();
}

server_space::Server known(const Server& server)
{
    server_space::Server s;
    if (s_app.known) s = s_app.known(server);
    if (s.address.empty()) s.address = text::short_url(server.lan_url.empty() ? server.wan_url : server.lan_url);
    if (s.name.empty()) s.name = server.name.empty() ? s.address : server.name;
    server_space::sanitize(&s);
    return s;
}

void open_settings(const Server& server)
{
    MessageSettingsActivity::Service service;
    service.server = server.uid;   // what the apps have in common: `id` is each one's own
    service.name   = known(server).name;
    service.views  = state_of(server.id).views;
    service.share_views = [id = server.id, uid = server.uid, turn = state_of(server.id).turn](bool on, std::string* why) {
        const bool done = with_server(id, false, [&](const server_messages::With& with) { return server_messages::share_views(with, on, why); });
        if (!done) return false;
        (void)keep_seen(uid, [on](seen_messages::Kept& k) { return seen_messages::agree(k, on); });
        aurore::sync([id, turn, on]() {
            if (State* s = still(id, turn)) s->views = on;
        });
        return true;
    };
    aurore::Application::pushActivity(new MessageSettingsActivity(std::move(service)));
}

message_view::Host host_of(const Server& server)
{
    const State&       state = state_of(server.id);
    message_view::Host h;
    h.server = server.uid;
    h.image  = [id = server.id, shelf = state.shelf, images = state.images](const rich_message::Image& which) -> std::optional<std::vector<uint8_t>> {
        {
            const std::lock_guard hold(images->lock);
            if (images->ready && images->ready->first == which.id) return images->ready->second;
        }
        return with_server(id, std::optional<std::vector<uint8_t>>(),
                           [&](const server_messages::With& with) { return server_messages::image(with, *shelf, which); });
    };
    if (s_app.can && s_app.press) {
        h.can   = [server](const Button& b) { return s_app.can(server, b); };
        h.press = [server](const Button& b) { s_app.press(server, b); };
    }
    h.answer = [id = server.id, turn = state.turn](const std::string& message, const std::string& choice, std::string* why) {
        const bool done = with_server(id, false, [&](const server_messages::With& with) { return server_messages::answer(with, message, choice, why); });
        klog::info("messages", "a message's question answered: {}", done);
        if (done)
            aurore::sync([id, turn, message, choice]() {
                State* s = still(id, turn);
                if (!s) return;
                for (server_space::Message& m : s->messages)
                    for (Button& b : m.parts.buttons)
                        if (m.id == message && b.kind == Button::Kind::ANSWER) b.chosen = choice;
            });
        return done;
    };
    if (s_app.guard) h.guard = guarded;
    if (s_app.stop_targeting) h.stop_targeting = [server]() { s_app.stop_targeting(server); };
    h.seen = [id = server.id, uid = server.uid](const std::string& message) {
        ui::in_background("Message seen", [id, uid, message]() {
            say_seen(id, uid, keep_seen(uid, [&](seen_messages::Kept& k) { return seen_messages::saw(k, message); }));
        });
    };
    h.settings = [server]() { guarded([server]() { open_settings(server); }); };
    return h;
}

// ------------------------------------------------------------ what tells of them

bool free_to_show()
{
    aurore::Activity* main = ui::main_screen();
    const auto&       in_focus = ui::hooks::get().in_focus;
    if (!main || !ui::on_top(main) || (in_focus && !in_focus())) return false;
    return !s_app.may_show || s_app.may_show();
}

bool playing()
{
    SysInfo sys = {};
    sysinfo_get(&sys);
    return sys.applet_mode && platform_game_open(nullptr);
}

void show(bool opening)
{
    if (!s_waiting) return;
    std::vector<message_flow::Source> sources;
    for (const Server& server : servers())
        if (const State& s = state_of(server.id); !s.messages.empty())
            sources.push_back({ known(server), host_of(server), s.messages, [server]() { open(server); } });
    if (sources.empty()) return;
    if (!free_to_show()) return klog::debug("messages", "held back: another screen, or the app is busy");
    if (s_shown_at && Clock::now() - *s_shown_at < SHOW_EVERY) return;
    if (playing()) return klog::debug("messages", "held back: a game is open");
    s_waiting  = false;
    s_shown_at = Clock::now();
    message_flow::show(std::move(sources), opening);
}

// The banner goes, and a toast to come; what is still to say comes with the
// next tick.
void take_back()
{
    message_flow::show({});
    s_waiting = true;
}

void tell_bell(const Server& server)
{
    const State&      s = state_of(server.id);
    const std::string notice = NOTICE + server.id, notice_again = NOTICE_AGAIN + server.id;
    const std::string to = notices::open_label(kit_text::str("messages/title"));
    if (const int count = unread(server); count > 0) {
        std::string newest;
        for (const server_space::Message& m : s.messages)
            if (m.unread) newest = std::max(newest, std::to_string(m.when) + " " + m.id);
        notices::set(notice, notices::Level::Info, kit_text::str("messages/notice", known(server).name), kit_text::str("messages/unread", count),
                     to, [server]() { open(server); }, newest);
    } else notices::resolved(notice);
    if (s.again && s_app.tell_again)
        notices::set(notice_again, notices::Level::Info, kit_text::str("messages/notice_again", known(server).name),
                     kit_text::str("messages/notice_again_detail"), to, [server]() { open(server); });
    else notices::resolved(notice_again);
}

// What a read of the newest ones says, on the UI thread.
void take(const Server& server, State& state, server_space::Conversation conversation)
{
    server_space::sanitize(&conversation);
    const bool fresh = std::ranges::any_of(conversation.messages, [&](const server_space::Message& m) {
        return m.unread && std::ranges::none_of(state.messages, [&](const server_space::Message& had) { return had.id == m.id; });
    });
    state.messages = std::move(conversation.messages);
    state.offered  = true;
    state.again    = false;
    // Given again when nothing is new too: a banner read on another console goes.
    s_waiting = true;
    klog::debug("messages", "{} known, {} on the bell, something new {}", state.messages.size(), unread(server), fresh);
    tell_bell(server);
}

void name_games(const Server& server, server_space::Conversation& conversation)
{
    if (!s_app.name_of) return;
    for (server_space::Message& m : conversation.messages)
        if (!m.about.empty()) m.about = s_app.name_of(server, m.about);
}

void answered(const Server& server, unsigned turn, const server_messages::Look& got)
{
    State* s = still(server.id, turn);
    if (!s) return;
    s->asking   = false;
    // Waiting for an agreement is not an answer about messages: asked again, and
    // the way to them stays, which leads to the agreement.
    const bool owed = server_space::owes(got.reply.got);
    if (got.reply.got == Got::TERMS_HELD) s->offered = true;
    s->answered = !owed && !server_space::may_pass(got.reply.got);
    if (owed) klog::debug("messages", "not read: {}", server_space::name(got.reply.got));
    s->asked    = false;
    const auto told = std::exchange(s->changed, {});
    if (got.reply.got == Got::OK) {
        server_space::Conversation conversation = got.reply.conversation;
        name_games(server, conversation);
        if (!got.suspended) s->views = got.views;
        take(server, *s, std::move(conversation));
    } else if (s->answered) {   // no right to them, none there, or signed out: nothing stays on the bell
        if (!s->messages.empty()) take_back();
        s->offered = false;
        s->again   = got.again;
        s->messages.clear();
        tell_bell(server);
    }
    for (const auto& fn : told)
        if (fn) fn();
}

void ask(const Server& server)
{
    State& state = state_of(server.id);
    if (state.asking || server.uid.empty()) return;
    state.asking = true;
    state.looked = Clock::now();
    const bool pictured = s_opening && message_flow::settings().of(server.uid).most == rich_message::Display::POSTER;
    ui::in_background("Server messages", [server, pictured, turn = state.turn, shelf = state.shelf, images = state.images]() {
        const server_messages::Look got = with_server(server.id, server_messages::Look{}, [&](const server_messages::With& with) {
            server_messages::Look l = server_messages::look(with, *shelf);
            for (const server_space::Message& m : l.reply.conversation.messages) {
                if (!pictured || !m.unread || !m.parts.image || m.parts.display != rich_message::Display::POSTER) continue;
                if (auto bytes = server_messages::image(with, *shelf, *m.parts.image)) {
                    const std::lock_guard hold(images->lock);
                    images->ready.emplace(m.parts.image->id, std::move(*bytes));
                }
                break;
            }
            return l;
        });
        // The agreement as the server says it is; and what waited for it to answer.
        if (got.reply.got == Got::OK && !got.suspended)
            say_seen(server.id, server.uid, keep_seen(server.uid, [&](seen_messages::Kept& k) { return seen_messages::agree(k, got.views.value_or(false)); }));
        if (ui::quitting()) return;
        aurore::sync([server, turn, got]() {
            answered(server, turn, got);
            // All the servers at once: one poster, one banner, one toast for them all.
            if (std::ranges::any_of(s_states, [](const auto& s) { return s.second.asking; })) return;
            show(std::exchange(s_opening, false));
        });
    });
}

void read_up_to(const Server& server, State& state, const std::string& id)
{
    const auto it = std::ranges::find(state.messages, id, &server_space::Message::id);
    if (it == state.messages.end()) return;
    for (server_space::Message& m : state.messages)
        if (m.when <= it->when) m.unread = false;
    take_back();
    tell_bell(server);
    ui::refresh_shown_tab();
}

void open_conversation(const Server& server, const std::function<void()>& changed)
{
    klog::info("messages", "the conversation opened");
    const State&                    state = state_of(server.id);
    ServerMessagesActivity::Service service;
    service.server = known(server);
    service.every  = CONVERSATION_EVERY;
    service.host   = host_of(server);
    const auto read = [server, shelf = state.shelf](const std::string& before) {
        server_space::ConversationReply none;
        none.got = Got::UNREACHABLE;
        auto reply = with_server(server.id, none, [&](const server_messages::With& with) { return server_messages::read(with, *shelf, before); });
        if (s_app.name_of && reply.got == Got::OK && !reply.conversation.messages.empty())   // what the app knows is the UI thread's
            if (auto named = ui::from_ui<server_space::Conversation>([server, conversation = reply.conversation]() mutable {
                    name_games(server, conversation);
                    return conversation;
                }))
                reply.conversation = std::move(*named);
        return reply;
    };
    service.load = [read, server, turn = state.turn]() {
        const auto reply = read("");
        if (reply.got == Got::OK && !ui::quitting())
            aurore::sync([conversation = reply.conversation, server, turn]() {
                if (State* s = still(server.id, turn)) take(server, *s, conversation);
            });
        return reply;
    };
    service.older = read;
    service.send = [id = server.id](const server_space::Draft& draft) {
        server_space::SendReply r;
        r.sent = server_space::Sent::UNREACHABLE;
        return with_server(id, r, [&](const server_messages::With& with) { return server_messages::send(with, draft); });
    };
    service.mark_read = [server, turn = state.turn](const std::string& id) {
        const bool done = with_server(server.id, false, [&](const server_messages::With& with) { return server_messages::mark_read(with, id); });
        if (done && !ui::quitting())
            aurore::sync([id, server, turn]() {
                if (State* s = still(server.id, turn)) read_up_to(server, *s, id);
            });
        return done;
    };
    service.remove = [server, turn = state.turn](const std::string& id, std::string* why) {
        const bool done = with_server(server.id, false, [&](const server_messages::With& with) { return server_messages::remove(with, id, why); });
        if (done && !ui::quitting())
            aurore::sync([id, server, turn]() {
                State* s = still(server.id, turn);
                if (!s) return;
                std::erase_if(s->messages, [&](const server_space::Message& m) { return m.id == id; });
                take_back();
                tell_bell(server);
            });
        return done;
    };
    if (s_app.sign_in_again) service.sign_in_again = [server, changed]() { s_app.sign_in_again(server, changed); };
    service.agreement      = sharing_flow::agreement_of(server);
    service.host.agreement = service.agreement;
    aurore::Application::pushActivity(new ServerMessagesActivity(std::move(service)));
}
}   // namespace

void start(App app)
{
    s_app     = std::move(app);
    s_started = true;
    s_opening = true;
    lantern_kit::set_language(live_prefs::locale());
    const auto all = servers();
    klog::debug("messages", "start: {} server(s) to ask", all.size());
    for (const Server& server : all) ask(server);
    if (std::ranges::none_of(s_states, [](const auto& s) { return s.second.asking; })) s_opening = false;
}

void tick()
{
    if (!s_started) return;
    lantern_kit::set_language(live_prefs::locale());   // changed in the preferences: the main screen is made again, then ticks
    if (!s_opening) show(false);
    for (const Server& server : servers()) {
        tell_bell(server);   // the day's summary, or the settings, count others
        const State& s = state_of(server.id);
        if (!s.looked || Clock::now() - *s.looked >= LOOK_EVERY) ask(server);
    }
}

void refresh(const Server& server, std::function<void()> done)
{
    const auto all = servers();
    if (!s_started || server.uid.empty() || !lantern_kit::find_server(all, server.id)) return done();
    state_of(server.id).changed.push_back(std::move(done));
    ask(server);
}

bool shown(const Server& server)
{
    const auto it = s_states.find(server.id);
    return !server.uid.empty() && it != s_states.end() && (it->second.offered || it->second.again || it->second.asked);
}

bool again(const Server& server)
{
    const auto it = s_states.find(server.id);
    return it != s_states.end() && it->second.again;
}

int unread(const Server& server)
{
    const auto it = s_states.find(server.id);
    if (it == s_states.end() || !it->second.offered) return 0;
    message_flow::Source source;
    source.host.server = server.uid;
    source.messages    = it->second.messages;
    return message_flow::counted(source);
}

void look(const Server& server, std::function<void()> changed)
{
    State& s = state_of(server.id);
    if (s.answered || (s.looked && !s.asking && Clock::now() - *s.looked < RETRY)) return;
    if (!s.asking) ask(server);
    if (s.asking && s.changed.empty()) s.changed.push_back(std::move(changed));
}

void settings(const lantern_kit::Server& server)
{
    guarded([server]() { open_settings(server); });
}

void open(const Server& server, std::function<void()> changed)
{
    guarded([server, changed = std::move(changed)]() { open_conversation(server, changed); });
}

void forget(const Server& server)
{
    klog::debug("messages", "all of a server forgotten: it or its access changed");
    const bool line = shown(server);
    // Whoever waits for the look under way is answered: its answer is dropped.
    const auto waiting = std::exchange(state_of(server.id).changed, {});
    s_states.erase(server.id);
    state_of(server.id).asked = line;
    for (const auto& fn : waiting)
        if (fn) fn();
    take_back();
    tell_bell(server);
    if (!server.uid.empty())
        ui::in_background("Seen messages", [uid = server.uid]() {
            const std::lock_guard hold(s_seen_lock);
            seen_messages::forget(uid);
        });
}

}   // namespace server_messages_flow

#endif   // the Lantern SDK's rich messages
