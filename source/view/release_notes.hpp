// release_notes — the app's release notes, as views: on the "What's new"
// screen shown once after an update, the hand-written highlights when there
// are some, the full list (the bundled CHANGELOG.md) a press away; on the
// release notes screen (About › Release notes), a release's both together.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>
#include <vector>

#include "util/changelog.hpp"
#include "util/dev_builds.hpp"

namespace release_notes
{

// This version's lines (empty: none, e.g. a development build); `date`
// receives the release date when there is one.
std::vector<changelog::Line> current(std::string* date = nullptr);

// This version's highlights: the summary written by hand for its release
// (.github/release-notes/<version>.md, bundled as release-notes/<version>.md).
// Empty when there is none.
std::vector<changelog::Line> highlights();

// Both, as a release's notes read: the highlights, then this version's lines
// (fill_release() tells them apart).
std::vector<changelog::Line> bundled();

// Adds `lines` to `box`. A release's lists (release-please's, Keep a
// Changelog's) by part of the app (view/changelog_view.hpp), its summary
// before them; any other text as it is written: section titles (their emoji as
// an icon), then their items with the bullet (or their emoji) in its own
// column, wrapped lines staying under the text, and their lead-in as a tag.
void fill(aurore::Box* box, const std::vector<changelog::Line>& lines);
// Under them, that the entries are in English, when the app is not.
void say_english(aurore::Box* box);
// The box takes the focus itself (with no highlight), for the stick and the
// D-pad to scroll it, when nothing in it does.
void take_focus(aurore::Box* box);

// Adds the highlights to `box`: their opening line, the items as cards two
// by two (its emoji as an icon, its "**Title**:" in the accent colour over
// its text; with no title, the item itself in the accent colour), the lines
// nested under it as a list on its card, then the closing lines as a note.
void fill_highlights(aurore::Box* box, const std::vector<changelog::Line>& lines);

// Adds a release's notes to `box`, as fill(); a text without lists is all
// highlights.
void fill_release(aurore::Box* box, const std::vector<changelog::Line>& lines);

// What a build says of itself, in `box` (emptied first), under `header`: a
// release's changelog, or that of the pull request that prepares one, by part
// of the app; else any notes and a pull request's description as GitHub's
// Markdown. Both hidden when it says nothing.
void fill_build(aurore::Header* header, aurore::Box* box, const dev_builds::Build& build);

}   // namespace release_notes
