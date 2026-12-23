// look_fonts — the font of an appearance given to Aurore
// (cadran::mosaic::load_strong_face): the semi-bold of its names and states,
// Inter for "mosaique", Sora for "horizon". An app copies them from
// looks/<look>/font of the kit into its resources; without its own a look uses
// the one loaded before it, else the text's font.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace ui
{

// Loads the one of the profile in use, when that has a main screen of its own
// (cadran::mosaic::wanted(), cadran::horizon::wanted()) and its font is not the
// one loaded; nothing otherwise. After the window is made, before the screens
// that show it (action/appearance_flow does it).
void load_look_font();

}   // namespace ui
