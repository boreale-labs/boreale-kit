// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/maintenance_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <algorithm>
#include <chrono>
#include <format>
#include <map>
#include <set>
#include <utility>

#include <aurore.hpp>

#include "action/lantern_sign_in_flow.hpp"
#include "action/notices.hpp"
#include "core/local_time.h"
#include "kit_text.hpp"
#include "lantern_kit/maintenance.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/listeners.hpp"
#include "view/maintenance_text.hpp"

namespace maintenance_flow
{
namespace
{
using lantern_kit::Server;
using maintenance::Said;
using Clock = std::chrono::steady_clock;

constexpr int     PULSE_MS = 2000;        // while a maintenance is known
constexpr int64_t SOON = 15 * 60;         // before it begins, a word
constexpr int     SPREAD = 60;            // seconds over which the consoles look whether it began
constexpr auto    SILENT = std::chrono::seconds(60);   // after no answer

struct State
{
    std::optional<Said>              told;      // as the listeners and the bell have it
    bool                             closed = false;
    bool                             warned = false;    // shortly before
    bool                             asking = false;
    std::optional<Clock::time_point> next;      // not asked again before
    std::vector<std::function<void(bool)>> waiting;   // of check()
};

App                          s_app;
bool                         s_started = false, s_pulsing = false;
std::map<std::string, State> s_states;   // by uid
Listeners                    s_listeners;

int64_t now()
{
    u64 posix = 0;
    time_local_now(&posix, nullptr);
    return (int64_t)posix;
}

std::vector<Server> servers() { return s_app.servers ? s_app.servers() : std::vector<Server>(); }

std::string name_of(const Server& s) { return s.name.empty() ? s.lan_url.empty() ? s.wan_url : s.lan_url : s.name; }

void tell_bell(const Server& server, const State& state)
{
    const std::string id = NOTICE + server.id;
    if (!state.told) return notices::resolved(id);
    std::function<void()> see;
    if (s_app.see) see = [server]() { s_app.see(server); };
    // Read once, told again when it moves or begins; not at each wording of the time.
    const std::string print = std::format("{} {} {}", state.closed ? "now" : "planned", state.told->start, state.told->end);
    notices::set(id, notices::Level::Info, kit_text::str(state.closed ? "maintenance/title" : "maintenance/planned_title", name_of(server)),
                 maintenance_text::phrase_and_quote(*state.told), see ? s_app.see_label : "", see, print);
}

// What is known of `server`, compared with what was told; true when it changed.
bool look(const Server& server)
{
    if (server.uid.empty()) return false;
    State&     state = s_states[server.uid];
    const auto said = lantern_kit::maintenance::said(server.uid);
    const bool closed = lantern_kit::maintenance::closed(server.uid);
    if (said == state.told && closed == state.closed) return false;
    const bool was = std::exchange(state.closed, closed);
    if (!said || !state.told || said->start != state.told->start) state.warned = false;
    state.told = said;
    if (closed && !was) klog::info("lantern", "maintenance: what needs the server waits");
    if (was && !closed) {
        klog::info("lantern", "maintenance: over, what waited goes on");
        ui::notify(kit_text::str("maintenance/over", name_of(server)), ui::Toast::Done);
    }
    klog::debug("lantern", "maintenance: known {}, closed {}, start {}, end {}", said.has_value(), closed, said ? said->start : 0, said ? said->end : 0);
    tell_bell(server, state);
    return true;
}

bool look_all()
{
    bool changed = false;
    for (const Server& s : servers()) changed |= look(s);
    if (changed) s_listeners.notify();
    return changed;
}

void pulse();

// The handshake read signed in, off the UI thread.
void ask(const Server& server)
{
    State& state = s_states[server.uid];
    if (state.asking) return;
    state.asking = true;
    klog::debug("lantern", "maintenance: asking the server where it is");
    ui::in_background("Maintenance", [server]() {
        const lantern_kit::SignInWorld world = lantern_kit::make_world();
        bool                           silent = true;
        if (world.problem.empty()) {
            const auto to = lantern_kit::connect(server, *world.env, *world.store);
            silent = to.status == lantern_kit::Status::Failed && !to.suspended;
        } else klog::warn("lantern", "maintenance: no transport: {}", world.problem);
        if (ui::quitting()) return;
        aurore::sync([server, silent]() {
            State& known = s_states[server.uid];
            known.asking = false;
            known.next   = Clock::now() + (silent ? SILENT : std::chrono::seconds(10));
            look_all();
            const bool closed = known.closed;
            for (const auto& done : std::exchange(known.waiting, {})) {
                if (closed)
                    ui::notify(kit_text::str("maintenance/still", name_of(server)));
                done(!closed);
            }
            pulse();
        });
    });
}

// Whether it is time to ask `server` where it is.
bool due(const Server& server, const State& state)
{
    if (!state.told || state.asking || (state.next && Clock::now() < *state.next)) return false;
    if (const auto left = lantern_kit::maintenance::due(server.uid)) return left->count() == 0;
    // Planned: whether it began, not all the consoles in the same second.
    const int64_t mine = (int64_t)(std::hash<std::string>()(server.id) % SPREAD);
    return !state.told->active && state.told->start && now() >= state.told->start + mine;
}

void warn_soon(const Server& server, State& state)
{
    if (!state.told || state.warned || state.closed || !maintenance::ahead(*state.told, now()) || state.told->start - now() > SOON) return;
    state.warned = true;
    klog::info("lantern", "maintenance: begins in {} s, said", state.told->start - now());
    ui::notify(kit_text::str("maintenance/soon", name_of(server), maintenance_text::moment(state.told->start)));
}

// Every other second while one is known: another call may have learned that it is over.
void beat()
{
    s_pulsing = false;
    if (ui::quitting()) return;
    look_all();
    for (const Server& s : servers()) {
        const auto it = s_states.find(s.uid);
        if (it == s_states.end()) continue;
        warn_soon(s, it->second);
        if (due(s, it->second)) ask(s);
    }
    pulse();
}

void pulse()
{
    const bool any = std::ranges::any_of(s_states, [](const auto& s) { return s.second.told.has_value(); });
    if (s_pulsing || !any) return;
    s_pulsing = true;
    aurore::delay(PULSE_MS, []() { beat(); });
}
}   // namespace

void start(App app)
{
    s_app     = std::move(app);
    s_started = true;
    lantern_kit::maintenance::set_clock(now);
    lantern_kit::maintenance::set_words([](const Said& s) { return maintenance_text::back_and_quote(s); });
    klog::debug("lantern", "maintenance: watched for {} server(s)", servers().size());
    tick();
}

void tick()
{
    if (!s_started) return;
    // A server removed, or signed out of: its entry goes, and what was known of it.
    const auto all = servers();
    for (auto it = s_states.begin(); it != s_states.end();) {
        const bool there = std::ranges::any_of(all, [&](const Server& s) { return s.uid == it->first; });
        it = there || it->second.asking ? std::next(it) : s_states.erase(it);
    }
    std::set<std::string> ids;
    for (const Server& s : all) ids.insert(NOTICE + s.id);
    for (const notices::Entry& e : notices::list())
        if (e.item.id.starts_with(NOTICE) && !ids.contains(e.item.id)) notices::resolved(e.item.id);
    look_all();
    pulse();
    lantern_sign_in_flow::tell_due();
}

void say_again()
{
    for (const Server& s : servers())
        if (const auto it = s_states.find(s.uid); it != s_states.end() && it->second.told) tell_bell(s, it->second);
}

int  listen(std::function<void()> fn) { return s_listeners.listen(std::move(fn)); }
void unlisten(int id) { s_listeners.unlisten(id); }

bool                closed(const Server& server) { return lantern_kit::maintenance::closed(server.uid); }
std::optional<Said> said(const Server& server) { return lantern_kit::maintenance::said(server.uid); }

std::string sentence(const Server& server)
{
    const auto s = said(server);
    return s ? maintenance_text::phrase(*s) : "";
}

std::string sentence_and_words(const Server& server)
{
    const auto s = said(server);
    return s ? maintenance_text::phrase_and_quote(*s) : "";
}

void check(const Server& server, std::function<void(bool)> done)
{
    klog::info("lantern", "maintenance: asked again by the person");
    if (server.uid.empty()) {
        if (done) done(true);
        return;
    }
    State& state = s_states[server.uid];
    state.waiting.push_back(done ? std::move(done) : [](bool) {});
    ask(server);
}

}   // namespace maintenance_flow

#endif   // the Lantern SDK
