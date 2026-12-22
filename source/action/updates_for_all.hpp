// updates_for_all — the update check made for all the Boréale homebrews
// installed: the newest release of each one in the registry
// (boreale_apps_logic), kept in config/boreale/updates.conf (boreale-link's
// bl_updates), so the bell of each shows another's update without the network.
// update_flow runs it after the app's own check; the app has nothing to call.
// What is updated apart from an app (the agent, the probe) is component_flow's.
// No screen here: host-tested (tests/updates_for_all).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include "util/update.hpp"

namespace updates_for_all
{

// After the app's own check (`own` its result, its newest release goes in with
// the others'): at most once a day, whichever homebrew made the last one. A
// check that reached no server is not kept, so the next one asks again.
// Blocking (network): never on the UI thread. One at a time: a call during
// another does nothing.
void check(const update::Result& own);

}   // namespace updates_for_all
