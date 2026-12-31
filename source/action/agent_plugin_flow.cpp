// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/agent_plugin_flow.hpp"

#include <aurore.hpp>
#include <functional>
#include <utility>

#include "action/agent_manage_flow.hpp"
#include "activity/settings_activity.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/kaihen_plugin.hpp"
#include "util/kaihen_session.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace agent_plugin_flow
{

namespace
{
using settings_lines::Line;
using settings_lines::Lines;

constexpr long     POLL_MS       = 500;
constexpr int      POLL_TRIES    = 80;   // kaiHEN may wait for a game launch first
constexpr uint32_t TIMED_OUT     = 0xEA01;   // the kernel's "timed out"
constexpr uint32_t STILL_CLOSING = 0xd5c;    // KAIHEN_RESULT_PLUGIN_STILL_RUNNING: asked to close, not gone after 5 s

bool s_busy = false;

App& app()
{
    static App a;
    return a;
}

std::string name()
{
    return kaihen_plugin::AGENT;
}

sysmodule::State on_card()
{
    return kaihen_plugin::state(paths::sd_root(), name());
}

sysmodule::Bundle carried()
{
    const auto&       dir  = agent_manage_flow::hooks().bundle_dir;
    const std::string root = dir ? dir() : std::string();
    return root.empty() ? sysmodule::Bundle{} : kaihen_plugin::bundled(root + "/agent-switch2", name());
}

void hold(bool on)
{
    if (agent_manage_flow::hooks().hold) agent_manage_flow::hooks().hold(on);
}

// The app's link comes back to whatever now runs.
void release_hold()
{
    if (agent_manage_flow::hooks().link_back) agent_manage_flow::hooks().link_back();
    else hold(false);
}

void record(const char* what)
{
    if (agent_manage_flow::hooks().record) agent_manage_flow::hooks().record(what);
}

// Read once: what runs only changes with a restart.
Kaihen support()
{
    static const Kaihen s = []() {
        const Kaihen read = app().kaihen ? app().kaihen() : Kaihen::Ok;
        if (read != Kaihen::Ok)
            klog::warn("agent", "Switch 2: kaiHEN too old{}: the agent is not started",
                       read == Kaihen::Restart ? " is running (the card is newer: restart)" : "");
        return read;
    }();
    return s;
}

// What to tell instead of starting it: the state's words and the explanation.
// Empty keys when kaiHEN is new enough, or nothing says it is not.
struct Need
{
    const char* state = nullptr;
    const char* body  = nullptr;
};
Need need()
{
    if (support() == Kaihen::Restart) return { "kaihen_restart", "kaihen_restart_body" };
    if (support() == Kaihen::Old || kaihen_session::running(name()) == kaihen_session::Run::TooOld)
        return { "kaihen_needed", "kaihen_needed_body" };
    return {};
}

void explain(const std::function<void()>& after)
{
    const Need n = need();
    klog::debug("agent", "Switch 2: explaining: {}", n.body ? n.body : "what the agent does");
    ui::info(kit_text::str(std::string("agent_plugin/") + (n.body ? n.body : "about")));
    after();
}

bool allowed()
{
    if (s_busy) {
        ui::notify(kit_text::str("agent_plugin/busy"));
        return false;
    }
    return agent_manage_flow::allowed();
}

// kaiHEN's answer to a start or a stop, then `done` (UI thread).
void follow(int left, std::function<void(uint32_t)> done)
{
    uint32_t rc = 0;
    if (kaihen_session::action_done(&rc)) return done(rc);
    if (left <= 0) return done(TIMED_OUT);
    aurore::delay(POLL_MS, [left, done = std::move(done)]() { follow(left - 1, done); });
}

void ended(uint32_t rc, const std::string& ok, const char* what, const std::function<void()>& after)
{
    s_busy = false;
    release_hold();
    if (rc == 0) {
        ui::notify(ok);
        record(what);
    } else if (rc == STILL_CLOSING) {
        klog::info("agent", "Switch 2: the agent is still closing");
        ui::info(kit_text::str("agent_plugin/still_closing"));
    } else {
        klog::warn("agent", "Switch 2: {} failed: 0x{:08X}", what, rc);
        ui::error(kit_text::str("agent_plugin/failed"), (Result)rc);
    }
    if (after) after();
}

void start_now(std::function<void()> after)
{
    s_busy = true;
    const uint32_t rc   = kaihen_session::start(name());
    const auto     done = [after](uint32_t r) { ended(r, kit_text::str("agent_plugin/started"), "started", after); };
    if (rc != 0) return done(rc);
    follow(POLL_TRIES, done);
}

// The app's session on it ends first, then kaiHEN asks it to leave.
void stop_then(std::function<void(uint32_t)> done)
{
    s_busy = true;
    hold(true);
    auto ask = [done = std::move(done)]() {
        const uint32_t rc = kaihen_session::stop(name());
        if (rc != 0) return done(rc);
        follow(POLL_TRIES, done);
    };
    if (agent_manage_flow::hooks().leave) agent_manage_flow::hooks().leave(std::move(ask));
    else ask();
}

std::string state_text()
{
    const bool                is_in = on_card().installed;
    const kaihen_session::Run run   = is_in ? kaihen_session::running(name()) : kaihen_session::Run::No;
    klog::verbose("agent", "Switch 2: installed {}, running state {}", is_in, static_cast<int>(run));
    if (run == kaihen_session::Run::Yes) return kit_text::str("agent_plugin/running");
    if (const Need n = need(); n.state) return kit_text::str(std::string("agent_plugin/") + n.state);
    if (!is_in) return kit_text::str("agent_plugin/not_installed");
    if (run == kaihen_session::Run::No) return kit_text::str("agent_plugin/stopped");
    return kit_text::str("agent_plugin/no_hen");
}

void install(std::function<void()> after)
{
    if (!allowed()) return;
    const sysmodule::Bundle b      = carried();
    const bool              update = on_card().installed;
    std::string             error;
    if (!kaihen_plugin::install(paths::sd_root(), name(), b, &error)) {
        klog::error("agent", "Switch 2: install failed: {}", error);
        ui::error(kit_text::str("agent_plugin/failed") + " — " + error);
        return;
    }
    klog::info("agent", "Switch 2: the agent {} {} ({} {})", b.version, update ? "updated" : "installed", b.channel, b.commit);
    if (app().installed) app().installed();
    record(update ? "updated" : "installed");
    ui::notify(kit_text::str("agent_plugin/installed_ok"));
    if (after) after();
}

// Turning it off is never refused for kaiHEN's release: only the flag changes.
void set_at_boot(bool on)
{
    if (!allowed()) return;
    std::string error;
    if (!kaihen_plugin::set_at_boot(paths::sd_root(), name(), on, &error)) {
        klog::warn("agent", "Switch 2: start with kaiHEN not changed: {}", error);
        ui::error(kit_text::str("agent_plugin/failed") + " — " + error);
        return;
    }
    klog::info("agent", "Switch 2: start with kaiHEN turned {}", on ? "on" : "off");
    record(on ? "boot_on" : "boot_off");
    if (on) ui::notify(kit_text::str("agent_plugin/boot_on"));
}

void remove_files(const std::function<void()>& after)
{
    std::string error;
    if (!kaihen_plugin::remove(paths::sd_root(), name(), &error)) ui::error(kit_text::str("agent_plugin/failed") + " — " + error);
    else {
        record("removed");
        ui::notify(kit_text::str("agent_plugin/removed_ok"));
    }
    if (after) after();
}

Lines lines()
{
    Lines out;
    out.push_back(settings_lines::value("s2_state", "chip", kit_text::str("agent_plugin/state"), state_text,
                                        [](std::function<void()> after) { explain(after); }));
    if (app().release)
        out.push_back(settings_lines::value("s2_hen", "bolt", "kaiHEN", app().release,
                                            [](std::function<void()> after) { explain(after); }));

    Line put = settings_lines::value("s2_install", "download", kit_text::str("agent_plugin/install"), []() { return carried().version; },
                                     [](std::function<void()> after) { install(std::move(after)); });
    // Never an older copy over the one another app installed.
    put.applies = []() { return kaihen_plugin::offer(on_card(), carried()) != sysmodule::Offer::None; };
    put.named   = []() { return on_card().installed ? kit_text::str("agent_plugin/update") : kit_text::str("agent_plugin/install"); };
    out.push_back(put);

    Line start = settings_lines::value("s2_start", "bolt", kit_text::str("agent_plugin/start"), {}, [](std::function<void()> after) {
        if (!allowed()) return;
        if (need().state) return explain(after);
        ui::confirm_danger(kit_text::str("agent_plugin/start_body"), kit_text::str("agent_plugin/start"), [after]() { start_now(after); });
    });
    start.applies = []() {
        return on_card().installed && !need().state && kaihen_session::running(name()) == kaihen_session::Run::No;
    };
    out.push_back(start);

    Line stop = settings_lines::value("s2_stop", "stop", kit_text::str("agent_plugin/stop"), {}, [](std::function<void()> after) {
        if (!allowed()) return;
        stop_then([after](uint32_t rc) { ended(rc, kit_text::str("agent_plugin/stopped_ok"), "stopped", after); });
    });
    stop.applies = []() { return kaihen_session::running(name()) == kaihen_session::Run::Yes; };
    out.push_back(stop);

    Line boot = settings_lines::toggle(
        "s2_boot", "bolt", kit_text::str("agent_plugin/boot"), []() { return on_card().at_boot; },
        [](bool on) { set_at_boot(on); });
    boot.applies = []() { return on_card().installed; };
    out.push_back(boot);

    if (app().lines) out = settings_lines::join(std::move(out), app().lines());

    Line remove = settings_lines::value("s2_remove", "trash", kit_text::str("agent_plugin/remove"), {}, [](std::function<void()> after) {
        if (!allowed()) return;
        ui::confirm_danger(kit_text::str("agent_plugin/remove_body"), kit_text::str("agent_plugin/remove"), [after]() {
            if (kaihen_session::running(name()) != kaihen_session::Run::Yes) return remove_files(after);
            stop_then([after](uint32_t rc) {
                if (rc != 0) return ended(rc, "", "stopped", after);
                s_busy = false;
                release_hold();
                remove_files(after);
            });
        });
    });
    remove.applies = []() { return on_card().installed; };
    out.push_back(remove);
    return out;
}
}   // namespace

void set_app(App a)
{
    app() = std::move(a);
}

std::string summary()
{
    return state_text();
}

bool kaihen_todo()
{
    return need().state != nullptr;
}

bool installed()
{
    return on_card().installed;
}

void open()
{
    SettingsActivity::open({ .id = "agent_switch2", .title = kit_text::str("agent/title"), .lines = lines() });
}

}   // namespace agent_plugin_flow
