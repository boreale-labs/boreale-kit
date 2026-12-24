// about_screens — what is behind the lines of an app's "Help and about": its
// updates, Help and diagnostics, the credits and how to support it, each a
// line (util/settings_lines) that opens a short screen or a dialog. The app
// strings them with its own lines and prefs_screens::logs_line(), under the
// hero of view/about_rows.
//   * How an update is installed and the entry in sphaira's menu are there
//     only with a store on the SD card to do it (or a way chosen that is not
//     the app itself, to be able to come back to it).
// An app whose About is still one long page keeps view/updates_rows and
// view/help_rows.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "util/settings_lines.hpp"
#include "view/about_rows.hpp"

namespace about_screens
{

inline constexpr const char* ID_UPDATES = "ab_updates";
inline constexpr const char* ID_HELP    = "ab_help";
inline constexpr const char* ID_CREDITS = "ab_credits";
inline constexpr const char* ID_SUPPORT = "ab_support";

// "Updates": check now, every day, how, the entry in sphaira's menu. `newest`:
// what the line says of a newer release already known, in amber; empty, the
// line says when the last check was.
settings_lines::Line updates_line(std::function<std::string()> newest = nullptr);
// The same screen, from a notice or a message's button.
void open_updates();

// "Help & diagnostics": a report sent online, the app's own lines (the first
// steps), a report saved, the GitHub account.
settings_lines::Line help_line(std::function<settings_lines::Lines()> own = nullptr);

settings_lines::Line credits_line(about_rows::Credits more);
// The support note and the funding codes.
settings_lines::Line support_line();

}   // namespace about_screens
