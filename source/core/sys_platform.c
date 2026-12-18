// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "sys_platform.h"
#include "sysinfo.h"

SysModel sys_model_classify(u32 product_model)
{
    if (product_model == 0) return SysModel_NotRead;
    // SetSysProductModel: 1 Nx, 2 Copper, 3 Iowa, 4 Hoag, 5 Calcio, 6 Aula.
    return product_model <= 6 ? SysModel_Switch1 : SysModel_Unknown;
}

SysPlatform sys_platform_classify(const SysPlatformFacts *f)
{
    if (!f) return SysPlatform_Unknown;
    // Atmosphère wins: its exosphère answers, a stray /kaihen folder on a
    // Switch 1's card does not make it a Switch 2.
    if (f->is_atmosphere) return SysPlatform_Atmosphere;
    if (f->kaihen_marker) return SysPlatform_KaiHen;
    return SysPlatform_Other;
}

bool sys_platform_is_switch2(const SysPlatformFacts *f)
{
    if (!f) return false;
    switch (sys_platform_classify(f)) {
    case SysPlatform_KaiHen:    return true;
    case SysPlatform_Atmosphere: return false;
    default:                    return sys_model_classify(f->product_model) == SysModel_Unknown;
    }
}

const char *sys_platform_name(SysPlatform p)
{
    switch (p) {
    case SysPlatform_Atmosphere: return "atmosphere";
    case SysPlatform_KaiHen:     return "kaihen";
    case SysPlatform_Other:      return "other";
    default:                     return "unknown";
    }
}

const char *sys_model_name(SysModel m)
{
    switch (m) {
    case SysModel_Switch1: return "switch1";
    case SysModel_Unknown: return "unknown";
    default:               return "not read";
    }
}

void sys_platform_facts(SysPlatformFacts *out)
{
    SysInfo info;
    sysinfo_get(&info);
    out->is_atmosphere = info.is_atmosphere;
    out->kaihen_marker = info.kaihen_marker;
    out->product_model = info.product_model;
}

SysPlatform sys_platform_get(void)
{
    SysPlatformFacts f;
    sys_platform_facts(&f);
    return sys_platform_classify(&f);
}

bool sys_platform_get_is_switch2(void)
{
    SysPlatformFacts f;
    sys_platform_facts(&f);
    return sys_platform_is_switch2(&f);
}
