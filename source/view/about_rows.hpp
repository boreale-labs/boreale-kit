// The top of the About screen, the same in every app: the hero (mark, name,
// version, tagline; Ⓐ opens the release notes, seven presses of Ⓨ turn
// developer mode on), and the credits, one dialog. The lines under the hero are
// activity/about_screens'.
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

// The Developer line, which each app has its own.
inline constexpr const char* ID_DEV = "ab_dev";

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
};

// The hero, kept by the app between add_hero and refresh.
class Rows
{
  public:
    explicit Rows(Hooks hooks);

    // The hero, as the first view of `column`.
    void add_hero(aurore::Box* column);

    void refresh();

  private:
    void press();

    Hooks                hooks;
    dev_presses::Counter presses;
    aurore::Label*       version_line = nullptr;
};

// "Version 1.2.3 · RC #7 · read-only · developer", the line under the name
// ("RC #n" only for a build of release pull request `release_pr`, > 0);
// `version` is the one shown, app::version() when empty.
std::string version_text(int release_pr = 0, const std::string& version = "");

// Who made the app, what it builds on, its licence, and its source as a QR
// code with the address under it: one dialog. `more` goes after the author's line.
void open_credits(const Credits& more);

}   // namespace about_rows
