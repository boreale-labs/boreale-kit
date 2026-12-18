// sys_platform — which system software the app runs on: Atmosphère, kaiHEN
// (the Switch 2 homebrew environment), or something else; and whether the
// console is a Switch 2. Pure: the console's facts come from sysinfo_get()
// (core/sysinfo.c), so the rules are tested on the host and an app asks one
// question instead of reading Atmosphère's flags and the model itself.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once
#include "nx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SysPlatform_Unknown = 0, // nothing read yet
    SysPlatform_Atmosphere,  // Atmosphère (Switch 1)
    SysPlatform_KaiHen,      // kaiHEN (Switch 2): no Atmosphère, no exosphère, no sysmodule
    SysPlatform_Other,       // stock firmware, or a custom firmware the app does not know
} SysPlatform;

// setsysGetProductModel's value. libnx and libounce define none for the
// Switch 2 (1 Nx, 2 Copper, 3 Iowa, 4 Hoag, 5 Calcio, 6 Aula), so any other
// non-zero value is kept as SysModel_Unknown, never mistaken for a Switch 1.
typedef enum {
    SysModel_NotRead = 0,    // could not be read
    SysModel_Switch1,        // a model libnx lists
    SysModel_Unknown,        // a value libnx does not list (a Switch 2 reads so)
} SysModel;

typedef struct {
    bool is_atmosphere;      // SysInfo.is_atmosphere
    bool kaihen_marker;      // SysInfo.kaihen_marker (see core/sysinfo.h)
    u32  product_model;      // SysInfo.product_model, 0 when not read
} SysPlatformFacts;

SysPlatform sys_platform_classify(const SysPlatformFacts *facts);
SysModel    sys_model_classify(u32 product_model);

// True on a Switch 2: under kaiHEN, which exists only there, or on a model
// no Switch 1 has. False under Atmosphère (Switch 1 only) and when it cannot
// be told.
bool sys_platform_is_switch2(const SysPlatformFacts *facts);

// Short stable names for logs, reports and the Home Assistant device:
// "atmosphere", "kaihen", "other", "unknown"; "switch1", "unknown", "not read".
const char *sys_platform_name(SysPlatform platform);
const char *sys_model_name(SysModel model);

// The facts of this console (sysinfo_get's, cached) and what they give.
void        sys_platform_facts(SysPlatformFacts *out);
SysPlatform sys_platform_get(void);
bool        sys_platform_get_is_switch2(void);

#ifdef __cplusplus
}
#endif
