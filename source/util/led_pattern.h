// led_pattern — what the controllers' HOME light does, as plain data: the
// patterns of the four states (work, done, error, restart), their limits, and
// the rule that decides when a pattern is put on, renewed or taken off. Pure C
// with no console service, so the rules are host-tested; core/led.c puts the
// result on the controllers (hidsys) and core/led_hw.h is the only door to
// the console.
//
// Every repeating pattern is bounded (at most LED_MAX_FULL_CYCLES turns, well
// under a minute) and renewed by the app every LED_RENEW_MS: an app that dies
// without taking its light off leaves it on for a minute at most. Only
// "restart needed" is steady, on purpose: it stays when the app is closed.
// The values are the ones the HID service takes (hidsysSetNotificationLedPattern):
// each is 0-15, a unit of the base duration being 12.5 ms.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LedState_Off = 0,    // nothing: the light is off
    LedState_Work,       // slow pulse: something long is running
    LedState_Done,       // two flashes, then off: it ended well
    LedState_Error,      // three blinks, repeated until acknowledged
    LedState_Restart,    // steady and soft: the console must restart (stays after the app closes)
    LedState_Count
} LedState;

#define LED_MINI_MAX        16
#define LED_MAX_FULL_CYCLES 15       // the service's own limit; 0 would repeat forever
#define LED_RENEW_MS        20000u   // a bounded pattern is put on again this often
#define LED_BASE_UNIT_US    12500u   // the unit of the base duration
#define LED_LOW_BATTERY_PCT 15       // below this and not charging, the pulse gets a double blink

typedef struct {
    uint8_t intensity;    // 0-15: where this step goes to
    uint8_t steps;        // 0-15: fade steps to it (0: at once), each one a base duration
    uint8_t hold;         // 0-15: how long it stays, in base durations (0: 12.5 ms)
} LedMini;

typedef struct {
    uint8_t base;         // 0-15 × 12.5 ms; 0: steady at `start`
    uint8_t minis;        // how many of mini[] are used (1-16)
    uint8_t full_cycles;  // 1-15 turns; 0: forever (only the steady pattern)
    uint8_t start;        // 0-15: the intensity before the first step
    LedMini mini[LED_MINI_MAX];
} LedPattern;

// The pattern of a state. `low_battery` adds the double blink to the work pulse.
// False for LedState_Off (the light is taken off, no pattern) and an unknown state.
bool led_pattern_for(LedState state, bool low_battery, LedPattern *out);

// Whether a pattern repeats until renewed (work, error, restart) or runs once (done).
bool led_state_renews(LedState state);

// How long one run of the pattern lasts, in ms (all its turns): an estimate
// from its steps and holds, 0 for the steady one, which has no end.
uint32_t led_pattern_ms(const LedPattern *pattern);

// A low battery: under LED_LOW_BATTERY_PCT, and the console not on a charger.
bool led_battery_low(int percent, bool charging);

// Short stable names for the journal: "off", "work", "done", "error", "restart".
const char *led_state_name(LedState state);

// What has been put on the controllers, to decide the next move.
typedef struct {
    LedState applied;    // the state last put on (meaningful when lit)
    bool     low;        // with the low-battery blink or not
    bool     lit;        // something is on the controllers (or a "done" still running)
    uint32_t at_ms;      // when it was put on
} LedTrack;

typedef enum {
    LedAct_None = 0,     // leave it as it is
    LedAct_Apply,        // put the state's pattern on (first time, changed, or renewal)
    LedAct_Clear,        // take the light off
} LedAct;

// One look at the light. `want` is the state the app is in, `enabled` the
// setting (off: the light is cleared, whatever the state), `low` the battery,
// `now_ms` a monotonic clock. The track is updated as if the action was done.
LedAct led_track_step(LedTrack *track, LedState want, bool enabled, bool low, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
