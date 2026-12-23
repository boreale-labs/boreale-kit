// appearance_flow — Preferences › Appearance as the app uses it: hands the
// saved choice (util/look_extra, util/appearance) to Aurore as the
// user's profile. The app calls apply(false) after it has read its settings
// and before Application::init; the picker calls apply(true) after a change.
// Needs an Aurore whose default profile is "boreale" (checked at build time).
// Simulator: <APP>_SIM_NATIVE_PROFILE=switch gives it the console's profile
// as the system's, in place of the desktop's.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace appearance_flow
{

// The choices offered here, once Aurore runs (appearance::choices). One alone:
// the row is not shown.
std::vector<std::string> choices();

// The looks whose main screen the app has made (appearance::MOSAIQUE: view/mosaic_home,
// appearance::HORIZON: view/horizon_home): only these are offered and worn, beside "boreale" and
// "native". Before apply(false). Without this call: "mosaique" alone.
void set_home_looks(std::vector<std::string> looks);

// Application::setUserProfile for the saved choice. Before Aurore runs, the
// system is not known yet: "native" is then settled as the window is made,
// before the first screen. `live`: Aurore is running, so the profile is chosen
// again at once and the screens are built again (as for the language).
void apply(bool live);

// The user's choice, in Preferences or when the looks are offered: kept, with
// the palette that goes with it (util/look_palette), and applied live. False
// when the settings come from a newer version: nothing changed. The caller
// saves.
bool choose(const std::string& choice);

// The text of a choice for the picker ("Boréale", "Native: Switch").
std::string label(const std::string& choice);

}   // namespace appearance_flow
