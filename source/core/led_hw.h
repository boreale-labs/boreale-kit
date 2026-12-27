// led_hw — the one door from core/led.c to the console: the controllers'
// light (hidsys), the battery (psm) and the clock. core/led_nx.c is the
// console's, sim/sim_led.c the desktop simulator's (a journal line instead of
// a light), a fake in the host tests. No allocation.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdint.h>

#include "util/led_pattern.h"

#ifdef __cplusplus
extern "C" {
#endif

// The console took none of the patterns it was sent (a Switch 2 does this):
// it is not asked again in this run.
#define LED_HW_REFUSED (-2)

// Puts `pattern` on every controller that has a HOME light (a right Joy-Con,
// a Pro Controller). Returns how many it reached, 0 when none is connected,
// -1 when the service is not there or its controllers cannot be listed, and
// LED_HW_REFUSED when every controller refused the pattern.
int led_hw_apply(const LedPattern *pattern);

// Takes the light off every such controller (a steady 0), whatever pattern
// it was running.
void led_hw_clear(void);

// 1 when the battery is low and the console not charging, 0 when not, -1
// when it cannot be read.
int led_hw_battery_low(void);

// A monotonic clock in ms (wraps after 49 days: compare by subtraction).
uint32_t led_hw_now_ms(void);

// Lets go of the services (hidsys, psm), after led_hw_clear().
void led_hw_close(void);

// A journal line from the hardware side: level E, W, I, D or V, printf-style.
void led_log(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#ifdef __cplusplus
}
#endif
