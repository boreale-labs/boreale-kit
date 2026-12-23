// The help of a setting, one press away. A row that has some shows a quiet "?" after its
// title; ZL on the row, or a finger on the mark, opens a dialog that says what
// the setting does, what it changes in practice, the default or an advice, and
// its limits. The row itself keeps its action (A) and its one line.
//
// The texts are catalog keys under one base: "<base>/what" always, and, each
// only when there is something to say, "<base>/practice", "<base>/advice" and
// "<base>/limits". They are read when the dialog opens, so a language chosen
// meanwhile is followed. The base is a whole key: "<app id>/help/bedtime", or
// "kit/setting_help/effects" for a setting of the kit's own.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>

namespace setting_help
{

// Free on every screen of the apps: Y is the bell, X reads again, + saves, −
// opens the quick settings, L and R change the page, ZR takes back a change.
inline constexpr aurore::ControllerButton BUTTON = aurore::BUTTON_LT;

// The mark and ZL on a row. `row` is a line of a list (a DetailCell or a
// BooleanCell: the mark follows its title), a tile (its corner) or a chip (its
// end). For a tile, call it after cadran::List::tiles(), which lays the cell
// out again. `title` names the help; empty, the row's own title does.
// `arg` takes the place of "{}" in the texts (a folder, for instance).
// A second call on the same row changes its help.
void attach(aurore::Box* row, const std::string& base, const std::string& title = "", const std::string& arg = "");

// The dialog itself, for a screen that has its own way in.
void open(const std::string& base, const std::string& title, const std::string& arg = "");

}   // namespace setting_help
