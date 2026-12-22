// updates_for_all: the update check made for all the Boréale homebrews, over a
// fake SD card, with update::latest_of (the network) answered below: when it is
// due, who is asked, what is kept, and what is never written over.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <unistd.h>

#include "action/updates_for_all.hpp"
#include "check.h"
#include "temp_dir.hpp"
#include "util/paths.hpp"

static std::map<std::string, std::string> s_latest;   // what each repository answers
static std::vector<std::string>           s_asked;
static void (*s_during)() = nullptr;                   // run while a repository is asked

namespace update
{
std::string latest_of(const std::string& repo)
{
    s_asked.push_back(repo);
    if (s_during) s_during();
    const auto it = s_latest.find(repo);
    return it == s_latest.end() ? "" : it->second;
}
}   // namespace update

static update::Result own(update::Verdict verdict, const std::string& version = "")
{
    update::Result r;
    r.verdict = verdict;
    r.latest.version = version;
    return r;
}

static std::string sd(const std::string& path) { return paths::sd_root() + "/" + path; }

static void put(const std::string& path, const std::string& text)
{
    std::filesystem::create_directories(std::filesystem::path(sd(path)).parent_path());
    CHECK(paths::atomic_write(sd(path), text));
}

static const char* const FILE_NAME = "config/boreale/updates.conf";

static std::string kept()
{
    std::string text;
    paths::read_file(sd(FILE_NAME), text);
    return text;
}

static bool has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

int main()
{
    TempDir dir("updates_for_all");
    if (!CHECK(::chdir(dir.path().c_str()) == 0)) return CHECK_DONE("updates_for_all");
    using update::Verdict;

    // Nothing answers, on a card with nothing yet: nothing kept, so that the
    // next start asks again.
    updates_for_all::check(own(Verdict::Unknown));
    CHECK(s_asked.empty() && !std::filesystem::exists(sd(FILE_NAME)));

    // The app itself is never asked again, nor one with no repository.
    put("config/boreale/apps/kittest.conf", "schema=1\nname=KitTest\nversion=1.9.0\nrepo=example/kittest\n");
    put("config/boreale/apps/lantern.conf", "schema=1\nname=Lantern\nversion=0.3.0\nrepo=example/lantern\n");
    put("config/boreale/apps/kite.conf", "schema=1\nname=Kite\nversion=2.0.0\nrepo=example/kite\n");
    put("config/boreale/apps/hawk.conf", "schema=1\nname=Hawk\nversion=1.0.0\n");
    s_latest = { { "example/lantern", "0.4.0" } };
    updates_for_all::check(own(Verdict::UpToDate, "1.9.0"));
    CHECK(s_asked == std::vector<std::string>({ "example/kite", "example/lantern" }));
    CHECK(has(kept(), "latest.kittest=1.9.0\n") && has(kept(), "latest.lantern=0.4.0\n"));
    CHECK(!has(kept(), "latest.kite") && !has(kept(), "latest.hawk"));

    // Checked today, by whichever homebrew: nobody asked, nothing written.
    const std::string today = kept();
    s_asked.clear();
    updates_for_all::check(own(Verdict::UpdateSupports, "2.0.0"));
    CHECK(s_asked.empty() && kept() == today);

    // A day later, offline: left as it was, still due.
    const std::string old = "schema=1\nchecked=1000\nlatest.kite=2.1.0\nlatest.lantern=0.4.0\nfuture=1\n";
    put(FILE_NAME, old);
    s_latest.clear();
    updates_for_all::check(own(Verdict::Unknown));
    CHECK(s_asked.size() == 2 && kept() == old);

    // The app's own release not known, another's found: kept, with what was
    // known of those that did not answer, and the keys not known here.
    s_latest = { { "example/lantern", "0.5.0" } };
    updates_for_all::check(own(Verdict::Unknown));
    CHECK(has(kept(), "latest.lantern=0.5.0\n") && has(kept(), "latest.kite=2.1.0\n") && has(kept(), "future=1\n"));
    CHECK(!has(kept(), "checked=1000\n") && !has(kept(), "latest.kittest"));

    // No release of the app yet is an answer: the day is kept.
    put(FILE_NAME, old);
    s_latest.clear();
    updates_for_all::check(own(Verdict::NoRelease));
    CHECK(!has(kept(), "checked=1000\n") && !has(kept(), "latest.kittest"));

    // A newer version's file is never written over.
    put(FILE_NAME, "schema=2\nchecked=1000\n");
    updates_for_all::check(own(Verdict::UpToDate, "1.9.0"));
    CHECK(kept() == "schema=2\nchecked=1000\n");

    // A second check during one does nothing; the one after runs.
    put(FILE_NAME, old);
    s_asked.clear();
    s_during = []() { updates_for_all::check(own(Verdict::UpToDate, "9.9.9")); };
    updates_for_all::check(own(Verdict::UpToDate, "1.9.0"));
    s_during = nullptr;
    CHECK(s_asked.size() == 2 && has(kept(), "latest.kittest=1.9.0\n"));
    put(FILE_NAME, old);
    updates_for_all::check(own(Verdict::UpToDate, "1.9.1"));
    CHECK(s_asked.size() == 4 && has(kept(), "latest.kittest=1.9.1\n"));

    return CHECK_DONE("updates_for_all: due once a day, each app asked, offline not kept, newer file kept assertions passed");
}
