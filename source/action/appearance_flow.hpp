// appearance_flow — Preferences › Appearance as the app uses it: hands the
// saved choice (kit_settings::appearance, util/appearance) to Aurore as the
// user's profile. The app calls apply(false) after it has read its settings
// and before Application::init; the picker calls apply(true) after a change.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace appearance_flow
{

// The choices offered here: "aurore" always, "native" when the system has a
// profile (Application::getSystemProfile()). One alone: the row is not shown.
std::vector<std::string> choices();

// Application::setUserProfile for the saved choice; `live`: Aurore is running,
// so the profile is chosen again at once (Application::refreshProfile()).
void apply(bool live);

// The text of a choice for the picker ("Boréale", "Native: Windows").
std::string label(const std::string& choice);

}   // namespace appearance_flow
