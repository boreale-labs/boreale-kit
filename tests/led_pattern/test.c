// Host tests for source/util/led_pattern.c: the patterns of the four states,
// their bounds, and when the light is put on, renewed or taken off.
#include "check.h"
#include <string.h>

#include "led_pattern.h"

static void test_bounds(void)
{
    // Every state's pattern stays inside what the service takes.
    for (int s = LedState_Work; s < LedState_Count; s++) {
        for (int low = 0; low < 2; low++) {
            LedPattern p;
            CHECK(led_pattern_for((LedState)s, low, &p));
            CHECK(p.base <= 15 && p.start <= 15 && p.full_cycles <= LED_MAX_FULL_CYCLES);
            CHECK(p.minis >= 1 && p.minis <= LED_MINI_MAX);
            for (int i = 0; i < p.minis; i++) CHECK(p.mini[i].intensity <= 15 && p.mini[i].steps <= 15 && p.mini[i].hold <= 15);
        }
    }
    LedPattern p;
    CHECK(!led_pattern_for(LedState_Off, false, &p));
    CHECK(!led_pattern_for(LedState_Count, false, &p));
    CHECK(!led_pattern_for(LedState_Work, false, NULL));
}

static void test_repeating_is_bounded(void)
{
    // Work and error repeat, but never forever: a dead app leaves a minute of light at most.
    LedPattern w, e, d, r;
    led_pattern_for(LedState_Work, false, &w);
    led_pattern_for(LedState_Error, false, &e);
    led_pattern_for(LedState_Done, false, &d);
    led_pattern_for(LedState_Restart, false, &r);
    CHECK(w.full_cycles >= 1 && e.full_cycles >= 1);
    CHECK(led_pattern_ms(&w) > 0 && led_pattern_ms(&w) <= 60000u);
    CHECK(led_pattern_ms(&e) > 0 && led_pattern_ms(&e) <= 60000u);
    CHECK(led_pattern_ms(&d) > 0 && led_pattern_ms(&d) < 3000u && d.full_cycles == 1);
    // The renewal comes before the pattern ends.
    CHECK(led_pattern_ms(&w) > LED_RENEW_MS && led_pattern_ms(&e) > LED_RENEW_MS);
    // The restart light is steady on purpose: base 0 keeps it at `start`, no end.
    CHECK(r.base == 0 && r.full_cycles == 0 && r.start > 0 && led_pattern_ms(&r) == 0);
    CHECK(led_state_renews(LedState_Work) && led_state_renews(LedState_Error) && led_state_renews(LedState_Restart));
    CHECK(!led_state_renews(LedState_Done) && !led_state_renews(LedState_Off));
}

static void test_low_battery(void)
{
    LedPattern normal, low;
    led_pattern_for(LedState_Work, false, &normal);
    led_pattern_for(LedState_Work, true, &low);
    CHECK(low.minis > normal.minis);
    CHECK(led_pattern_ms(&low) <= 60000u && led_pattern_ms(&low) > LED_RENEW_MS);
    // The blink is added after the pulse: the pulse itself is the same.
    CHECK(memcmp(low.mini, normal.mini, (size_t)normal.minis * sizeof(LedMini)) == 0);
    // Only the pulse has it.
    LedPattern e1, e2;
    led_pattern_for(LedState_Error, false, &e1);
    led_pattern_for(LedState_Error, true, &e2);
    CHECK(memcmp(&e1, &e2, sizeof(e1)) == 0);
    CHECK(led_battery_low(14, false) && !led_battery_low(15, false) && !led_battery_low(5, true));
    CHECK(!led_battery_low(-1, false));   // unknown is not low
}

static void test_names(void)
{
    CHECK(strcmp(led_state_name(LedState_Work), "work") == 0 && strcmp(led_state_name(LedState_Off), "off") == 0);
    CHECK(strcmp(led_state_name(LedState_Count), "?") == 0);
}

static void test_track_lifecycle(void)
{
    LedTrack t;
    memset(&t, 0, sizeof(t));
    // Nothing wanted, nothing lit: nothing to do.
    CHECK(led_track_step(&t, LedState_Off, true, false, 0) == LedAct_None);
    // Work starts: put on once, then left alone.
    CHECK(led_track_step(&t, LedState_Work, true, false, 1000) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Work, true, false, 1500) == LedAct_None);
    CHECK(led_track_step(&t, LedState_Work, true, false, 1000 + LED_RENEW_MS - 1) == LedAct_None);
    // Renewed every LED_RENEW_MS.
    CHECK(led_track_step(&t, LedState_Work, true, false, 1000 + LED_RENEW_MS) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Work, true, false, 1000 + LED_RENEW_MS + 10) == LedAct_None);
    // The battery getting low changes the pulse at once; not low again, too.
    CHECK(led_track_step(&t, LedState_Work, true, true, 22000) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Work, true, true, 22100) == LedAct_None);
    CHECK(led_track_step(&t, LedState_Work, true, false, 22200) == LedAct_Apply);
    // Work ends in an error: another pattern at once, renewed too.
    CHECK(led_track_step(&t, LedState_Error, true, false, 23000) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Error, true, false, 23000 + LED_RENEW_MS) == LedAct_Apply);
    // Acknowledged: the light goes off, once.
    CHECK(led_track_step(&t, LedState_Off, true, false, 50000) == LedAct_Clear);
    CHECK(led_track_step(&t, LedState_Off, true, false, 50500) == LedAct_None);
}

static void test_track_done(void)
{
    LedTrack t;
    memset(&t, 0, sizeof(t));
    LedPattern d;
    led_pattern_for(LedState_Done, false, &d);
    const uint32_t len = led_pattern_ms(&d);
    CHECK(led_track_step(&t, LedState_Work, true, false, 0) == LedAct_Apply);
    // The end: the flashes run once, never renewed, and go out by themselves.
    CHECK(led_track_step(&t, LedState_Done, true, false, 100) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Done, true, false, 100 + len / 2) == LedAct_None);
    CHECK(led_track_step(&t, LedState_Done, true, false, 100 + len + 5000) == LedAct_None);
    // After them, the light has nothing left to clear.
    CHECK(led_track_step(&t, LedState_Off, true, false, 100 + len + 6000) == LedAct_None);
    // Straight into a restart light: it replaces the flashes.
    CHECK(led_track_step(&t, LedState_Done, true, false, 90000) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Restart, true, false, 90000 + len) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Restart, true, false, 90000 + len + 10) == LedAct_None);
}

static void test_track_setting_off(void)
{
    LedTrack t;
    memset(&t, 0, sizeof(t));
    // Setting off: never lit, whatever the state.
    CHECK(led_track_step(&t, LedState_Work, false, false, 0) == LedAct_None);
    CHECK(led_track_step(&t, LedState_Error, false, false, 100) == LedAct_None);
    // Turned off while lit: cleared at once.
    CHECK(led_track_step(&t, LedState_Work, true, false, 200) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Work, false, false, 300) == LedAct_Clear);
    CHECK(led_track_step(&t, LedState_Work, false, false, 400) == LedAct_None);
    // An unknown state is nothing.
    CHECK(led_track_step(&t, LedState_Count, true, false, 500) == LedAct_None);
}

static void test_track_clock_wrap(void)
{
    // The clock wraps after 49 days: a renewal across the wrap still comes on time.
    LedTrack t;
    memset(&t, 0, sizeof(t));
    const uint32_t near_end = 0xFFFFFFFFu - 5000u;
    CHECK(led_track_step(&t, LedState_Work, true, false, near_end) == LedAct_Apply);
    CHECK(led_track_step(&t, LedState_Work, true, false, near_end + 1000u) == LedAct_None);
    CHECK(led_track_step(&t, LedState_Work, true, false, near_end + LED_RENEW_MS) == LedAct_Apply);
}

int main(void)
{
    test_bounds();
    test_repeating_is_bounded();
    test_low_battery();
    test_names();
    test_track_lifecycle();
    test_track_done();
    test_track_setting_off();
    test_track_clock_wrap();
    return CHECK_DONE("led_pattern");
}
