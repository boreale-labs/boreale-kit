// Host tests for source/core/led.c: the states the app goes through, what is
// put on the controllers and when, with a fake console (core/led_hw.h).
#include "check.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "led.h"
#include "led_hw.h"

// ---- the fake console
static uint32_t s_now;
static int      s_applies, s_clears, s_closes, s_battery_reads;
static int      s_pads = 2;          // controllers reached; <0: service refused
static int      s_battery = 0;       // led_hw_battery_low's answer
static LedPattern s_last;

int led_hw_apply(const LedPattern *p)
{
    s_applies++;
    s_last = *p;
    return s_pads;
}
void led_hw_clear(void) { s_clears++; }
int led_hw_battery_low(void) { s_battery_reads++; return s_battery; }
uint32_t led_hw_now_ms(void) { return s_now; }
void led_hw_close(void) { s_closes++; }

// ---- the journal
static char s_lines[64][160];
static int  s_nlines;
static bool log_on(char level) { (void)level; return true; }
static void log_write(char level, const char *text)
{
    if (s_nlines < 64) snprintf(s_lines[s_nlines++], sizeof(s_lines[0]), "%c %s", level, text);
}
static bool logged(const char *part)
{
    for (int i = 0; i < s_nlines; i++)
        if (strstr(s_lines[i], part)) return true;
    return false;
}

// Time moves on and the light is looked at, like the app's loop.
static void advance(uint32_t ms)
{
    s_now += ms;
    led_tick();
}

static void reset(void)
{
    led_shutdown();
    led_set_enabled(false);
    led_set_restart(false);
    led_ack();
    s_applies = s_clears = s_closes = s_battery_reads = 0;
    s_pads = 2;
    s_battery = 0;
    s_nlines = 0;
    s_now += 100000;   // the throttles of the last test are long past
    led_tick();
    s_applies = s_clears = 0;
}

static void test_setting_off(void)
{
    reset();
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 0 && s_clears == 0);   // off by default: no light
    CHECK(led_state() == LedState_Work);
    led_work_end(false);
    advance(1000);
    CHECK(s_applies == 0 && s_clears == 0);
    led_ack();
}

// A console that refuses the light (a Switch 2) is asked once, then left alone.
// Run last: the refusal holds for the whole run.
static void test_refused_once(void)
{
    reset();
    led_set_enabled(true);
    s_pads = LED_HW_REFUSED;
    led_preview();
    advance(1000);
    CHECK(s_applies == 1 && logged("refused"));
    s_nlines = 0;
    led_set_enabled(false);
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    advance(LED_RENEW_MS);
    led_work_end(false);
    advance(1000);
    led_shutdown();
    CHECK(s_applies == 1 && s_clears == 0);
    CHECK(!logged("W "));
}

static void test_work_done(void)
{
    reset();
    led_set_enabled(true);
    CHECK(led_enabled());
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 1 && s_last.full_cycles > 0 && s_last.mini[0].intensity == 15);
    advance(5000);
    CHECK(s_applies == 1);                    // left running
    advance(LED_RENEW_MS);
    CHECK(s_applies == 2);                    // renewed
    // Nested tasks: the pulse stops with the last one.
    led_work_begin();
    led_work_end(true);
    advance(1000);
    CHECK(led_state() == LedState_Work);
    led_work_end(true);
    CHECK(led_state() == LedState_Done);
    advance(1000);
    CHECK(s_applies == 3 && s_last.full_cycles == 1);   // the two flashes
    // They go out by themselves; the state ends and nothing more is put on.
    advance(5000);
    CHECK(led_state() == LedState_Off);
    CHECK(s_applies == 3);
    CHECK(logged("light state work -> done") || logged("work -> done"));
}

static void test_error_until_ack(void)
{
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    led_work_end(false);
    advance(1000);
    CHECK(led_state() == LedState_Error && s_last.mini[0].intensity == 15 && s_last.mini[0].hold == 5);
    const int n = s_applies;
    advance(LED_RENEW_MS);
    CHECK(s_applies == n + 1);                // repeated until acknowledged
    led_ack();
    advance(1000);
    CHECK(led_state() == LedState_Off && s_clears == 1);
    // One failure among several: the end is an error, not the flashes.
    led_work_begin();
    led_work_begin();
    led_work_end(false);
    led_work_end(true);
    CHECK(led_state() == LedState_Error);
    led_ack();
    // A new task answers an error not yet acknowledged.
    led_work_end(true);   // none running: told, nothing changes
    CHECK(logged("none running"));
    led_work_begin();
    CHECK(led_state() == LedState_Work);
    led_work_end(true);
}

static void test_no_controller_or_refused(void)
{
    reset();
    led_set_enabled(true);
    s_pads = 0;   // no controller
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 1 && logged("no controller"));
    s_pads = -1;  // the service refuses
    advance(LED_RENEW_MS);
    CHECK(s_applies == 2 && logged("refused"));
    s_pads = 2;   // one is connected: found at the next renewal
    advance(LED_RENEW_MS);
    CHECK(s_applies == 3 && logged("on 2 controller"));
    led_work_end(true);
}

static void test_low_battery(void)
{
    reset();
    led_set_enabled(true);
    s_battery = 1;
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 1 && s_last.minis > 2);   // the pulse and the blinks
    // The battery is not read at each tick.
    const int reads = s_battery_reads;
    advance(1000);
    advance(1000);
    CHECK(s_battery_reads == reads);
    led_work_end(true);
    advance(1000);
    // Only the pulse is asked about it: the end flashes read nothing.
    const int r2 = s_battery_reads;
    advance(6000);
    CHECK(s_battery_reads == r2);
}

static void test_restart_light(void)
{
    reset();
    led_set_enabled(true);
    led_set_restart(true);
    advance(1000);
    CHECK(s_applies == 1 && s_last.base == 0 && s_last.start > 0);
    // Work over it, then back to the steady light.
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 2 && s_last.base != 0);
    led_work_end(true);
    advance(1000);
    advance(6000);
    CHECK(led_state() == LedState_Restart);
    CHECK(s_applies == 4 && s_last.base == 0);   // the flashes, then the steady light
    // The app closes: the restart light stays.
    const int clears = s_clears;
    led_shutdown();
    CHECK(s_clears == clears && s_closes >= 1 && logged("left on"));
}

static void test_shutdown_clears(void)
{
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    CHECK(s_applies == 1);
    led_shutdown();
    CHECK(s_clears == 1 && s_closes == 1);
    // Closing while work runs and a restart is wanted: the steady light goes on.
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    led_set_restart(true);
    const int a = s_applies;
    led_shutdown();
    CHECK(s_applies == a + 1 && s_last.base == 0);
}

static void test_turning_off_and_preview(void)
{
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    led_set_enabled(false);
    CHECK(s_clears == 1);
    advance(1000);
    CHECK(s_applies == 1 && s_clears == 1);
    led_work_end(true);
    // The preview: a single end flash, without any work.
    reset();
    led_set_enabled(true);
    led_preview();
    led_tick();
    CHECK(s_applies == 1 && s_last.full_cycles == 1);
    CHECK(logged("preview"));
}

static void test_slow_loop_still_shows_the_flashes(void)
{
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    led_work_end(true);
    advance(30000);   // the loop looks only now, long after the flashes' length
    CHECK(s_applies == 2 && s_last.full_cycles == 1);
    advance(30000);
    CHECK(led_state() == LedState_Off);
}

static void test_throttle(void)
{
    reset();
    led_set_enabled(true);
    led_work_begin();
    advance(1000);
    const int n = s_applies;
    led_tick();
    led_tick();
    CHECK(s_applies == n);   // looked at no more than every half second
    led_work_end(true);
}

int main(void)
{
    led_set_logger(log_on, log_write);
    test_setting_off();
    test_work_done();
    test_error_until_ack();
    test_no_controller_or_refused();
    test_low_battery();
    test_restart_light();
    test_shutdown_clears();
    test_turning_off_and_preview();
    test_slow_loop_still_shows_the_flashes();
    test_throttle();
    test_refused_once();
    return CHECK_DONE("led");
}
