// The "Help and diagnostics" lines every app shows, in two blocks: Getting
// started (send a report online) and Diagnostics (export a report, the GitHub
// account it is sent with). The same words, order and ids in every app; an app
// puts its own lines (the first steps) between the two blocks.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>

namespace help_rows
{

inline constexpr const char* ID_UPLOAD    = "hp_upload";
inline constexpr const char* ID_EXPORT    = "hp_export";
inline constexpr const char* ID_GITHUB    = "hp_github";

struct Icon
{
    const char* id;
    const char* icon;
};
// For the app's cadran::List: the report to send as a tile (`tiles`), the
// others as lines (`apply`).
inline constexpr Icon ICONS[] = { { ID_EXPORT, "file" }, { ID_GITHUB, "user" } };

struct Rows
{
    aurore::DetailCell* upload = nullptr;
    aurore::DetailCell* export_report = nullptr;
    aurore::DetailCell* github = nullptr;
};

// The diagnostic report built, saved on the SD card, and where it is said.
void save_report();

// "Getting started": header, Send a report online, its note.
void add_start(aurore::Box* column, Rows& rows);
// "Diagnostics": header, Export a report, the GitHub account, the note saying
// where the export goes. `on_account_change` runs after signing in or out (the
// screen reads itself again).
void add_diagnostics(aurore::Box* column, Rows& rows, std::function<void()> on_account_change = nullptr);

// `github_always`: the account line is there signed out too (developer mode);
// otherwise only once signed in (Send a report online signs in).
void refresh(const Rows& rows, bool github_always);

}   // namespace help_rows
