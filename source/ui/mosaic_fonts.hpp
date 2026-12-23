// mosaic_fonts — the three fonts of the "mosaique" appearance given to Aurore
// (cadran::mosaic::load_face): the pixel one of the large figures and the
// app's name, the fixed-width one of the small captions, the semi-bold of the
// names and states. An app copies them from looks/mosaique/font of the kit into
// its resources; without them the look uses the text's font.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace ui
{

// Loads those the resources have, the first time the profile in use has its main
// screen in tiles (cadran::mosaic::wanted()); nothing otherwise, nor again. After
// the window is made, before the screens that show them
// (action/appearance_flow does it).
void load_mosaic_fonts();

}   // namespace ui
