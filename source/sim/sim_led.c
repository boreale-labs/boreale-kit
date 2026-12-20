// sim_led — the desktop simulator's side of core/led_hw.h: no controller, so
// the light is a journal line, and the battery is whatever the environment says
// (`<APP>_SIM_BATTERY_LOW=1`, none by default).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#define _POSIX_C_SOURCE 200809L
#include <time.h>

#include "../core/led_hw.h"
#include "../core/sim_env.h"
#include "app_id.h"

int led_hw_apply(const LedPattern *p)
{
    led_log('V', "sim light: base %u, %u mini cycles, %u turns, start %u (about %u ms)", (unsigned)p->base, (unsigned)p->minis,
            (unsigned)p->full_cycles, (unsigned)p->start, (unsigned)led_pattern_ms(p));
    return 1;
}

void led_hw_clear(void) { led_log('V', "sim light: off"); }

int led_hw_battery_low(void)
{
    return sim_env_flag(APP_ENV "_SIM_BATTERY_LOW") ? 1 : 0;
}

uint32_t led_hw_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

void led_hw_close(void) {}
