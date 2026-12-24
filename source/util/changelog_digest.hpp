// changelog_digest — a release's lists of changes, sorted for a reader:
// release-please writes one line a commit, by kind ("Features", "Bug Fixes"),
// each opening on its scope ("activity"). Here they come by part of the app
// (its activity, its forwarders…), what is new first; what must be known
// before updating stands apart, and so does the work no one sees in the app
// (tests, site, build). Nothing is left out: a scope no part claims is a part
// of its own, under its own name, and what is no list of changes is kept as it
// is. The words of a change are never touched. Plain C++ for the host tests.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

#include "util/changelog.hpp"

namespace changelog
{

struct Change
{
    List                     list = List::New;
    std::string              text;
    std::string              ref;    // "#815"; empty: none
    std::vector<std::string> more;   // the lines nested under it
};

// One part of the app, or of the work behind it.
struct Part
{
    std::string         id;     // "activity" (its name: kit/changes/part/<id>); empty: a scope no part claims
    std::string         name;   // without an id: the scope or the section, as written
    std::string         icon;   // a CadranIcon
    std::vector<Change> changes;
};

struct Digest
{
    std::string       version, date;   // from its heading; empty: none given
    std::vector<Line> summary;         // what comes before the lists (changelog::summary_end)
    std::vector<Change> notice;        // List::Notice
    std::vector<Part> parts;           // the most new things first
    std::vector<Part> behind;
    int fresh = 0, better = 0, fixed = 0, other = 0;   // the changes of `parts`, by kind

    bool any() const { return !notice.empty() || !parts.empty() || !behind.empty(); }
    int  behind_count() const;
    int  total() const;
};

// One digest a release: `lines` may hold several "Release" headings (what
// changed since an older version), or none.
std::vector<Digest> digests(const std::vector<Line>& lines);

// A pull request's description that is a release's own (release-please's): the
// changelog in it, and the Markdown around it. False for any other text.
struct ReleaseText
{
    std::string before, changelog, after;
};
bool split_release(const std::string& md, ReleaseText* out);

}   // namespace changelog
