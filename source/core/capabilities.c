// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "capabilities.h"

#include <stdarg.h>
#include <stdio.h>

static const SysCap k_caps[SYS_CAP_COUNT] = { SysCap_Installer, SysCap_Compression, SysCap_Forwarders, SysCap_HbmenuLock };

static bool has_unread_facts(const SysPlatformFacts *facts)
{
    return !facts || sys_platform_classify(facts) == SysPlatform_Unknown;
}

unsigned sys_capabilities_of(const SysPlatformFacts *facts)
{
    if (!facts) return 0;
    if (sys_platform_is_switch2(facts)) return 0;
    switch (sys_platform_classify(facts)) {
        case SysPlatform_Atmosphere: return SYS_CAP_ALL;
        case SysPlatform_Other:      return SysCap_Compression;
        default:                     return 0;
    }
}

bool sys_cap_has(unsigned caps, SysCap cap) { return (caps & (unsigned)cap) != 0; }

const char *sys_cap_name(SysCap cap)
{
    switch (cap) {
        case SysCap_Installer:   return "installer";
        case SysCap_Compression: return "compression";
        case SysCap_Forwarders:  return "forwarders";
        case SysCap_HbmenuLock:  return "hbmenu-lock";
        default:                 return "unknown";
    }
}

const char *sys_cap_missing_reason(const SysPlatformFacts *facts, SysCap cap)
{
    if (sys_cap_has(sys_capabilities_of(facts), cap)) return "";
    if (has_unread_facts(facts)) return "platform not read";
    if (sys_platform_is_switch2(facts)) return "not available on a Switch 2";
    return "needs Atmosphère";
}

unsigned sys_capabilities(void)
{
    SysPlatformFacts facts;
    sys_platform_facts(&facts);
    return sys_capabilities_of(&facts);
}

bool sys_capable(SysCap cap) { return sys_cap_has(sys_capabilities(), cap); }

static void emit(SysReportOn on, SysReportWrite write, char level, const char *fmt, ...)
{
    if (!write || (on && !on(level))) return;
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    write(level, line);
}

#define HOS_MAJOR(v) (((v) >> 16) & 0xFFu)
#define HOS_MINOR(v) (((v) >> 8) & 0xFFu)
#define HOS_MICRO(v) ((v) & 0xFFu)

void sys_report_startup(const SysInfo *info, SysReportOn on, SysReportWrite write)
{
    if (!info) {
        emit(on, write, 'E', "startup: no system facts to report");
        return;
    }
    SysPlatformFacts facts = { info->is_atmosphere, info->kaihen_marker, info->product_model };
    SysPlatform platform = sys_platform_classify(&facts);
    SysModel model = sys_model_classify(info->product_model);
    bool switch2 = sys_platform_is_switch2(&facts);

    if (info->hos_version == 0)
        emit(on, write, 'E', "startup: the firmware version could not be read");
    if (platform == SysPlatform_Other)
        emit(on, write, 'W', "startup: system software the app does not know (not Atmosphère, not kaiHEN)");
    if (info->is_atmosphere && info->kaihen_marker)
        emit(on, write, 'W', "startup: a kaiHEN folder next to Atmosphère; Atmosphère wins");
    if (info->is_atmosphere && model == SysModel_Unknown)
        emit(on, write, 'W', "startup: Atmosphère reports a console model libnx does not list (%u)", (unsigned)info->product_model);

    emit(on, write, 'I', "startup: %s, platform %s, firmware %u.%u.%u",
         switch2 ? "Switch 2" : "Switch 1", sys_platform_name(platform),
         (unsigned)HOS_MAJOR(info->hos_version), (unsigned)HOS_MINOR(info->hos_version),
         (unsigned)HOS_MICRO(info->hos_version));
    emit(on, write, 'D', "startup facts: atmosphere %d, kaihen marker %d, model %u (%s), applet %d, forwarder %d",
         info->is_atmosphere, info->kaihen_marker, (unsigned)info->product_model, sys_model_name(model),
         info->applet_mode, info->forwarder);

    unsigned caps = sys_capabilities_of(&facts);
    for (int i = 0; i < SYS_CAP_COUNT; i++) {
        bool yes = sys_cap_has(caps, k_caps[i]);
        const char *why = sys_cap_missing_reason(&facts, k_caps[i]);
        if (yes) emit(on, write, 'V', "capability %s: yes", sys_cap_name(k_caps[i]));
        else     emit(on, write, 'V', "capability %s: no (%s)", sys_cap_name(k_caps[i]), why);
    }
}
