// settings_lines — the lines of a short settings screen, said rather than
// built: what a line is called, what it shows, what A does on it and whether
// it applies now. view/settings_rows draws them, activity/settings_activity
// gives them a screen, and a menu sums a screen up without opening it
// ("5 of 6").
//   * One question a screen, MOST lines at most: what does not fit goes on a
//     screen of its own, or under Advanced.
//   * A line that does not apply (`applies`) is not shown, and its setting is
//     kept: it is back as it was when what it depends on is.
// Pure (no call into Aurore), host-tested (tests/settings_lines).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace settings_lines
{

// What fits on a screen of the console without scrolling, at the normal text size.
inline constexpr size_t MOST = 8;

enum class Kind
{
    TOGGLE,   // on or off, at once
    VALUE,    // its value, A changes it (a picker)
    OPENS     // a summary of what the screen behind it holds, and a chevron
};

struct Line
{
    std::string id;       // the cell's, and where the focus comes back
    std::string icon;     // a CadranIcon's name
    std::string title;
    Kind        kind = Kind::VALUE;

    std::function<bool()>        on{};    // TOGGLE: as it is now
    std::function<void(bool on)> set{};   // TOGGLE: changes and saves it; the line then shows on() again
    std::function<std::string()> value{};   // VALUE, OPENS: at the end of the line (unset: nothing)
    // VALUE, OPENS: A. `after` is called once something has changed, for the
    // screen to read every line again.
    std::function<void(std::function<void()> after)> act{};
    // Whether the line has any effect now. Unset: always.
    std::function<bool()> applies{};
    // Its value in amber: something to do or to look at. Unset: never.
    std::function<bool()> todo{};
    // In sight but greyed, when it cannot be changed now (read-only); A still
    // acts, to say why. Unset: never.
    std::function<bool()> greyed{};
    // Its help: the key its texts are under in a catalog (view/setting_help).
    // Empty: none. Its dialog is named after the line, unless help_title names
    // it (a help for this line and those after it); help_arg (a folder)
    // takes the place of "{}" in an app's texts, "{2}" in the kit's.
    std::string help{};
    std::string help_title{};
    std::string help_arg{};
    // Its title when it changes while the screen is open (a list put in another
    // order). Unset: `title`.
    std::function<std::string()> named{};
};
using Lines = std::vector<Line>;

Line toggle(std::string id, std::string icon, std::string title, std::function<bool()> on, std::function<void(bool)> set);
Line value(std::string id, std::string icon, std::string title, std::function<std::string()> value,
           std::function<void(std::function<void()>)> act);
Line opens(std::string id, std::string icon, std::string title, std::function<std::string()> value, std::function<void()> open);

bool applies(const Line& line);
// How many of them are shown now.
size_t shown(const Lines& lines);

// The switches shown, and those of them that are on.
struct Count
{
    size_t on    = 0;
    size_t total = 0;
};
Count switches(const Lines& lines);

// `lines` with `more` after them.
Lines join(Lines lines, Lines more);

// The parts that are not empty, "Horizon · Dark": the same mark in every language.
std::string summary(const std::vector<std::string>& parts);

}   // namespace settings_lines
