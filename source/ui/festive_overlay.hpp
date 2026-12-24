// festive_overlay — the Christmas decor, 1 to 28 December: a garland of
// lights along the top whose bulbs chase one another, snow falling over the
// screen, and a greeting, once each on 24, 25 and 26 December (a marker file
// keeps the last day said), drawn over everything (Aurore's
// Application::getOverlayDrawEvent); and a village along the bottom edge
// (firs, houses, lamp posts, snowmen, a road and a big tree) with a sleigh and
// its two reindeer flying over it every so often, behind the cards and the
// texts, drawn under the screens (getUnderlayDrawEvent) with
// a backdrop under each hint (setHintsBackdrop), its houses, lamp posts,
// snowmen and big tree kept out from under the hints. All drawn in code, so
// no picture is shipped. Lit and still when motion is not allowed; the chase
// stops after a minute without input (nothing then asks for a frame).
// The rules (days, brightness, heights) are util/festive, host-tested.
// Off when look_extra::festive() is (Preferences › Seasonal decor):
// nothing drawn, no frame asked, no greeting.
// In the look Horizon the feasts are in the landscape instead
// (view/horizon_feast): here, the greeting and the line of the − menu only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace ui
{

// Once at start-up (after Application::init): from then on the decor comes on
// by itself in the days it belongs to. Does nothing the rest of the year,
// but for its line in the − menu (ui::quick_settings), on or off.
void festive_install();

// The switch is on, festive_install() called: for what wears the feasts in its own way
// (view/horizon_feast). Render or UI thread.
bool festive_on();

// The texts of the app's switch in Preferences (look_extra::festive): its label
// ("Seasonal decor") and its hint, in the app's language (kit_text).
std::string festive_setting_label();
std::string festive_setting_hint();

}   // namespace ui
