// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/platform_report.hpp"

#include <string>

#include "core/capabilities.h"
#include "core/sysinfo.h"
#include "util/klog.hpp"
#include "util/session_log.hpp"

namespace platform_report
{

namespace
{
int session_level(char level)
{
    switch (level) {
        case 'E': return session_log::ERROR;
        case 'W': return session_log::WARN;
        case 'I': return session_log::INFO;
        case 'D': return session_log::DEBUG;
        default:  return session_log::VERBOSE;
    }
}

bool report_on(char level) { return klog::enabled(session_level(level)); }
void report_write(char level, const char* text) { klog::emit(level, "platform", std::string(text)); }
}   // namespace

void log_startup()
{
    SysInfo info;
    sysinfo_get(&info);
    sys_report_startup(&info, report_on, report_write);
}

}   // namespace platform_report
