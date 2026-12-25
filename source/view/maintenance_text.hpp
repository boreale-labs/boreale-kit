// maintenance_text — a server's maintenance in the shown language, on the
// console's clock: "In maintenance, back at about 23:30", "Maintenance planned: 22:00 – 23:30",
// and the operator's own words, quoted, since they are not the app's.
// Any thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

#include "util/maintenance.hpp"

namespace maintenance_text
{

// "" when there is nothing to say of it any more.
std::string phrase(const maintenance::Said& said);
// "Back at about 23:30": beside a title that says the rest; "" without an end.
std::string back(const maintenance::Said& said);
// The operator's words, quoted; "" without any.
std::string quote(const maintenance::Said& said);
// phrase() or back(), then quote(), on `between` them.
std::string phrase_and_quote(const maintenance::Said& said, const char* between = "\n");
std::string back_and_quote(const maintenance::Said& said, const char* between = "\n");
// "23:30", with its day before when it is not today; `beside`: nor that other moment's day.
std::string moment(int64_t posix, int64_t beside = 0);

}   // namespace maintenance_text
