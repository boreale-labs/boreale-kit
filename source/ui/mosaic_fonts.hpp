// mosaic_fonts — the font of the "mosaique" appearance given to Aurore
// (cadran::mosaic::load_strong_face): the semi-bold of the names and the
// states. An app copies it from looks/mosaique/font of the kit into its
// resources; without it the look uses the text's font.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace ui
{

// Loads it if the resources have it, the first time the profile in use has its main
// screen in tiles (cadran::mosaic::wanted()); nothing otherwise, nor again. After
// the window is made, before the screens that show it
// (action/appearance_flow does it).
void load_mosaic_fonts();

}   // namespace ui
