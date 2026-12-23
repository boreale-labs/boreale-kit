// appearance — Preferences › Appearance: which profile of Aurore the app wears
// (docs/profiles.md of Aurore). The choices a user sees:
//   * "boreale": the app's own look, Aurore's default profile. The default,
//     whatever the system is.
//   * "mosaique": large tiles, when the Aurore the app is built with has that
//     profile.
//   * "horizon": a few places over a landscape that shows the app's data, on
//     the same condition, and only in an app that says it has that main screen.
//   * "native": the profile of the system the app runs on (the Switch,
//     Windows, macOS, GNOME…), when Aurore has one for it.
// A saved id that is a profile's own ("windows", "gnome"…) is also kept and
// handed over as it is (a setting of a developer's, written in the config file).
// Pure: the system's profile and what Aurore knows are passed in, nothing here
// calls Aurore. Host-tested (tests/appearance).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace appearance
{

inline constexpr const char* BOREALE  = "boreale";    // the app's own look (Aurore's PROFILE_DEFAULT)
inline constexpr const char* MOSAIQUE = "mosaique";   // large tiles
inline constexpr const char* HORIZON  = "horizon";    // places over a landscape
inline constexpr const char* NATIVE   = "native";     // the system's profile

// Whether Aurore has a profile of that id (ProfileRegistry::find).
using Known = std::function<bool(std::string_view id)>;

// What is saved: lower case a-z, 0-9, '_' and '-', 1 to 32 characters;
// anything else (an empty value, an upper case or odd one) reads as "boreale".
std::string normalize(std::string_view saved);

// The system's profile from what Aurore's platform answers: a desktop's
// (`system`, empty when there is none), else a console's (`console`, "aurore",
// the neutral profile, when there is none). Empty: no profile of its own.
std::string native_profile(std::string_view system, std::string_view console);

// The looks that need a main screen made for them, among those the app has one for.
using Looks = std::vector<std::string>;

// The choices offered: "boreale", each of `homes` Aurore has, then "native"
// when the system has a profile (`native` not empty) that Aurore has.
std::vector<std::string> choices(std::string_view native, const Known& known, const Looks& homes = { MOSAIQUE });

// Which of the choices offered the saved one is, 0 ("boreale") when it is not
// one of them: "mosaique" saved by a build that had it, a developer's id.
size_t selected(std::string_view saved, const std::vector<std::string>& offered);

// The profile id to give Aurore (Application::setUserProfile) for a saved
// choice: "native" is the system's profile, "boreale" when there is none;
// "mosaique" or "horizon" is "boreale" when it is not one of `homes`; another
// id is handed over as it is (Aurore wears its default for one it does not
// know).
std::string profile_for(std::string_view saved, std::string_view native, const Looks& homes = { MOSAIQUE });

// Whether the main screen of the look worn (`profile`, Aurore's
// getProfileId()) has a sidebar: not the two that are made of places or tiles.
bool has_sidebar(std::string_view profile);

}   // namespace appearance
