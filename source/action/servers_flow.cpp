// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/servers_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <algorithm>
#include <chrono>
#include <map>
#include <utility>

#include <aurore.hpp>

#include "action/clear_warning.hpp"
#include "action/companion_flow.hpp"
#include "action/lantern_find_flow.hpp"
#include "action/lantern_sign_in_flow.hpp"
#include "action/maintenance_flow.hpp"
#include "action/sharing_flow.hpp"
#include "activity/server_page_activity.hpp"
#include "activity/servers_activity.hpp"
#include "kit_text.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/server.hpp"
#include "lantern_kit/server_probe.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "util/clear_link.hpp"
#include "util/klog.hpp"
#include "util/listeners.hpp"

using lantern_kit::Server;
using server_list::Reach;
using server_list::Seen;
using server_list::State;

namespace servers_flow
{
namespace
{
using Clock = std::chrono::steady_clock;

struct Kept
{
    Seen              seen;
    std::string       uid;          // the access it was asked with
    Clock::time_point at{};
    bool              asking = false;
    bool              old = false;  // asked again at the next look(), shown meanwhile
    unsigned          turn = 0;     // an answer asked for before a change is dropped
};

App                         s_app;
std::map<std::string, Kept> s_kept;   // by server id (UI thread)
Listeners                   s_listeners;

constexpr size_t NAMED = 2;   // the names the line that opens the list has room for

std::string name_of(const Server& s) { return server_list::name_of(s.name, s.lan_url, s.wan_url); }

std::optional<Server> find(const std::string& id)
{
    const auto all = lantern_kit::load_servers();
    if (const Server* s = lantern_kit::find_server(all, id)) return *s;
    return std::nullopt;
}

void told()
{
    s_listeners.notify();
    if (s_app.changed) s_app.changed();
}

// Whether it answers and as whom, then what is shared with it. Off the UI thread.
Seen read(const Server& server, const std::optional<sharing_flow::App>& app, bool* stopped_elsewhere)
{
    Seen seen;
    const lantern_kit::SignInWorld world = lantern_kit::make_world();
    if (!world.problem.empty()) {
        klog::warn("servers", "no connection to a server: {}", world.problem);
        seen.reach  = Reach::SILENT;
        seen.detail = world.problem;
        return seen;
    }
    seen = lantern_kit::probe(server, *world.env, *world.store);
    if (!app || seen.reach != Reach::ONLINE) return seen;
    const sharing::State shared = sharing_flow::read(server, *app);
    seen.sharing_read  = shared.got == server_space::Got::OK;
    seen.offers_sharing = !shared.on.empty() || shared.offer != sharing::Offer::NONE;
    for (const sharing::Item item : sharing::ITEMS) seen.shared += shared.on.has(item);
    seen.owes      = !sharing::owed(shared).empty();
    seen.held      = shared.held;
    seen.held_from = shared.held_from;
    seen.sharing_required = !shared.required.empty();
    seen.sharing_proposed = !shared.proposed.empty();
    if (shared.away) seen.reach = Reach::AWAY;   // stopped elsewhere, seen by this very read
    *stopped_elsewhere = shared.stopped_elsewhere;
    return seen;
}

void ask(const Server& server)
{
    Kept& kept  = s_kept[server.id];
    kept.asking = true;
    kept.old    = false;
    kept.uid    = server.uid;
    const unsigned turn = ++kept.turn;
    klog::verbose("servers", "a server asked");
    std::optional<sharing_flow::App> app;
    if (const sharing_flow::App* mine = sharing_flow::app()) app = *mine;
    ui::in_background("Lantern server", [server, app = std::move(app), turn]() {
        bool       stopped = false;
        const Seen got = read(server, app, &stopped);
        if (ui::quitting()) return;
        aurore::sync([server, got, stopped, turn]() {
            const auto it = s_kept.find(server.id);
            if (it == s_kept.end() || it->second.turn != turn) {
                klog::debug("servers", "an answer of before a change dropped");
                return;
            }
            it->second.asking = false;
            it->second.seen   = got;
            it->second.at     = Clock::now();
            const State now = server_list::state_of(!server.uid.empty(), got);
            klog::info("servers", "a server: {}{}{}", server_list::name(now), got.detail.empty() ? "" : ", ", got.detail);
            if (stopped)
                ui::notice("shield", ui::Check::Warn, kit_text::str("terms/stopped_elsewhere"), kit_text::str("terms/stopped_elsewhere_text", name_of(server)));
            maintenance_flow::tick();   // what the answer said of one is told now
            told();
        });
    });
}

void add_accepted(const std::string& name, const server_address::Address& address, bool keep,
                  std::function<void(const std::string&)> done);

// The warning first for an address without encryption, then the server.
void add(const std::string& name, const server_address::Address& address, std::function<void(const std::string&)> done)
{
    if (!address.plain) return add_accepted(name, address, false, std::move(done));
    clear_warning::server(address.url, [name, address, done = std::move(done)](bool keep) { add_accepted(name, address, keep, done); });
}

// Keeps a server at `address` and signs in to it; one already there is opened instead.
void add_accepted(const std::string& name, const server_address::Address& address, bool keep,
                  std::function<void(const std::string&)> done)
{
    std::vector<Server> all = lantern_kit::load_servers();
    for (const Server& s : all)
        if (lantern_kit::same_origin(s.lan_url, address.url) || lantern_kit::same_origin(s.wan_url, address.url)) {
            klog::info("servers", "a server at this address is on the list already");
            ui::notify(kit_text::str("servers/already", name_of(s)));
            if (done) done(s.id);
            return;
        }
    Server s;
    s.id   = lantern_kit::new_server_id();
    s.name = name;   // none: signing in gives it the one the server has
    (address.lan ? s.lan_url : s.wan_url) = address.url;
    if (keep) s.clear_ok = clear_link::endpoint(address.url);
    if (!change([&](std::vector<Server>& servers) {
            servers.push_back(s);
            return true;
        }))
        return;
    klog::info("servers", "a server added: {} now", all.size() + 1);
    told();
    // It stays on the list whether signed in or not: its page says which, and removes it.
    sign_in(s, [id = s.id, done = std::move(done)](bool) {
        if (done) done(id);
    });
}

// The other servers that this one's host names: asked here, not only on the bell.
void ask_companions(const Server& server)
{
    companion_flow::ask(server, []() { told(); });   // one may have been added
}

bool may_add()
{
    if (ui::refuse_read_only() || !allowed()) return false;
    if (lantern_kit::load_servers().size() < lantern_kit::MAX_SERVERS) return true;
    klog::warn("servers", "no more than {} servers", lantern_kit::MAX_SERVERS);
    ui::error(kit_text::str("servers/full", lantern_kit::MAX_SERVERS));
    return false;
}
}   // namespace

void set_app(App app)
{
    s_app = std::move(app);
    klog::debug("servers", "app set: own lines {}, one in use {}", !!s_app.offers, !!s_app.in_use);
}

const App& app() { return s_app; }

bool allowed()
{
    if (!s_app.allowed) return true;
    klog::debug("servers", "asking the app before a server is added or changed");
    if (s_app.allowed()) return true;
    klog::info("servers", "refused by the app");
    return false;
}

void open() { aurore::Application::pushActivity(new ServersActivity()); }

void open_server(const std::string& id)
{
    if (!find(id)) return klog::warn("servers", "no such server to open");
    aurore::Application::pushActivity(new ServerPageActivity(id));
}

settings_lines::Line line()
{
    settings_lines::Line l = settings_lines::opens("sl_servers", "server", kit_text::str("servers/title"), []() {
        const auto               all = lantern_kit::load_servers();
        std::vector<std::string> names;
        for (const Server& s : all)
            if (server_list::wants_action(state(s))) return kit_text::str(server_list::text_key(state(s)));
        for (size_t i = 0; i < all.size() && i < NAMED; i++) names.push_back(name_of(all[i]));
        if (all.size() > NAMED) names.push_back("+" + std::to_string(all.size() - NAMED));
        return all.empty() ? kit_text::str("servers/none") : settings_lines::summary(names);
    }, []() { open(); });
    l.todo = []() {
        const auto all = lantern_kit::load_servers();
        return std::ranges::any_of(all, [](const Server& s) { return server_list::wants_action(state(s)); });
    };
    return l;
}

void add_found(std::function<void(const std::string&)> done)
{
    if (!may_add()) return;
    lantern_find_flow::find([done = std::move(done)](const lantern_find_flow::Picked& server) { add(server.name, { server.url, true }, done); });
}

void add_typed(std::function<void(const std::string&)> done)
{
    if (!may_add()) return;
    lantern_find_flow::type("", [done = std::move(done)](const server_address::Address& address) { add("", address, done); });
}

void sign_in(const Server& server, std::function<void(bool)> done)
{
    if (ui::refuse_read_only() || !allowed()) {
        if (done) done(false);
        return;
    }
    lantern_sign_in_flow::start(server, [id = server.id, done = std::move(done)](bool signed_in) {
        klog::info("servers", "sign-in: {}", signed_in ? "signed in" : "not signed in");
        forget_seen(id);
        const std::optional<Server> fresh = find(id);
        if (signed_in && fresh) {
            if (s_app.signed_in) s_app.signed_in(*fresh);
            // What to share with it first, then the servers it names.
            if (const sharing_flow::App* mine = sharing_flow::app())
                sharing_flow::ask(*fresh, *mine, [server = *fresh]() {
                    forget_seen();
                    ask_companions(server);
                });
            else
                ask_companions(*fresh);
        }
        told();
        if (done) done(signed_in);
    }, s_app.busy);
}

void remove(const Server& server, std::function<void()> confirmed)
{
    if (ui::refuse_read_only() || !allowed()) return;
    ui::confirm_danger(kit_text::str("servers/remove_ask", name_of(server)) + "\n\n" + lantern_sign_in_flow::removal_note(),
                       kit_text::str("servers/remove"), [server, confirmed = std::move(confirmed)]() {
                           if (confirmed) confirmed();
                           lantern_sign_in_flow::leave(server, [server](bool left) {
                               if (!left) return klog::warn("servers", "not removed: still signed in to it");
                               const bool gone = change([&](std::vector<Server>& servers) {
                                   return std::erase_if(servers, [&](const Server& s) { return s.id == server.id; }) > 0;
                               });
                               forget_seen(server.id);
                               if (gone) klog::info("servers", "a server removed");
                               if (gone && s_app.removed) s_app.removed(server);
                               told();
                           });
                       });
}

Seen seen(const Server& server)
{
    const auto it = s_kept.find(server.id);
    // Asked with another access: nothing is known of this one yet.
    return it == s_kept.end() || it->second.uid != server.uid ? Seen{} : it->second.seen;
}

State state(const Server& server)
{
    const std::string& plain = lantern_kit::plain_url(server);
    return server_list::state_of(!server.uid.empty(), seen(server), maintenance_flow::closed(server),
                                 !plain.empty() && !clear_link::allowed(plain));
}

void look()
{
    const auto now = Clock::now();
    for (const Server& s : lantern_kit::load_servers()) {
        if (s.uid.empty()) continue;
        // Nothing is sent to a server without encryption that is not accepted.
        if (state(s) == State::CLEAR) continue;
        const auto it = s_kept.find(s.id);
        if (it != s_kept.end() && it->second.uid == s.uid) {
            const Kept& k = it->second;
            const auto  age = std::chrono::duration_cast<std::chrono::seconds>(now - k.at).count();
            // Agreed to, or refused, since the answer: asked again at once.
            const bool moved = !k.asking && lantern_kit::stays_away(s.uid) != (k.seen.reach == Reach::AWAY);
            if (k.asking || (!k.old && !moved && !server_list::stale(k.seen, age))) continue;
        }
        ask(s);
    }
}

void forget_seen(const std::string& id)
{
    for (auto& [key, kept] : s_kept)
        if (id.empty() || key == id) {
            kept.seen = {};
            kept.uid.clear();
            kept.asking = false;
            kept.turn++;
        }
}

void ask_again(const std::string& id)
{
    const auto it = s_kept.find(id);
    if (it == s_kept.end()) return;
    it->second.old    = true;
    it->second.asking = false;
    it->second.turn++;   // an answer on its way may be of before
}

int  listen(std::function<void()> changed) { return s_listeners.listen(std::move(changed)); }
void unlisten(int id) { s_listeners.unlisten(id); }

bool change(const std::function<bool(std::vector<Server>&)>& how)
{
    if (ui::refuse_read_only()) {
        klog::warn("servers", "not changed: read-only mode");
        return false;
    }
    std::vector<Server> all = lantern_kit::load_servers();
    if (!how(all)) return false;
    std::string why;
    if (lantern_kit::save_servers(all, &why)) return true;
    klog::error("servers", "not saved: {}", why);
    ui::error(kit_text::str("server/not_saved"), why);
    return false;
}

}   // namespace servers_flow

#endif   // the Lantern SDK
