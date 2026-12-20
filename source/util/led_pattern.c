// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "led_pattern.h"

#include <string.h>

static void add(LedPattern *p, uint8_t intensity, uint8_t steps, uint8_t hold)
{
    if (p->minis >= LED_MINI_MAX) return;
    p->mini[p->minis].intensity = intensity;
    p->mini[p->minis].steps = steps;
    p->mini[p->minis].hold = hold;
    p->minis++;
}

bool led_pattern_for(LedState state, bool low_battery, LedPattern *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    switch (state) {
    case LedState_Work:
        // A pulse: up in 1.5 s, down in 1.5 s, 15 turns (45 s).
        out->base = 8;
        out->full_cycles = LED_MAX_FULL_CYCLES;
        add(out, 15, 15, 0);
        add(out, 0, 15, 0);
        if (low_battery) {
            // Then two blinks: the console is on its battery and nearly empty.
            add(out, 15, 0, 2);
            add(out, 0, 0, 2);
            add(out, 15, 0, 2);
            add(out, 0, 0, 6);
            out->full_cycles = 10;   // a longer turn: still under a minute
        }
        return true;
    case LedState_Done:
        // Two flashes, once.
        out->base = 4;
        out->full_cycles = 1;
        add(out, 15, 2, 3);
        add(out, 0, 2, 3);
        add(out, 15, 2, 3);
        add(out, 0, 2, 3);
        return true;
    case LedState_Error:
        // Three blinks and a pause, until acknowledged (renewed).
        out->base = 4;
        out->full_cycles = LED_MAX_FULL_CYCLES;
        for (int i = 0; i < 3; i++) {
            add(out, 15, 0, 5);
            add(out, 0, 0, 5);
        }
        add(out, 0, 0, 15);
        return true;
    case LedState_Restart:
        // Steady and soft: base 0 keeps the light at `start` with no end.
        out->base = 0;
        out->full_cycles = 0;
        out->start = 4;
        add(out, 4, 0, 0);
        return true;
    default:
        return false;
    }
}

bool led_state_renews(LedState state)
{
    return state == LedState_Work || state == LedState_Error || state == LedState_Restart;
}

uint32_t led_pattern_ms(const LedPattern *p)
{
    if (!p || p->base == 0 || p->full_cycles == 0) return 0;
    uint32_t one = 0;   // one turn, in base units × 2 (a hold of 0 is a single 12.5 ms)
    for (int i = 0; i < p->minis; i++) {
        const uint32_t steps = p->mini[i].steps;
        const uint32_t hold = p->mini[i].hold;
        one += steps * p->base * 2u + (hold ? hold * p->base * 2u : 2u);
    }
    return one * p->full_cycles * (LED_BASE_UNIT_US / 2u) / 1000u;
}

bool led_battery_low(int percent, bool charging)
{
    return percent >= 0 && percent < LED_LOW_BATTERY_PCT && !charging;
}

const char *led_state_name(LedState state)
{
    switch (state) {
    case LedState_Off: return "off";
    case LedState_Work: return "work";
    case LedState_Done: return "done";
    case LedState_Error: return "error";
    case LedState_Restart: return "restart";
    default: return "?";
    }
}

LedAct led_track_step(LedTrack *t, LedState want, bool enabled, bool low, uint32_t now_ms)
{
    if (!enabled || want == LedState_Off || want >= LedState_Count) {
        if (!t->lit) return LedAct_None;
        t->lit = false;
        t->applied = LedState_Off;
        return LedAct_Clear;
    }
    low = low && want == LedState_Work;   // only the pulse carries the battery blink
    if (want == LedState_Done) {
        if (t->lit && t->applied == LedState_Done) {
            // It runs once and goes out by itself: forget it when it is over.
            LedPattern p;
            led_pattern_for(LedState_Done, false, &p);
            if ((uint32_t)(now_ms - t->at_ms) >= led_pattern_ms(&p) + 500u) t->lit = false;
            return LedAct_None;
        }
    } else if (t->lit && t->applied == want && t->low == low && (uint32_t)(now_ms - t->at_ms) < LED_RENEW_MS) {
        return LedAct_None;
    }
    t->lit = true;
    t->applied = want;
    t->low = low;
    t->at_ms = now_ms;
    return LedAct_Apply;
}
