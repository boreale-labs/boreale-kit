// agent_plugin_flow — the shared agent on a Switch 2, where it is a kaiHEN
// plugin rather than a sysmodule: its screen (state, kaiHEN's release,
// install or update from the copy the app carries, start, stop, whether kaiHEN
// starts it, remove),
// the same in every app that carries it (util/kaihen_plugin,
// util/kaihen_session). kaiHEN starts it at its launch unless the person turned
// that off; a button starts it at once.
// The app's part of agent_manage_flow::hooks() serves here too (bundle_dir,
// hold, link_back, record, allowed, and leave when it has one); the carried
// copy is <bundle_dir>/agent-switch2. UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "util/settings_lines.hpp"

namespace agent_plugin_flow
{

// Whether the kaiHEN running is recent enough for the plugin (1.0.0): the app
// reads it (boreale-link's console_info). Restart: the card is up to date, an
// older one still runs.
enum class Kaihen
{
    Ok,
    Old,
    Restart,
};

struct App
{
    std::function<Kaihen()> kaihen;            // unset: Ok
    std::function<std::string()> release;      // "1.0.0 (Sean)"; unset: no kaiHEN line
    std::function<settings_lines::Lines()> lines;   // the app's own, before "Remove"
    std::function<void()> installed;           // once the plugin is on the card
};
void set_app(App app);

// Its state in a few words, for a menu's line.
std::string summary();
// Whether kaiHEN has to be updated, or the console restarted, before it starts.
bool kaihen_todo();
// Whether the plugin is on the card.
bool installed();
void open();

}   // namespace agent_plugin_flow
