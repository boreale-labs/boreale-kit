// diagnostics — build and save the report users attach to bug reports.
// Copyright (C) 2026 JigSawFr, (C) 2026 Taylor.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "util/diagnostics_logic.hpp"

namespace diagnostic
{

// Header (app version, read-only / developer modes, firmware, Atmosphère,
// launch mode, storage, game patches, the app's own lines: add_header_line)
// + this run's start-up times + the
// app's own sections (add_section) + the logs (this run's session file, how
// the last one ended, memory, SD card, the newest crash files, then the newest one whole) + the last
// lines logged. Read-only; nothing that names the console's owner or network
// (outgoing::clean() on the whole text, the app's sections included).
// Built on the calling thread: the UI's. The slow part of it is timed, step
// by step, in the report's own timings (util/perf.hpp).
std::string current_report();

// What the report takes from the app: its header lines and sections, read on
// the UI thread (they may touch what only that thread may: the renderer's
// caches, the screens). Taken by snapshot(), kept as the text they gave.
struct Snapshot
{
    std::vector<std::string> header_lines;
    std::vector<std::string> sections;
};
Snapshot snapshot();

// The same report from a snapshot: the console's queries, the SD card's files
// and the logs, with no call into the UI, so any thread may build it (the
// action/diagnostic_flow does, off the UI thread, behind a waiting toast).
std::string build_report(const Snapshot& snap);

// A section of the app's (its own state, what it found on the console),
// given at start-up so the kit does not reach up to it: called for each
// report, in the order added, its text ending with a blank line.
void add_section(std::function<std::string()> section);

// A line of the app's at the end of the header ("compat      : 1"), given
// the same way: called for each report, in the order added, its text
// ending with a newline.
void add_header_line(std::function<std::string()> line);

// Saves as logs/reports/report_<timestamp>.txt (util/log_files.hpp). Returns the
// saved path, or an empty string (and *error set) on failure.
[[nodiscard]] std::string save(const std::string& report, std::string* error = nullptr);

}   // namespace diagnostic
