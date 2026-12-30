// source/util/sharing.cpp: which choices do something together, what is worth
// a question, and what tells two questions apart.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"
#include "util/sharing.hpp"

using namespace sharing;

namespace
{
constexpr Items ALL_BUT_SEEN = SECTIONS | USES;

void test_items()
{
    Items i{ Item::PLAY, Item::VIEW };
    CHECK(i.has(Item::PLAY) && !i.has(Item::SEEN) && !i.empty() && Items().empty());
    CHECK((i | Items{ Item::SEEN }) - i == Items{ Item::SEEN });
    CHECK((i & SECTIONS) == Items{ Item::PLAY });
    i.set(Item::PLAY, false);
    CHECK(i == Items{ Item::VIEW });
    CHECK(names({ Item::VIEW, Item::SYSTEM }) == "system,view" && names({}).empty());
}

void test_working()
{
    CHECK(working(ALL_BUT_SEEN) == ALL_BUT_SEEN && working({}).empty());
    // A section without a use goes nowhere, a use without a section has nothing to read.
    CHECK(working(SECTIONS).empty() && working(USES).empty());
    CHECK(working({ Item::SYSTEM, Item::VIEW }) == Items({ Item::SYSTEM, Item::VIEW }));
    // Downloads and history only add to another.
    CHECK(working({ Item::GAMES, Item::DOWNLOADS, Item::HISTORY }).empty());
    CHECK(working({ Item::GAMES, Item::VIEW, Item::DOWNLOADS, Item::HISTORY }) == Items({ Item::GAMES, Item::VIEW, Item::HISTORY }));
    CHECK(working({ Item::GAMES, Item::MESSAGES, Item::DOWNLOADS }).has(Item::DOWNLOADS));
    // The rankings read the games and the time played, and alone nothing else leaves.
    CHECK(working({ Item::SYSTEM, Item::HOMEBREW, Item::RANKINGS }).empty());
    CHECK(working({ Item::SYSTEM, Item::PLAY, Item::RANKINGS }) == Items({ Item::PLAY, Item::RANKINGS }));
    CHECK(working({ Item::SYSTEM, Item::PLAY, Item::RANKINGS, Item::VIEW }).has(Item::SYSTEM));
    CHECK(working({ Item::SYSTEM, Item::VIEW, Item::RANKINGS }) == Items({ Item::SYSTEM, Item::VIEW }));
    // How fast the downloads went is for those who run the server: in no
    // ranking and, alone, in no history (L-5.10-64).
    CHECK(working({ Item::TRANSFERS, Item::RANKINGS }).empty());
    CHECK(working({ Item::GAMES, Item::TRANSFERS, Item::RANKINGS }) == Items({ Item::GAMES, Item::RANKINGS }));
    CHECK(working({ Item::TRANSFERS, Item::VIEW, Item::HISTORY }) == Items({ Item::TRANSFERS, Item::VIEW }));
    CHECK(working({ Item::TRANSFERS, Item::SYSTEM, Item::VIEW, Item::HISTORY }).has(Item::HISTORY));
    // Apart from all this.
    CHECK(working({ Item::SEEN, Item::HISTORY }) == Items{ Item::SEEN });
}

void test_reading()
{
    CHECK(reading({}, USES).empty() && reading(SECTIONS, USES | SECTIONS | Items{ Item::SEEN }) == USES);
    CHECK(reading({ Item::TRANSFERS }, USES) == USES - Items({ Item::RANKINGS, Item::HISTORY }));
    CHECK(reading({ Item::PLAY, Item::TRANSFERS }, USES) == USES);
    CHECK(reading({ Item::SYSTEM }, { Item::RANKINGS, Item::VIEW }) == Items{ Item::VIEW });
}

void test_worth_asking()
{
    CHECK(worth_asking({ Item::TRANSFERS }, { Item::SYSTEM, Item::VIEW }) == Items{ Item::TRANSFERS });
    CHECK(worth_asking({ Item::TRANSFERS }, {}).empty() && worth_asking({ Item::TRANSFERS }, { Item::PLAY, Item::RANKINGS }).empty());
    const Items on{ Item::SYSTEM, Item::VIEW };
    CHECK(worth_asking({ Item::HISTORY }, on) == Items{ Item::HISTORY });
    CHECK(worth_asking({ Item::HISTORY }, {}).empty());   // all was refused before: it would keep nothing
    CHECK(worth_asking({ Item::PLAY, Item::SEEN }, {}) == Items{ Item::SEEN });
    CHECK(worth_asking(ALL_BUT_SEEN, {}) == ALL_BUT_SEEN);
}

void test_missing()
{
    CHECK(missing({}) == Missing::NOTHING && missing({ Item::SEEN }) == Missing::NOTHING);
    CHECK(missing(ALL_BUT_SEEN) == Missing::NOTHING);
    CHECK(missing({ Item::PLAY }) == Missing::USE && missing({ Item::PLAY, Item::HISTORY }) == Missing::USE);
    CHECK(missing({ Item::VIEW }) == Missing::SECTION && missing({ Item::RANKINGS, Item::SYSTEM }) == Missing::SECTION);
}

void test_print()
{
    State s;
    s.ask = { Item::RANKINGS, Item::HISTORY, Item::VIEW };
    s.accounts = 5;
    s.days = 365;
    const std::string first = print_of(s);
    CHECK(first == print_of(s));
    s.accounts = 3;
    CHECK(print_of(s) != first);
    s.accounts = 5;
    s.days = NO_LIMIT;
    CHECK(print_of(s) != first);
    // What is not asked changes nothing.
    s.ask = { Item::VIEW };
    const std::string view = print_of(s);
    s.days = 30;
    s.accounts = 1;
    CHECK(print_of(s) == view);
    CHECK(can_guess(1) && can_guess(2) && !can_guess(3));
}

void test_span()
{
    const auto is = [](int64_t days, Span::Unit unit, int64_t n) { return span_of(days).unit == unit && span_of(days).n == n; };
    CHECK(is(NO_LIMIT, Span::Unit::FOREVER, 0));
    CHECK(is(365, Span::Unit::MONTHS, 12) && is(730, Span::Unit::MONTHS, 24) && is(90, Span::Unit::MONTHS, 3));
    CHECK(is(30, Span::Unit::DAYS, 30) && is(1, Span::Unit::DAYS, 1) && is(100, Span::Unit::DAYS, 100) && is(366, Span::Unit::DAYS, 366));
}
// What a server's owner requires and proposes (SPEC.md § 5.10).
void test_wishes()
{
    State s;
    s.required = { Item::SYSTEM, Item::VIEW };
    s.proposed = { Item::PLAY };
    s.ask      = { Item::SYSTEM, Item::VIEW, Item::PLAY, Item::GAMES };
    CHECK(wish_of(s, Item::SYSTEM) == Wish::REQUIRED && wish_of(s, Item::PLAY) == Wish::PROPOSED && wish_of(s, Item::GAMES) == Wish::OPTIONAL);
    // The switches start on what is required and proposed, never on the rest.
    CHECK(first_choices(s) == Items({ Item::SYSTEM, Item::VIEW, Item::PLAY }));
    // Leaving one required choice out refuses; the proposed and the optional do not count.
    CHECK(!refuses(s, { Item::SYSTEM, Item::VIEW }) && refuses(s, { Item::SYSTEM, Item::PLAY, Item::GAMES }) && refuses(s, {}));
    State none;
    CHECK(!refuses(none, {}) && first_choices(none).empty() && owed(none).empty());

    // Owed: what is required and not on. Held from the day the server says, at once without one.
    CHECK(owed(s) == s.required);
    s.on = { Item::SYSTEM };
    CHECK(owed(s) == Items{ Item::VIEW });
    CHECK(held_at(s, 0) && held_at(s, 1'800'000'000));
    s.held_from = 1'800'000'000;
    CHECK(!held_at(s, 1'799'999'999) && held_at(s, 1'800'000'000));
    s.on = s.required;
    CHECK(owed(s).empty() && !held_at(s, 1'900'000'000));

    // What became required is another question than the one left for later.
    State before, after;
    before.ask = after.ask = { Item::SYSTEM, Item::VIEW };
    after.required         = { Item::VIEW };
    CHECK(print_of(before) != print_of(after) && print_of(after).contains("required view"));
    after.on = { Item::VIEW };
    CHECK(print_of(before) == print_of(after));
}
}   // namespace

int main()
{
    test_wishes();
    test_items();
    test_working();
    test_reading();
    test_worth_asking();
    test_missing();
    test_print();
    test_span();
    return CHECK_DONE("sharing: ok");
}
