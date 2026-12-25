// Host tests for source/util/waiting_line.cpp: the minutes said, when a pass
// makes sense, how a rank is written.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"

#include "util/waiting_line.hpp"

using namespace waiting_line;

int main()
{
    CHECK(!minutes_of({}) && minutes_of(0) == 1u && minutes_of(1) == 1u && minutes_of(60) == 1u && minutes_of(61) == 2u && minutes_of(360) == 6u);

    Place p{ .stand = Stand::WAITING, .position = 4, .minutes = 6, .priority = false, .passes = 1 };
    CHECK(can_pass(p));
    p.passes = 0;
    CHECK(!can_pass(p));
    p.passes.reset();   // the server has none
    CHECK(!can_pass(p));
    p.passes   = 2;
    p.position = 1;     // the next one already
    CHECK(!can_pass(p));
    p.position = 0;     // not said
    CHECK(can_pass(p));
    p.priority = true;
    CHECK(!can_pass(p));
    p = { .stand = Stand::TURN, .passes = 2 };
    CHECK(!can_pass(p));

    // A turn waits a minute: the first ones do not sleep through theirs, the others leave the server in peace.
    CHECK(ask_again({ .position = 1, .retry = 165 }) == 25 && ask_again({ .position = 3, .retry = 240 }) == 25 && ask_again({ .position = 4, .retry = 240 }) == 240);
    CHECK(ask_again({ .retry = 200 }) == 25 && ask_again({ .position = 2, .retry = 5 }) == 5 && ask_again({ .position = 9, .retry = 0 }) == 1);

    const auto is = [](uint32_t n, Ending e) { return ending(n) == e; };
    CHECK(is(1, Ending::FIRST) && is(2, Ending::TWO) && is(3, Ending::THREE) && is(4, Ending::OTHER) && is(10, Ending::OTHER));
    CHECK(is(11, Ending::OTHER) && is(12, Ending::OTHER) && is(13, Ending::OTHER) && is(21, Ending::ONE) && is(112, Ending::OTHER) && is(122, Ending::TWO));
    return CHECK_DONE("waiting line: minutes, when to ask, passes, ranks passed");
}
