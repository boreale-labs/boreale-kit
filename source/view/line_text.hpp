// line_text — a console's place in a server's line, in the shown language: "4th",
// "about 6 min", "In line, 4th · about 6 min". Any thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include "util/waiting_line.hpp"

namespace line_text
{

// "4th"; "" when the server did not say.
std::string rank(const waiting_line::Place& p);
// "about 6 min", "about 1 h 20"; "" when the server cannot tell.
std::string wait(const waiting_line::Place& p);
// "In line, 4th · about 6 min", with "pass used" when it goes first. What it says when its turn has come too.
std::string phrase(const waiting_line::Place& p);
// The same without the rank, for a screen that shows it large: "in line · about 6 min · starts by itself".
std::string beside_rank(const waiting_line::Place& p);
// "2 fast passes this week"; "" when the server has none.
std::string passes(const waiting_line::Place& p);

}   // namespace line_text
