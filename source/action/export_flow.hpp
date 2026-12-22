// export_flow — "Export" of any screen that shows a list: the format asked
// (the one chosen last selected, and remembered: Settings::export_format),
// then the list saved to exports/ (util/table_export), encoded and written off
// the UI thread; a toast says where, a dialog why not.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "util/table_export.hpp"

namespace export_flow
{

// `make` builds the table once a format is picked (UI thread); it is saved
// as exports/<stem>_<date and time>.<ext>. `what` (a string literal) names
// the write in the log.
void choose(const char* what, const std::string& stem, std::function<table_export::Table()> make);

// What a list read from the SD card gives: the file's content, else why there
// is none: `nothing` (a toast: there is nothing to export, not a failure) or
// `error` (a dialog).
struct Made
{
    std::string content;
    std::string nothing;
    std::string error;
};

// The same for a list that takes time to read, or that has its own encoding in
// some formats: `make` gives the file's content in the format picked, off the
// UI thread (table_export::render for a table). It holds what it needs: no
// view, and texts already translated.
void choose_made(const char* what, const std::string& stem, std::function<Made(table_export::Format)> make);

}   // namespace export_flow
