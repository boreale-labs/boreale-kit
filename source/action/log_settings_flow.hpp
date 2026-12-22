// log_settings_flow — puts Preferences › Logs into effect: the journal's
// level and rotation (util/session_log) and the level of Aurore's Logger,
// from the settings (kit_settings: log_level, log_max_kb, log_keep_files)
// and developer mode. Called at start-up, when a setting changes and when
// developer mode goes on or off. Aurore's lines reach the journal through its
// own sink (Logger::addSink "journal", at the journal's level): an app no
// longer subscribes to Logger::getLogEvent for that, or each line is written
// twice. So do the words of every toast, at Debug (Aurore's notice_sink). A saved "debug" or "verbose" falls back to "info" with
// developer mode off (the setting is corrected in memory: save it with the
// others). Cheap: a few atomics.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace log_settings_flow
{

void apply();

// The levels the picker offers now (error, warn, info, and debug and
// verbose with developer mode), and the one in effect.
std::vector<std::string> levels();
std::string              level();

}   // namespace log_settings_flow
