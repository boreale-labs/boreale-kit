// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/sharing_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <chrono>
#include <ctime>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "action/lantern_sign_in_flow.hpp"
#include "action/notices.hpp"
#include "action/servers_flow.hpp"
#include "activity/sharing_ask_activity.hpp"
#include "activity/sharing_choices_activity.hpp"
#include "app_id.h"
#include "core/local_time.h"
#include "kit_app.hpp"
#include "lantern_kit/platform.hpp"
#include "kit_text.hpp"
#include "lantern_kit/session.hpp"
#include "lantern_kit/sharing.hpp"
#include "ui/haptics.hpp"
#include "view/server_card.hpp"
#include "view/sharing_lines.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace sharing_flow
{
namespace
{
using lantern_kit::Sharing;
using lantern_kit::SharingSent;
using sharing::Items;
using sharing::State;

// The console's date; UTC's when it cannot tell its time zone.
std::chrono::year_month_day today()
{
    using namespace std::chrono;
    u64       now = 0;
    LocalTime l = {};
    if (time_local_now(&now, &l)) return year(l.year) / month(l.month) / day(l.day);
    return floor<days>(sys_seconds(seconds(now)));
}

std::shared_ptr<Sharing> desk(const lantern_kit::Server& server, const App& app)
{
    return std::make_shared<Sharing>(server, app.homebrew, app.reads, lantern_kit::make_world, today);
}

server_space::Server shown_as(const lantern_kit::Server& server)
{
    server_space::Server s;
    s.address = text::short_url(server.wan_url.empty() ? server.lan_url : server.wan_url);
    s.name    = server.name.empty() ? s.address : server.name;
    return s;
}

// A yes, or a stop, is worth a document at once.
void send_soon(const lantern_kit::Server& server, const App& app)
{
    ui::in_background("Sharing", [server, app]() { (void)send_if_due(server, app); });
}

std::optional<App> s_app;   // set_app()'s (UI thread)

// What was accepted before a code, by the server's uid, until it is agreed to with it (UI thread).
struct Before
{
    State shown;
    Items yes;
};
std::map<std::string, Before> s_before;

// "This server now asks…": the shared screen over what it requires.
void show_now(const lantern_kit::Server& server, const App& app, std::shared_ptr<Sharing> sharing, const State& state, std::function<void()> over)
{
    klog::info("sharing", "the server asks for more than was agreed to: owed [{}], held {}", sharing::names(sharing::owed(state)), state.held);
    const auto settle = [server, app, sharing, state, over](Items yes, bool refused) {
        ui::in_background("Sharing", [server, app, sharing, state, over, yes, refused]() {
            const sharing::Reply reply = sharing->answer(state, yes);
            // The first document that holds what is required opens the server again:
            // sent before `over`, which asks again what was waiting.
            if (reply.kept && !refused) (void)send_if_due(server, app);
            aurore::sync([server, app, state, over, reply, refused]() {
                const std::string name = shown_as(server).name;
                if (!reply.kept) {
                    ui::haptic(haptics::Event::ERROR);
                    ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, name, reply.detail));
                } else if (refused) {
                    ui::notice("shield", ui::Check::Warn, kit_text::str("terms/refused"), kit_text::str("terms/away", name));
                } else {
                    ui::haptic(haptics::Event::DONE);
                    ui::notify(kit_text::str(state.held ? "terms/back" : "sharing/saved", name), ui::Toast::Done);
                }
                if (reply.kept) tell_stopped();
                if (reply.kept && app.answered) app.answered(server);
                over();
            });
        });
    };
    SharingChoicesActivity::Service s;
    s.server  = shown_as(server);
    s.asked   = state;
    s.terms   = SharingChoicesActivity::Service::Asks::NOW;
    s.allowed = app.allowed;
    s.picked  = [settle](Items yes) { settle(yes, false); };
    s.refused = [settle]() { settle({}, true); };
    aurore::Application::pushActivity(new SharingChoicesActivity(std::move(s)));
}

// `free`: whether the question may come up now. `always`: what the server
// requires is shown even when it was already, or refused (held()).
void ask_when(const lantern_kit::Server& server, App app, std::function<bool()> free, std::function<void()> done, bool always = false)
{
    const auto over = [done = std::move(done)]() {
        if (done) done();
    };
    if (app::read_only() || server.uid.empty()) return over();
    auto sharing = desk(server, app);
    std::optional<Before> before;
    if (const auto it = s_before.find(server.uid); it != s_before.end()) {
        before = std::move(it->second);
        s_before.erase(it);
    }
    ui::in_background("Sharing", [server, app = std::move(app), free = std::move(free), over, sharing, before, always]() {
        State state = sharing->load();
        // Answered before the code: agreed to with the server now, and not asked twice.
        if (before && state.got == server_space::Got::OK) {
            State answered = state;
            answered.ask   = state.ask & before->shown.ask;
            if (!answered.ask.empty()) {
                const sharing::Reply reply = sharing->answer(answered, before->yes);
                klog::info("sharing", "what was accepted before the code is {}: [{}]", reply.kept ? "agreed to" : "not kept", sharing::names(before->yes & answered.ask));
                if (!reply.kept) klog::error("sharing", "the agreement made before the code is not kept: {}", reply.detail);
                state = sharing->load();
            }
        }
        const bool ok = state.got == server_space::Got::OK;
        const bool owes = ok && !sharing::owed(state).empty() && (always || (!state.away && sharing->may_show(sharing::print_of(state))));
        const bool asks = ok && !state.ask.empty() && !owes && sharing::owed(state).empty() && sharing->may_show(sharing::print_of(state));
        if (ui::quitting()) return;
        aurore::sync([server, app, free, over, sharing, state, asks, owes, before]() {
            if (before && state.got == server_space::Got::OK && !(before->yes & state.on).empty()) send_soon(server, app);
            if (state.stopped_elsewhere)
                ui::notice("shield", ui::Check::Warn, kit_text::str("terms/stopped_elsewhere"), kit_text::str("terms/stopped_elsewhere_text", shown_as(server).name));
            if ((!asks && !owes) || !free()) {
                klog::debug("sharing", "no question: {}", asks || owes ? "not the time" : "nothing new to ask");
                return over();
            }
            sharing->shown(sharing::print_of(state));
            if (owes) return show_now(server, app, sharing, state, over);
            SharingAskActivity::Service s;
            s.server  = shown_as(server);
            s.state   = state;
            s.follows = before.has_value();
            s.allowed = app.allowed;
            s.answer  = [sharing](const State& shown, Items yes) { return sharing->answer(shown, yes); };
            s.done    = [server, app, over](bool answered) {
                if (answered) send_soon(server, app);
                over();
            };
            aurore::Application::pushActivity(new SharingAskActivity(std::move(s)));
        });
    });
}
}   // namespace

void set_app(App app)
{
    s_app = std::move(app);
    const size_t away = Sharing::restore_away();
    klog::info("sharing", "app set: reads [{}], {} server(s) not called until their terms are agreed to", sharing::names(s_app->reads), away);
}

const App* app() { return s_app ? &*s_app : nullptr; }

void agreed_before(const std::string& uid, const State& shown, Items yes)
{
    klog::debug("sharing", "accepted before the code: [{}] of [{}]", sharing::names(yes), sharing::names(shown.ask));
    s_before.insert_or_assign(uid, Before{ shown, yes });
}

void held(const lantern_kit::Server& server, App app, std::function<void()> done)
{
    klog::info("sharing", "a server holds this app: what it requires is shown");
    ask_when(server, std::move(app), []() { return true; }, std::move(done), true);
}

server_space::Agreement agreement_of(const lantern_kit::Server& server)
{
    if (!s_app) return {};
    return [server](std::function<void()> done) {
        if (s_app) held(server, *s_app, std::move(done));
    };
}

void ask(const lantern_kit::Server& server, App app, std::function<void()> done)
{
    ask_when(server, std::move(app), []() { return true; }, std::move(done));
}

void ask_at_start(const lantern_kit::Server& server, App app, aurore::Activity* main)
{
    tell_stopped();
    ask_when(server, std::move(app), [main]() { return ui::on_top(main) && ui::claim_start_screen("what a server asks"); }, nullptr);
}

void tell_stopped()
{
    if (!s_app) return;
    static std::set<std::string> told;
    std::set<std::string>        now;
    for (const auto& server : lantern_kit::load_servers()) {
        if (server.uid.empty()) continue;
        const Items off = Sharing::stopped(server.uid);
        if (off.empty()) continue;
        const std::string id = "sharing_stopped." + server.uid;
        now.insert(id);
        notices::set(id, notices::Level::Info, kit_text::str("sharing/notice"),
                     kit_text::str("sharing/notice_text", shown_as(server).name, sharing_lines::titles(off)),
                     notices::open_label(kit_text::str("sharing/title")),
                     [uid = server.uid]() {
                         const auto all = lantern_kit::load_servers();
                         for (const auto& fresh : all)
                             if (fresh.uid == uid && s_app) return open(fresh, *s_app);
                     },
                     sharing::names(off));
    }
    for (const std::string& id : told)
        if (!now.contains(id)) notices::resolved(id);
    told = std::move(now);
}

void open(const lantern_kit::Server& server, App app)
{
    klog::info("sharing", "the setting asked for");
    auto sharing = desk(server, app);
    SharingChoicesActivity::Service s;
    s.server        = shown_as(server);
    s.load          = [sharing]() { return sharing->load(); };
    s.change        = [sharing](const State& shown, Items yes) { return sharing->change(shown, yes); };
    s.changed       = [server, app]() {
        tell_stopped();
        send_soon(server, app);
    };
    s.allowed       = app.allowed;
    s.sign_in_again = [server, app]() {
        if (!servers_flow::allowed()) {
            klog::info("sharing", "not signed in again, the app refused");
            return;
        }
        lantern_sign_in_flow::start(server, [app, id = server.id](bool signed_in) {
            if (!signed_in) return;
            // As it is now: its uid may be new.
            const auto all = lantern_kit::load_servers();
            if (const auto* fresh = lantern_kit::find_server(all, id)) open(*fresh, app);
        });
    };
    aurore::Application::pushActivity(new SharingChoicesActivity(std::move(s)));
}

sharing::State read(const lantern_kit::Server& server, const App& app)
{
    return desk(server, app)->load();
}

sharing::Offer offer(const lantern_kit::Server& server, const App& app)
{
    if (server.uid.empty()) return sharing::Offer::NONE;
    const State state = desk(server, app)->load();
    // Something is on still: there is a setting to stop it.
    return state.on.empty() ? state.offer : sharing::Offer::ASKS;
}

void measured(const lantern_kit::Server& server, const App& app, const lantern::MeasuredDownload& download)
{
    if (app::read_only() || server.uid.empty()) return;
    (void)desk(server, app)->measured(download);
}

SharingSent send_if_due(const lantern_kit::Server& server, const App& app)
{
    const auto sharing = desk(server, app);
    if (app::read_only() || !sharing->due((int64_t)std::time(nullptr))) {
        klog::verbose("sharing", "nothing is due");
        return SharingSent::NOTHING;
    }
    if (app.ready && !app.ready()) {
        klog::debug("sharing", "due, but the app has not read what it sends yet");
        return SharingSent::NOTHING;
    }
    const SharingSent how = sharing->send(APP_NAME, app::version(), app.fill);
    klog::debug("sharing", "of the day: {}", lantern_kit::name(how));
    return how;
}

}   // namespace sharing_flow

#endif   // the Lantern SDK
