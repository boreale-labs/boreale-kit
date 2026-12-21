// capabilities — what each platform lets an app do, in one table the screens
// read to grey out or hide a function (an installer on a Switch 2 has no
// service to run on). Pure: the platform comes from sys_platform's facts, so
// the rules are tested on the host. Also writes the startup lines (platform,
// model, firmware, then each capability) at the five log levels.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once
#include "sys_platform.h"
#include "sysinfo.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SysCap_Installer    = 1u << 0,  // installs titles (NSP, XCI, NUP): needs Atmosphère's es and ncm
    SysCap_Compression  = 1u << 1,  // compresses a title (NSZ, XCZ): the installer's counterpart
    SysCap_Forwarders   = 1u << 2,  // makes a forwarder's HOME menu icon (a Switch 1 mechanism)
    SysCap_HbmenuLock   = 1u << 3,  // locks hbmenu behind the app's own PIN (replaces its NRO)
} SysCap;

#define SYS_CAP_COUNT 4
#define SYS_CAP_ALL ((1u << SYS_CAP_COUNT) - 1u)

// The capabilities of a platform: all of them under Atmosphère; none under
// kaiHEN (Switch 2); on stock firmware or an unknown system only compression,
// which needs no service; none while nothing was read. Switch 2 hardware
// without kaiHEN (a model no Switch 1 has) reads as a Switch 2.
unsigned sys_capabilities_of(const SysPlatformFacts *facts);

bool        sys_cap_has(unsigned caps, SysCap cap);
const char *sys_cap_name(SysCap cap);                       // "installer", "compression", …
// Why a platform lacks a capability: a short stable phrase for logs, "" if it has it.
const char *sys_cap_missing_reason(const SysPlatformFacts *facts, SysCap cap);

// This console's (sys_platform_facts, cached) and the question an app asks.
unsigned    sys_capabilities(void);
bool        sys_capable(SysCap cap);

// Startup report. `write` gets one line at a time with its level ('E', 'W',
// 'I', 'D', 'V'); `on` (may be NULL) says whether a level is wanted, so a line
// nobody reads is not built. Error: the facts were not read at all. Warning:
// a system the app does not know, or facts that contradict each other. Info:
// one line, platform, model and firmware. Debug: the raw facts. Verbose: each
// capability with its reason.
typedef bool (*SysReportOn)(char level);
typedef void (*SysReportWrite)(char level, const char *line);
void sys_report_startup(const SysInfo *info, SysReportOn on, SysReportWrite write);

#ifdef __cplusplus
}
#endif
