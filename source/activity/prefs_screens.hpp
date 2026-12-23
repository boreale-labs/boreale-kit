// prefs_screens — Preferences as a menu of short screens: a line for each
// (Appearance, Language and calendar, Text size, At start-up, Controllers and
// sleep, Notifications, Sidebar), which says in a few words what its screen
// holds. The kit's own lines are view/prefs_rows'; the app adds its own to
// the screen they belong to. Also "Logs and reports", for an app's Help.
//   * A screen left with one line is not opened for it: the line itself is
//     in the menu (Language, without a calendar).
//   * What does not apply is not there: the sidebar under a look that has
//     none, a look when there is no other.
//   * A language or a look makes every screen again, from the main one: the
//     short screen it was changed on is opened again, on the same line.
// An app moves to it by building its Preferences from menu() in place of
// prefs_rows::Rows' blocks; nothing changes in one that does not.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "util/settings_lines.hpp"
#include "view/prefs_rows.hpp"

namespace prefs_screens
{

inline constexpr const char* ID_LOOK        = "pf_screen_look";
inline constexpr const char* ID_LANGUAGE    = "pf_screen_language";
inline constexpr const char* ID_START       = "pf_screen_start";
inline constexpr const char* ID_CONTROLLERS = "pf_screen_controllers";
inline constexpr const char* ID_NOTICES     = "pf_screen_notices";
inline constexpr const char* ID_SIDEBAR     = "pf_screen_sidebar";
inline constexpr const char* ID_LOGS        = "pf_screen_logs";

// The app's own lines, before the kit's on their screen (after the language
// and the sidebar's width), made when the screen opens. Unset: none.
struct App
{
    prefs_rows::Hooks hooks{};

    std::function<settings_lines::Lines()> calendar{};   // the first day of the week…
    std::function<settings_lines::Lines()> start{};      // what the app opens on
    std::function<settings_lines::Lines()> notices{};    // the kinds of entries of the bell
    std::function<settings_lines::Lines()> tabs{};       // a switch for each tab of the sidebar

    // What the menu's line says of them, beside the language and the intro.
    std::function<std::string()> calendar_says{};
    std::function<std::string()> start_says{};
};

// The menu's lines, for the screen of Preferences (view/settings_rows). Made
// each time that screen is: it is what opens a short screen again.
settings_lines::Lines menu(App app);

// "Logs and reports": the journal, what is recorded, how many files and
// reports stay; and the line that opens it, its level at the end.
void                 open_logs();
settings_lines::Line logs_line();

// A line that opens a short screen of the app's own, made as the menu's are.
struct Section
{
    std::string                            id{};     // the line's
    std::string                            icon{};
    std::string                            title{};
    std::function<settings_lines::Lines()> lines{};  // made when it opens
    std::function<std::string()>           says{};   // at the end of the line
    std::function<bool()>                  applies{};   // unset: always
};
settings_lines::Line section(Section s);

}   // namespace prefs_screens
