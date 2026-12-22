// pin_backdrop — what the app leaves behind the console's PIN screen. That
// screen (the pctlauth applet) takes no picture and no colour: it covers the
// app from BAND down and shows its last frame above, blurred and darkened,
// under its own title, digits and parental icon (Nintendo's support pages,
// the same on Switch and Switch 2). show() draws that last frame: a plain
// background in the theme's colours, so the screen being protected is not the
// one seen through; an aurora and the app's dial in the part that stays
// visible, with no text there (it would blur under the console's); the app's
// icon, "PIN required" and why below, readable until the PIN screen comes.
//
// The app calls show() just before the call that opens the PIN screen, on the
// UI thread and not while drawing: the call blocks that thread, so nothing
// drawn later would be seen. One frame, presented at once, no screen pushed;
// the next frame of the main loop is the app's own again. Call it only when
// the PIN screen will open, else the backdrop flashes. Before the window exists, it does nothing.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace pin_backdrop
{

// Where the PIN screen's own panel starts, on a 720-high screen: 308 with the
// stick, 320 with the keypad. Nothing to read goes above.
constexpr float BAND = 320.0f;

// `reason`: one line, why the PIN is asked (one of those below, or the app's own).
void show(const std::string& reason);

std::string to_open();     // "To open PlayGuard"
std::string to_change();   // "To change a setting"
std::string to_reveal();   // "To show the PIN"

}   // namespace pin_backdrop
