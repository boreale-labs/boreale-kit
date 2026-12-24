// The About screen's common parts, in blocks the app strings together with
// its own: the hero (mark, name, version, tagline; Ⓐ opens the release notes,
// seven presses of Ⓨ turn developer mode on), Help (Help and diagnostics, the
// Developer screen), the credits (one dialog), and Support (the note and the
// funding codes). The updates are view/updates_rows. The same words, order
// and ids in every app. An app whose About is a menu of short screens keeps the
// hero and takes the rest from activity/about_screens.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "util/dev_presses.hpp"

namespace about_rows
{

inline constexpr const char* ID_HELP    = "ab_help";
inline constexpr const char* ID_DEV     = "ab_dev";
inline constexpr const char* ID_CREDITS = "ab_credits";

struct Icon
{
    const char* id;
    const char* icon;
};
inline constexpr Icon ICONS[] = { { ID_HELP, "tools" }, { ID_DEV, "code" }, { ID_CREDITS, "user" } };

// (title, value) of what an app credits besides the kit's lines.
using Credits = std::vector<std::pair<std::string, std::string>>;

struct Hooks
{
    // The line under the name: what the app is, in its words.
    std::string tagline;
    // Ⓐ on the hero: every version's notes. Unset: the hint is not shown.
    std::function<void()> open_notes;
    // The version line when a newer release is known, with `newer` set; the
    // plain "Version x.y.z" otherwise (set `newer` false and leave it empty).
    std::function<std::string(bool* newer)> newer_status;
    // The number of the release pull request this build comes from, 0 (or
    // unset) for any other build: the version line says "RC #n" after it.
    std::function<int()> release_pr;
    // The version the line shows: the release a development build leads to
    // (the open release pull request's, else the next patch), as the Developer
    // section shows it. Unset: app::version(), the last release.
    std::function<std::string()> display_version;
    // Developer mode saved on (the app's settings, a toast if it fails).
    std::function<void()> turn_dev_mode_on;
    // Help and diagnostics, and Developer: each a screen of its own, opened
    // by the app (its tab shell). Unset: the line is left out.
    std::function<void()> open_help;
    std::function<void()> open_dev;
    // What the app credits besides the kit's lines: (title, value), after the
    // author line. The kit adds the interface (Aurore), the Boréale family,
    // the licence and the source.
    Credits credits;
};

// The About screen's common parts, kept by the app between `add_*` and refresh.
class Rows
{
  public:
    explicit Rows(Hooks hooks);

    // The hero, as the first view of `column`.
    void add_hero(aurore::Box* column);
    // Header "Help", Help and diagnostics, Developer (in developer mode only).
    // The app's own help lines (the first steps) go after, in the same card.
    void add_help(aurore::Box* column);
    // Credits and licence.
    void add_credits(aurore::Box* column);
    // "Support": its note and both codes.
    void add_support(aurore::Box* column);

    void refresh();

  private:
    void press();

    Hooks                hooks;
    dev_presses::Counter presses;
    aurore::Label*       version_line = nullptr;
    aurore::DetailCell*  dev = nullptr;
};

// "Version 1.2.3 · RC #7 · read-only · developer", the line under the name
// ("RC #n" only for a build of release pull request `release_pr`, > 0);
// `version` is the one shown, app::version() when empty.
std::string version_text(int release_pr = 0, const std::string& version = "");

// Who made the app, what it builds on, its licence and its source as a QR
// code: one dialog. `more` goes after the author's line.
void open_credits(const Credits& more);

}   // namespace about_rows
