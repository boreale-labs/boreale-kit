// appearance — Preferences › Appearance: which platform profile of Aurore the
// app wears (docs/profiles.md of Aurore). Two choices a user sees:
//   * "aurore" (shown as "Boréale"): the app's own look, the neutral profile.
//     The default, whatever the system is.
//   * "native": the profile of the system the app runs on (Windows, macOS,
//     GNOME…), when Aurore has one for it; on a console there is none and the
//     choice is not offered.
// A saved id that is a profile's own ("windows", "gnome"…) is also kept and
// handed over as it is (a setting of a developer's, written in the config file).
// Pure: the system's profile is passed in, nothing here calls Aurore.
// Host-tested (tests/appearance).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace appearance
{

inline constexpr const char* AURORE = "aurore";   // the neutral profile (shown as the app's own look)
inline constexpr const char* NATIVE = "native";   // the system's profile

// What is saved: lower case a-z, 0-9, '_' and '-', 1 to 32 characters;
// anything else (an empty value, an upper case or odd one) reads as "aurore".
std::string normalize(std::string_view saved);

// The choices offered: "aurore", then "native" when the system has a profile
// (`system_profile` not empty).
std::vector<std::string> choices(std::string_view system_profile);

// The profile id to give Aurore (Application::setUserProfile) for a saved
// choice: "aurore" stays "aurore" (forced, so a platform's own profile does
// not take over); "native" is the system's profile, "aurore" when there is
// none; another id is handed over as it is (Aurore skips one it does not know).
std::string profile_for(std::string_view saved, std::string_view system_profile);

}   // namespace appearance
