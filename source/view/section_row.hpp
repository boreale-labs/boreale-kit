// section_row — a section of an app, said in a row: its icon in a square, its
// name and, under it, what it holds. In the menu of the "horizon" main screen
// (horizon_parts::open_all_tabs), and in any list of an app that names its
// sections (a screen that says where the settings went).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>

namespace section_row
{

// As wide as its parent, as high as its words: `note` wraps, and is left out when empty.
// With more room around them in the largest text. `icon` is a CadranIcon's name.
// The row takes no focus until its owner makes it.
aurore::Box* make(const std::string& icon, const std::string& name, const std::string& note = "");

}   // namespace section_row
