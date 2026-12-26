// pack_keep_flow — the app's lines in the list a pack installer keeps
// (util/pack_keep.hpp), brought in line with About › Updates › Kept when a
// pack is installed: the folder the Boréale apps share, the app's settings and
// its folder in /switch, and the folder of each of its modules that is on the
// SD card (the components the app gave component_flow).
// component_flow calls sync() at start-up and after each change of a
// component; the setting's line calls it when it changes. Nothing for the app
// to call.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace pack_keep_flow
{

// In the background. UI thread (it reads the list of components).
void sync();

}   // namespace pack_keep_flow
