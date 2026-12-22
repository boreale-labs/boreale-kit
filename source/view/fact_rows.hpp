// fact_rows — a card of facts, one per line: a name at the left, what it is
// worth beside it, on as many lines as it takes (a build's page, a component's).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>

namespace fact_rows
{

// The card's own look, on the screen's box.
void style(aurore::Box* card);
// A line at its end. `color`: a theme key ("cadran/text").
void add(aurore::Box* card, const std::string& name, const std::string& value, const char* color = "cadran/text");

}   // namespace fact_rows
