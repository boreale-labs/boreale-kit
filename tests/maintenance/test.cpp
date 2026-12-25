// Host tests for source/util/maintenance.cpp: what a server says of its
// maintenance read, and what is made of it as the time goes.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"

#include <string>

#include "util/maintenance.hpp"

using namespace maintenance;

namespace
{
constexpr int64_t START = 1798491600;   // 2026-12-28T21:00:00Z
constexpr int64_t END   = START + 5400;

void test_read()
{
    const Said s = read(true, "2026-12-28T21:00:00Z", "2026-12-28T22:30:00Z", "A larger disk\x07\nfor the shelf.", START);
    CHECK(s.active && s.start == START && s.end == END && s.seen == START);
    CHECK(s.text.find('\n') == std::string::npos && s.text.find('\x07') == std::string::npos && s.text.starts_with("A larger disk"));
    const Said bare = read(true, "tomorrow", "", std::string(4000, 'x'), START);
    CHECK(bare.start == 0 && bare.end == 0 && bare.text.size() <= MAX_TEXT);
}

void test_as_time_goes()
{
    Said s{ .active = true, .start = START, .end = END, .text = "", .seen = START };
    CHECK(under_way(s, START) && phrase_of(s, START) == Phrase::NOW_UNTIL && !ahead(s, START));
    // Longer than said: still in it for a while, and no time is given any more.
    CHECK(under_way(s, END + 60) && phrase_of(s, END + 60) == Phrase::NOW);
    CHECK(!under_way(s, END + GRACE) && phrase_of(s, END + GRACE) == Phrase::NONE);
    s.end = 0;
    CHECK(phrase_of(s, START + 3600) == Phrase::NOW && !under_way(s, START + LONGEST));
}

void test_planned()
{
    Said s{ .active = false, .start = START, .end = END, .text = "", .seen = START - 86400 };
    CHECK(ahead(s, START - 1) && !under_way(s, START - 1) && phrase_of(s, START - 1) == Phrase::PLANNED);
    // Its hour came: a server that does not answer then is in it.
    CHECK(!ahead(s, START) && under_way(s, START) && phrase_of(s, START) == Phrase::NOW_UNTIL);
    s.end = 0;
    CHECK(phrase_of(s, START - 1) == Phrase::PLANNED_FROM && under_way(s, START) && !under_way(s, START + GRACE));
    CHECK(phrase_of(Said{}, START) == Phrase::NONE);
}
}   // namespace

int main()
{
    test_read();
    test_as_time_goes();
    test_planned();
    return CHECK_DONE("maintenance: read and cleaned, under way past its end for a while, planned then begun passed");
}
