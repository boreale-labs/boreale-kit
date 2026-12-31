// source/util/app_backup.cpp: what the backups' screen is given put in order,
// the step that comes before the first one, and when the next one is due.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"
#include "util/app_backup.hpp"

using namespace app_backup;

namespace
{
Entry entry(const char* id, const char* device, int64_t created, bool here = false)
{
    Entry e;
    e.id = id;
    e.device = e.device_id = device;
    e.created = created;
    e.here = here;
    return e;
}

void test_shown()
{
    CHECK(shown(Offer::OPEN) && shown(Offer::CLOSED) && shown(Offer::PAIR_AGAIN));
    CHECK(!shown(Offer::NONE) && !shown(Offer::OLD_ACCESS));   // never offered on a guess
}

void test_sanitize()
{
    State s;
    s.entries = { entry("a", "den", 100), entry("", "den", 900), entry("b", "attic", 300), entry("c", "den", 400),
                  entry("d", "here", 50, true), entry("e", "here", -5, true) };
    s.entries[2].device = "Attic\n\x1b[31m console";
    sanitize(&s);
    std::string order;
    for (const Entry& e : s.entries) order += e.id;
    CHECK(order == "decab");   // this console's first, then by each console's newest
    CHECK(s.entries[1].created == 0 && !s.more);
    CHECK(s.entries[4].device.find('\n') == std::string::npos && s.entries[4].device.find('\x1b') == std::string::npos);

    State many;
    for (size_t i = 0; i < MAX_ENTRIES + 5; i++) many.entries.push_back(entry(std::to_string(i).c_str(), "den", (int64_t)i));
    sanitize(&many);
    CHECK(many.entries.size() == MAX_ENTRIES && many.more && many.entries[0].created == (int64_t)MAX_ENTRIES + 4);
}

void test_first_step()
{
    State s;
    CHECK(first_step(s) == First::NEW_KEY);
    s.entries = { entry("a", "den", 1) };
    CHECK(first_step(s) == First::PHRASE);   // the phrase that opens it, before another key is made
    s.key = Key::UNREADABLE;
    CHECK(first_step(s) == First::PHRASE);
    s.key = Key::UNCHECKED;
    CHECK(first_step(s) == First::CHECK);
    s.key = Key::READY;
    CHECK(first_step(s) == First::NOTHING);
    s.key = Key::NEWER;
    CHECK(first_step(s) == First::STOP);
}

void test_end()
{
    State s;
    CHECK(end_of(s) == End::NOTHING);
    s.agreed = true;
    CHECK(end_of(s) == End::STOP);   // agreed to, none sent yet
    s.entries = { entry("a", "den", 1) };
    CHECK(end_of(s) == End::STOP);
    s.agreed = false;
    CHECK(end_of(s) == End::ERASE);   // stopped: only the server's are left to erase
}

void test_due()
{
    constexpr int64_t DAY = 24 * 3600, NOW = 1'800'000'000;
    CHECK(due(0, "", NOW, "x"));
    CHECK(!due(NOW - 2 * DAY, "x", NOW, "x"));   // nothing changed
    CHECK(due(NOW - DAY, "x", NOW, "y") && !due(NOW - DAY + 1, "x", NOW, "y"));   // once a day
    CHECK(due(NOW - DAY, "", NOW, ""));   // an app that cannot tell
    CHECK(due(NOW + 1, "x", NOW, "y"));   // a clock set back
}

// A backup is read once for its digest, then as it is sent.
void test_meter()
{
    Meter m;
    Progress p;
    m.read(&p, 0, 40, 1000);
    CHECK(p.step == Step::ENCRYPT && p.done == 0 && p.total == 1000);
    m.read(&p, 0, 600, 1000);
    m.read(&p, 600, 400, 1000);
    CHECK(p.step == Step::ENCRYPT);
    m.read(&p, 0, 600, 1000);
    CHECK(p.step == Step::SEND && p.done == 600);
    m.read(&p, 600, 400, 1000);
    CHECK(p.step == Step::CONFIRM && p.done == 1000);
    m.read(&p, 0, 600, 1000);   // sent again from the start
    CHECK(p.step == Step::SEND && p.done == 600);
}

void test_underway()
{
    CHECK(!underway("den"));
    {
        std::optional<Underway> one = Underway::begin("den");
        CHECK(one && underway("den") && underway("den")->step == Step::PREPARE);
        CHECK(!Underway::begin("den"));   // one at a time for a server
        CHECK(Underway::begin("attic").has_value());
        one->content({ { "Play history", 12 } });
        one->set({ Step::SEND, 5, 10, {} });
        CHECK(underway("den")->done == 5 && underway("den")->items.size() == 1);   // the content stays
        Underway moved = std::move(*one);
        one.reset();
        CHECK(underway("den").has_value());
    }
    CHECK(!underway("den"));
}
}   // namespace

void test_parts()
{
    using app_backup::Asks;
    using app_backup::Question;
    const std::vector<app_backup::Part> parts = { { "activity", "play history" }, { "settings", "settings" } };
    CHECK(app_backup::chosen(parts, {}) == (std::vector<std::string>{ "activity", "settings" }));
    CHECK(app_backup::chosen(parts, { "activity", "gone" }) == std::vector<std::string>{ "settings" });
    CHECK(app_backup::chosen(parts, { "activity", "settings" }).size() == 2);   // never none
    CHECK(app_backup::names_of(parts, app_backup::chosen(parts, {}), ", ") == "play history, settings");
    // On a line of its own, a part takes a capital, whatever its alphabet.
    CHECK(app_backup::label_of("play history") == "Play history");
    CHECK(app_backup::label_of("état") == "État");
    CHECK(app_backup::label_of("œuvres") == "Œuvres");
    CHECK(app_backup::label_of("история") == "История");
    CHECK(app_backup::label_of("профили") == "Профили");
    CHECK(app_backup::label_of("ёлка") == "Ёлка");
    CHECK(app_backup::label_of("PlayGuard") == "PlayGuard");
    CHECK(app_backup::label_of("プレイ履歴") == "プレイ履歴");
    CHECK(app_backup::label_of("").empty());
    for (const Asks a : { Asks::NONE, Asks::OPTIONAL, Asks::PROPOSED, Asks::REQUIRED }) CHECK(app_backup::asks_of(app_backup::name(a)) == a);
    CHECK(app_backup::asks_of("later") == Asks::NONE);

    const auto q = app_backup::question_of;
    CHECK(q(Asks::NONE, Asks::REQUIRED, false, true) == Question::NONE);
    CHECK(q(Asks::OPTIONAL, Asks::NONE, false, true) == Question::NONE);
    CHECK(q(Asks::REQUIRED, Asks::NONE, false, true) == Question::ASK);
    CHECK(q(Asks::PROPOSED, Asks::OPTIONAL, true, true) == Question::ASK);
    CHECK(q(Asks::OPTIONAL, Asks::REQUIRED, false, true) == Question::NONE);
    CHECK(q(Asks::REQUIRED, Asks::REQUIRED, false, true) == Question::REFUSED);
    CHECK(q(Asks::REQUIRED, Asks::REQUIRED, true, true) == Question::NONE);
    CHECK(q(Asks::REQUIRED, Asks::NONE, false, false) == Question::REFUSED);
    CHECK(q(Asks::PROPOSED, Asks::NONE, false, false) == Question::NONE);
}

// What a backup holds part by part, and the files a restore of some of them takes.
static void test_parts_of_a_backup()
{
    const std::vector<app_backup::Part> parts{ { "history", "history", "" }, { "covers", "pictures", "" }, { "owners", "owners", "" } };
    const std::vector<app_backup::File> files{ { "history.json", 10 }, { "covers/1.jpg", 100 }, { "covers/2.jpg", 50 }, { "accounts.json", 5 }, { "about.txt", 1 } };
    const app_backup::PartsOf of = [](const std::string& name) -> std::vector<std::string> {
        if (name == "history.json") return { "history" };
        if (name.starts_with("covers/")) return { "covers" };
        if (name == "accounts.json") return { "history", "owners" };
        return {};
    };
    const auto held = app_backup::held(parts, files, of);
    REQUIRE(held.size() == 3);
    CHECK(held[0].id == "history" && held[0].bytes == 15 && held[1].id == "covers" && held[1].bytes == 150 && held[2].bytes == 5);
    CHECK(app_backup::held(parts, files, {}).empty());
    CHECK((app_backup::wanted(files, of, { "covers" }) == std::set<std::string>{ "history.json", "accounts.json", "about.txt" }));
    // Shared by two parts: left only when both are.
    CHECK((app_backup::wanted(files, of, { "history", "covers" }) == std::set<std::string>{ "accounts.json", "about.txt" }));
}

int main()
{
    test_parts_of_a_backup();
    test_parts();
    test_shown();
    test_sanitize();
    test_first_step();
    test_end();
    test_due();
    test_meter();
    test_underway();
    return CHECK_DONE("app backup: what is shown, the list's order and bounds, the first step, what is left to end, when one is due passed");
}
