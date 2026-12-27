// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "led.h"

#include <stdarg.h>
#include <stdio.h>

#include "led_hw.h"

#define LED_TICK_MS    500u     // the light is looked at no more often than this
#define LED_BATTERY_MS 30000u   // the battery is read no more often than this

static struct {
    LedLogOn    log_on;
    LedLogWrite log_write;
    bool        enabled;
    bool        refused;        // the console refuses the light: left alone for the run
    int         work;           // tasks running
    bool        error;          // a task failed, not acknowledged
    bool        restart;        // the console must restart
    bool        done;           // the end flashes are wanted
    bool        done_started;   // a tick has put them on (the window runs from then)
    uint32_t    done_at;
    uint32_t    done_ms;        // how long they run
    LedTrack    track;
    uint32_t    last_tick;
    bool        ticked;
    uint32_t    battery_at;
    bool        battery_read;
    bool        low;
    LedState    last_want;      // for a line when the state changes
} s;

void led_set_logger(LedLogOn on, LedLogWrite write)
{
    s.log_on = on;
    s.log_write = write;
}

void led_log(char level, const char *fmt, ...)
{
    if (!s.log_write || (s.log_on && !s.log_on(level))) return;
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    s.log_write(level, line);
}

static void clear_light(const char *why)
{
    led_hw_clear();
    led_log('D', "light off (%s)", why);
}

void led_set_enabled(bool enabled)
{
    if (s.enabled == enabled) return;
    s.enabled = enabled;
    led_log('I', "controller light %s", enabled ? "on" : "off");
    if (!enabled && s.track.lit) {
        s.track.lit = false;
        clear_light("setting off");
    }
}

bool led_enabled(void) { return s.enabled; }

void led_work_begin(void)
{
    s.work++;
    s.error = false;   // a new task answers the last error
    s.done = false;
    led_log('D', "work begins (%d running)", s.work);
}

// Every pattern goes through here: a refusal is told once, and ends the asking.
static int apply_light(const LedPattern *p)
{
    const int n = led_hw_apply(p);
    if (n == LED_HW_REFUSED) {
        s.refused = true;
        s.track.lit = false;
        led_log('I', "the console refuses the controller light: not asked again in this run");
    }
    return n;
}

static void start_done(void)
{
    LedPattern p;
    led_pattern_for(LedState_Done, false, &p);
    s.done = true;
    s.done_started = false;
    s.done_ms = led_pattern_ms(&p);
}

void led_work_end(bool ok)
{
    if (s.work <= 0) {
        led_log('W', "work ends with none running (ok %d)", ok ? 1 : 0);
        return;
    }
    s.work--;
    led_log('D', "work ends (ok %d, %d still running)", ok ? 1 : 0, s.work);
    if (!ok) {
        s.error = true;
        led_log('I', "a task failed: error light until acknowledged");
    } else if (s.work == 0 && !s.error) {
        start_done();
    }
}

void led_ack(void)
{
    if (!s.error) return;
    s.error = false;
    led_log('I', "error acknowledged");
}

void led_set_restart(bool needed)
{
    if (s.restart == needed) return;
    s.restart = needed;
    led_log('I', "restart light %s", needed ? "wanted" : "no longer wanted");
}

void led_preview(void)
{
    led_log('D', "preview: one end flash");
    start_done();
    s.last_tick = 0;
    s.ticked = false;   // look at it on the next tick, without the throttle
}

LedState led_state(void)
{
    if (s.work > 0) return LedState_Work;
    if (s.error) return LedState_Error;
    // The flashes are wanted until the loop has seen them and their time is over:
    // a loop slower than their length still shows them once.
    if (s.done) {
        if (!s.done_started || (uint32_t)(led_hw_now_ms() - s.done_at) < s.done_ms) return LedState_Done;
        s.done = false;
    }
    if (s.restart) return LedState_Restart;
    return LedState_Off;
}

static bool battery_low(uint32_t now)
{
    if (!s.battery_read || (uint32_t)(now - s.battery_at) >= LED_BATTERY_MS) {
        const int r = led_hw_battery_low();
        s.battery_read = true;
        s.battery_at = now;
        const bool low = r > 0;
        if (low != s.low) led_log('D', "battery low %d (read %d)", low ? 1 : 0, r);
        s.low = low;
    }
    return s.low;
}

void led_tick(void)
{
    const uint32_t now = led_hw_now_ms();
    if (s.ticked && (uint32_t)(now - s.last_tick) < LED_TICK_MS) return;
    s.ticked = true;
    s.last_tick = now;

    const LedState want = led_state();
    if (want == LedState_Done && !s.done_started) {
        s.done_started = true;
        s.done_at = now;
    }
    if (want != s.last_want) {
        led_log('I', "light state %s -> %s", led_state_name(s.last_want), led_state_name(want));
        s.last_want = want;
    }
    const bool on = s.enabled && !s.refused;
    const bool low = on && want == LedState_Work && battery_low(now);
    const LedAct act = led_track_step(&s.track, want, on, low, now);
    if (act == LedAct_Clear) {
        clear_light("nothing to show");
    } else if (act == LedAct_Apply) {
        LedPattern p;
        if (!led_pattern_for(want, low, &p)) return;
        const int n = apply_light(&p);
        if (n < 0) led_log('W', "light %s refused by the console", led_state_name(want));
        else if (n == 0) led_log('D', "light %s: no controller with a HOME light", led_state_name(want));
        else led_log('D', "light %s on %d controller(s)%s", led_state_name(want), n, low ? " (low battery)" : "");
    } else {
        led_log('V', "tick: %s, nothing to do", led_state_name(want));
    }
}

void led_shutdown(void)
{
    led_log('I', "shutdown (state %s)", led_state_name(led_state()));
    // The restart light is meant to outlive the app: it is left on, or put on
    // now over what the app was showing. Everything else goes out.
    if (s.restart && s.enabled && !s.refused) {
        if (!(s.track.lit && s.track.applied == LedState_Restart)) {
            LedPattern p;
            led_pattern_for(LedState_Restart, false, &p);
            const int n = apply_light(&p);
            led_log('D', "restart light put on for the exit (%d controller(s))", n);
        } else {
            led_log('D', "restart light left on");
        }
    } else if (s.track.lit) {
        clear_light("app closing");
    }
    s.track.lit = false;
    s.work = 0;
    s.done = false;
    led_hw_close();
}
