// platform_report — the startup lines on the platform (system software, model,
// firmware) and what it lets the app do (installer, compression, forwarders,
// hbmenu lock), at the five levels of the journal. The rules are core/capabilities.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace platform_report
{

// Writes the lines once. An app calls it after the journal is open and
// before its first screen (PlayShelf and PlayGuard: right after klog setup).
void log_startup();

}   // namespace platform_report
