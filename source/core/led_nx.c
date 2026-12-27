// led_nx — the console's side of core/led_hw.h: the controllers' HOME light
// through hidsys, the battery through psm. Both services are opened on first
// use and closed by led_hw_close(); a service that cannot be opened is told
// once and the light stays off (a homebrew started by hbmenu may not be
// allowed to use hidsys: the console test of OQB's idea decides the default).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <string.h>

#include "led_hw.h"
#include "nx_types.h"

#define LED_MAX_PADS 8

static bool s_hid_tried, s_hid_ok;
static bool s_psm_tried, s_psm_ok;

static bool hid_open(void)
{
    if (!s_hid_tried) {
        s_hid_tried = true;
        const Result rc = hidsysInitialize();
        s_hid_ok = R_SUCCEEDED(rc);
        if (s_hid_ok) led_log('D', "hidsys opened");
        else led_log('W', "hidsys unavailable (rc 0x%x): no controller light", (unsigned)rc);
    }
    return s_hid_ok;
}

// The controllers that have a HOME light: a right Joy-Con and a Pro Controller.
// The console's own (a Lite's) and the left Joy-Con have none worth driving.
static int pads(HidsysUniquePadId *ids)
{
    s32 total = 0;
    const Result rc = hidsysGetUniquePadIds(ids, LED_MAX_PADS, &total);
    if (R_FAILED(rc)) {
        led_log('W', "hidsysGetUniquePadIds failed (rc 0x%x)", (unsigned)rc);
        return -1;
    }
    int n = 0;
    for (s32 i = 0; i < total && i < LED_MAX_PADS; i++) {
        HidsysUniquePadType type;
        if (R_FAILED(hidsysGetUniquePadType(ids[i], &type))) {
            led_log('V', "pad %d: type unreadable", (int)i);
            continue;
        }
        led_log('V', "pad %d: type %d", (int)i, (int)type);
        if (type == HidsysUniquePadType_RightController || type == HidsysUniquePadType_FullKeyController) ids[n++] = ids[i];
    }
    return n;
}

static void to_service(const LedPattern *p, HidsysNotificationLedPattern *out)
{
    memset(out, 0, sizeof(*out));
    out->baseMiniCycleDuration = p->base & 0xF;
    out->totalMiniCycles = (u8)((p->minis ? p->minis - 1 : 0) & 0xF);
    out->totalFullCycles = p->full_cycles & 0xF;
    out->startIntensity = p->start & 0xF;
    for (int i = 0; i < p->minis && i < LED_MINI_MAX; i++) {
        out->miniCycles[i].ledIntensity = p->mini[i].intensity & 0xF;
        out->miniCycles[i].transitionSteps = p->mini[i].steps & 0xF;
        out->miniCycles[i].finalStepDuration = p->mini[i].hold & 0xF;
    }
}

int led_hw_apply(const LedPattern *pattern)
{
    if (!hid_open()) return -1;
    HidsysUniquePadId ids[LED_MAX_PADS];
    const int n = pads(ids);
    if (n <= 0) return n;
    HidsysNotificationLedPattern out;
    to_service(pattern, &out);
    int lit = 0;
    for (int i = 0; i < n; i++) {
        const Result rc = hidsysSetNotificationLedPattern(&out, ids[i]);
        if (R_SUCCEEDED(rc)) lit++;
        else led_log('W', "hidsysSetNotificationLedPattern failed (rc 0x%x)", (unsigned)rc);
    }
    return lit == 0 ? LED_HW_REFUSED : lit;
}

void led_hw_clear(void)
{
    if (!s_hid_ok) return;
    HidsysUniquePadId ids[LED_MAX_PADS];
    const int n = pads(ids);
    if (n <= 0) return;
    HidsysNotificationLedPattern off;
    memset(&off, 0, sizeof(off));   // base 0, start 0, forever: steadily dark
    for (int i = 0; i < n; i++) {
        const Result rc = hidsysSetNotificationLedPattern(&off, ids[i]);
        if (R_FAILED(rc)) led_log('W', "light off failed (rc 0x%x)", (unsigned)rc);
    }
}

int led_hw_battery_low(void)
{
    if (!s_psm_tried) {
        s_psm_tried = true;
        const Result rc = psmInitialize();
        s_psm_ok = R_SUCCEEDED(rc);
        if (!s_psm_ok) led_log('D', "psm unavailable (rc 0x%x): battery unknown", (unsigned)rc);
    }
    if (!s_psm_ok) return -1;
    u32 pct = 0;
    PsmChargerType charger = PsmChargerType_Unconnected;
    if (R_FAILED(psmGetBatteryChargePercentage(&pct)) || R_FAILED(psmGetChargerType(&charger))) return -1;
    led_log('V', "battery %u %%, charger %d", (unsigned)pct, (int)charger);
    return led_battery_low((int)pct, charger != PsmChargerType_Unconnected) ? 1 : 0;
}

uint32_t led_hw_now_ms(void)
{
    return (uint32_t)(armTicksToNs(armGetSystemTick()) / 1000000ull);
}

void led_hw_close(void)
{
    if (s_hid_ok) hidsysExit();
    if (s_psm_ok) psmExit();
    s_hid_tried = s_hid_ok = s_psm_tried = s_psm_ok = false;
}
