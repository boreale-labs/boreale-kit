// Host tests for source/util/changelog_digest.cpp: release-please's lists by
// part of the app, and that no line of them is ever lost.
#include "check.h"
#include <cstdio>
#include <string>

#include "util/changelog_digest.hpp"
#include "util/changelog_links.hpp"

using changelog::Digest;
using changelog::Line;
using changelog::List;

#define PR(n) "([#" #n "](https://github.com/x/y/issues/" #n ")) ([47fbc12](https://github.com/x/y/commit/47fbc12b7824))"

static const char* BODY =
    ":robot: I have created a release *beep* *boop*\n---\n\n\n"
    "## [1.5.0](https://github.com/x/y/compare/v1.4.0...v1.5.0) (2026-12-24)\n\n\n"
    "### \xE2\x9A\xA0 BREAKING CHANGES\n\n"
    "* **sync:** the old topics are gone\n\n"
    "### \xF0\x9F\x9A\x80 Features\n\n"
    "* **clock:** show both times " PR(848) "\n"
    "* **activity:** give a game your own name " PR(815) "\n"
    "* **activity:** keep the whole history " PR(814) "\n"
    "  * older days included\n"
    "* **site:** a new home page " PR(844) "\n"
    "* **telescope:** look at the stars " PR(9) "\n"
    "* no scope at all " PR(10) "\n\n"
    "### \xF0\x9F\x90\x9E Bug Fixes\n\n"
    "* **activity:** count the last minute " PR(816) "\n"
    "* **remote-link:** keep the limit " PR(860) "\n\n"
    "### \xE2\x9C\xA8 Polish\n\n"
    "* **home-assistant:** a shorter list " PR(861) "\n\n"
    "### \xF0\x9F\xA7\xAA Tests\n\n"
    "* **smoke:** wait for the screen " PR(850) "\n\n"
    "### \xF0\x9F\x93\x9A Documentation\n\n"
    "* say it better " PR(851) "\n\n"
    "### Known issues\n\n"
    "* the moon is late\n"
    "Written by hand.\n\n"
    "---\n"
    "This PR was generated with [Release Please](https://github.com/googleapis/release-please). See [documentation](u).\n";

static const changelog::Part* part(const std::vector<changelog::Part>& parts, const std::string& id, const std::string& name = "")
{
    for (const auto& p : parts)
        if (p.id == id && p.name == name) return &p;
    return nullptr;
}

int main()
{
    // A release pull request's description: the changelog, nothing around it.
    changelog::ReleaseText text;
    CHECK(changelog::split_release(BODY, &text));
    CHECK(text.before.empty() && text.after.empty());
    const auto all = changelog::digests(changelog::parse(text.changelog, 0));
    CHECK(all.size() == 1);
    const Digest& d = all[0];
    CHECK(d.version == "1.5.0" && d.date == "2026-12-24" && d.summary.empty());

    // What to know first, apart, with the scope it names.
    CHECK(d.notice.size() == 1 && d.notice[0].text == "Sync: the old topics are gone");

    // By part, the most new things first; what is new before what is fixed.
    CHECK(d.parts[0].id == "activity" && d.parts[0].changes.size() == 3);
    const auto& activity = d.parts[0].changes;
    CHECK(activity[0].text == "Give a game your own name" && activity[0].ref == "#815" && activity[0].list == List::New);
    CHECK(activity[1].more.size() == 1 && activity[1].more[0] == "older days included");
    CHECK(activity[2].list == List::Fixed && activity[2].ref == "#816");
    // Two scopes of one part, together.
    const auto* links = part(d.parts, "connections");
    CHECK(links && links->changes.size() == 2 && links->changes[0].list == List::Better);
    // A scope no part claims, a line with none, a section we do not know: all kept.
    CHECK(part(d.parts, "", "Telescope") && part(d.parts, "", "Telescope")->changes[0].text == "Look at the stars");
    CHECK(part(d.parts, "", "Known issues") && part(d.parts, "", "Known issues")->changes.size() == 2);
    CHECK(d.parts.back().id == "other" && d.parts.back().changes[0].text == "No scope at all");
    // Behind the scenes, wherever release-please listed them.
    CHECK(d.behind_count() == 3 && part(d.behind, "site")->changes.size() == 2 && part(d.behind, "workshop")->changes.size() == 1);
    CHECK(d.fresh == 5 && d.better == 1 && d.fixed == 2 && d.other == 2);
    CHECK(d.total() == 14);   // every top-level line of BODY

    // Words around the changelog stay, in their place; so does an older release.
    CHECK(changelog::split_release("Hello.\n\n## 1.1.0 (2026-02-01)\n\n### Features\n\n* a\n\n## 1.0.0 (2026-01-01)\n\n"
                                   "### Bug Fixes\n\n* b\n\n## Install\n\nCopy it.\n", &text));
    CHECK(text.before == "Hello." && text.after == "## Install\n\nCopy it.");
    const auto two = changelog::digests(changelog::parse(text.changelog, 0));
    CHECK(two.size() == 2 && two[0].fresh == 1 && two[1].version == "1.0.0" && two[1].fixed == 1);

    // Not a release's: read as any Markdown.
    text = { "kept", "", "" };
    CHECK(!changelog::split_release("## What this changes\n\n- a thing\n\n## Checklist\n\n- [x] done\n", &text));
    CHECK(!changelog::split_release("## 1.0.0 (2026-01-01)\n\nFirst release.\n", &text));
    CHECK(!changelog::split_release("## 1.0.0\n### Features\n* a\n---\n## 2.0.0\n### Features\n* b\n", &text));
    CHECK(!changelog::split_release("", &text) && text.before == "kept");

    // A summary written by hand comes before the lists.
    const auto page = changelog::digests(changelog::parse("### Highlights\n\n* **One**: thing\n\n### Added\n\n* a (#12)\n", 0));
    CHECK(page.size() == 1 && page[0].summary.size() == 2 && page[0].version.empty());
    CHECK(page[0].parts.size() == 1 && page[0].parts[0].changes[0].text == "A" && page[0].parts[0].changes[0].ref == "#12");
    CHECK(changelog::digests({}).empty());

    // An emoji a change opens on stays at its head.
    const auto fire = changelog::digests(changelog::parse("### Features\n\n* :fire: hot and \U0001F680\n", 0));
    CHECK(fire.size() == 1 && fire[0].parts[0].changes[0].text == "\U0001F525 Hot and \U0001F680");

    // Links shortened, and the same digest out of it.
    const std::string shorter = changelog::shorten(BODY);
    CHECK(shorter.size() < std::string(BODY).size() / 2);
    CHECK(shorter.contains("* **activity:** give a game your own name (#815)\n"));
    CHECK(shorter.contains("[1.5.0](https://github.com/x/y/compare/v1.4.0...v1.5.0)"));
    CHECK(changelog::split_release(shorter, &text));
    const auto same = changelog::digests(changelog::parse(text.changelog, 0));
    CHECK(same.size() == 1 && same[0].total() == d.total() && same[0].parts[0].changes[0].ref == "#815");
    for (const char* kept : { "", "\n", "a ([b](c)) ([", "([#1](https://example.org/1))", "([#12", "x\ny", "x\ny\n", "(([[]](())" })
        CHECK(changelog::shorten(kept) == kept);

    // Pulka's own scopes: each in a part with a name in every language, none under its scope.
    const Digest pulka = changelog::digests(changelog::parse(
        "## 1.0.0 (2026-12-24)\n\n### Features\n\n* **peers:** a\n* **compress:** b\n* **insights:** c\n* **place:** d\n"
        "* **security:** e\n* **branding:** f\n* **source:** g\n", 0))[0];
    CHECK(pulka.parts.size() == 5 && pulka.behind_count() == 1 && part(pulka.parts, "library")->changes.size() == 2);
    for (const auto& p : pulka.parts) CHECK(!p.id.empty() && p.name.empty());

    return CHECK_DONE("changelog digest assertions passed");
}
