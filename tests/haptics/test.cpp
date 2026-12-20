// Host tests for source/util/haptics.cpp: the patterns stay gentle and short,
// and the gate lets a feedback through only when the setting is on and the
// last one is far enough behind.
#include "check.h"

#include <initializer_list>

#include "util/haptics.hpp"

using haptics::Event;
using haptics::Gate;

static void test_patterns()
{
    for (Event e : { Event::CONFIRM, Event::DONE, Event::ERROR })
    {
        const auto p = haptics::pattern(e);
        CHECK(p.count > 0 && p.pulses != nullptr);
        CHECK(haptics::total_ms(p) > 0 && haptics::total_ms(p) <= haptics::MAX_TOTAL_MS);
        for (int i = 0; i < p.count; i++)
        {
            CHECK(p.pulses[i].ms > 0);
            CHECK(p.pulses[i].low <= haptics::MAX_STRENGTH && p.pulses[i].high <= haptics::MAX_STRENGTH);
        }
        // never ends on a pause, never starts on one
        CHECK(p.pulses[0].low + p.pulses[0].high > 0);
        CHECK(p.pulses[p.count - 1].low + p.pulses[p.count - 1].high > 0);
        CHECK(haptics::name(e)[0] != '?');
    }
    CHECK(haptics::pattern(Event::COUNT_).count == 0);
    // the error is felt more than the confirmation
    CHECK(haptics::total_ms(haptics::pattern(Event::ERROR)) > haptics::total_ms(haptics::pattern(Event::CONFIRM)));
}

static void test_gate()
{
    Gate g;
    CHECK(g.admit(Event::DONE, 10000, false) == Gate::Verdict::OFF);
    CHECK(g.admit(Event::DONE, 10000, true) == Gate::Verdict::PLAY);
    // another one right after: too soon, the same one: too soon first
    CHECK(g.admit(Event::ERROR, 10100, true) == Gate::Verdict::TOO_SOON);
    CHECK(g.admit(Event::DONE, 10100, true) == Gate::Verdict::TOO_SOON);
    // past the gap another event plays, the same one still waits
    CHECK(g.admit(Event::ERROR, 10400, true) == Gate::Verdict::PLAY);
    CHECK(g.admit(Event::DONE, 10800, true) == Gate::Verdict::REPEAT);
    CHECK(g.admit(Event::DONE, 12100, true) == Gate::Verdict::PLAY);
    // a refused one does not move the clock
    CHECK(g.admit(Event::CONFIRM, 12200, true) == Gate::Verdict::TOO_SOON);
    CHECK(g.admit(Event::CONFIRM, 12500, true) == Gate::Verdict::PLAY);
    // a loop of errors buzzes once per SAME_EVENT_MS at most
    int played = 0;
    for (int64_t t = 20000; t < 26000; t += 100)
        played += g.admit(Event::ERROR, t, true) == Gate::Verdict::PLAY;
    CHECK(played == 3);
    g.reset();
    CHECK(g.admit(Event::ERROR, 0, true) == Gate::Verdict::PLAY);
    CHECK(g.admit(Event::COUNT_, 5000, true) == Gate::Verdict::OFF);
    CHECK(haptics::verdict_name(Gate::Verdict::REPEAT)[0] == 'r');
}

int main()
{
    test_patterns();
    test_gate();
    return CHECK_DONE("haptics assertions passed");
}
