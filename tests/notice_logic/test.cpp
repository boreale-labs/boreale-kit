// Host tests for source/action/notice_logic.cpp: what the notification bell
// lists, in which order, what it counts, what reading an entry or ignoring
// one does, and what is remembered of it between two starts. The keys an app
// already published are pinned here: one that changes brings back every
// entry its user has read.
#include "check.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "action/notice_logic.hpp"

using namespace notice_logic;

// An app's table, with one of each case: a prefix after the id it would hide,
// entries of the console, kinds that can be hidden, some to ignore.
static Rules table()
{
    return Rules({
        { .id = "pin_missing", .tab = "security" },
        { .id = "alarm_off", .tab = "play_timer", .ignorable = true },
        { .id = "clock", .tab = "play_timer" },
        { .id = "pin_weak", .tab = "security", .ignorable = true },
        { .id = "week", .tab = "activity", .kind = "summary" },
        { .id = "update", .tab = "about" },
        { .id = "wish.", .tab = "catalogue" },
        { .id = "games", .tab = "console", .group = Group::Console },
        { .id = "sd_space", .tab = "console", .group = Group::Console, .ignorable = true },
        { .id = "sd_", .tab = "console", .group = Group::Console },
        { .id = "sys_firmware", .tab = "", .kind = "system", .group = Group::Console },
        { .id = "sys_", .tab = "console", .kind = "system", .group = Group::Console },
    }, "home");
}

// One run of an app: what is saved outlives it, the entries do not.
struct Run
{
    std::vector<std::string>& read;
    std::vector<std::string>& acked;
    std::string               day    = "2026-12-22";
    bool                      remind = true;
    Store                     s{ table() };

    Saved  saved() { return Saved{ read, acked, remind, [this] { return day; } }; }
    Change todo(const std::string& id, const std::string& title = "T", const std::string& detail = "", const std::string& print = "")
    {
        Saved v = saved();
        return s.set(v, id, Level::Action, title, detail, print);
    }
    Change info(const std::string& id, const std::string& title = "T", const std::string& detail = "", const std::string& print = "")
    {
        Saved v = saved();
        return s.set(v, id, Level::Info, title, detail, print);
    }
    Change resolved(const std::string& id) { Saved v = saved(); return s.resolved(v, id); }
    Change dismiss(const std::string& id) { Saved v = saved(); return s.dismiss(v, id); }
    Change ack(const std::string& id) { Saved v = saved(); return s.ack(v, id); }
    Change unack(const std::string& id) { Saved v = saved(); return s.unack(v, id); }
    Change recheck() { Saved v = saved(); return s.recheck(v); }
    std::string order() const
    {
        std::string out;
        for (const Item& i : s.visible()) out += (out.empty() ? "" : " ") + i.id;
        return out;
    }
};

struct Settings
{
    std::vector<std::string> read, acked;
    Run run() { return Run{ read, acked }; }
};

static bool is(const Change& c, bool shown, bool saved) { return c.shown == shown && c.saved == saved; }

static void test_rules()
{
    const Rules r = table();
    CHECK(r.rank_of("pin_missing") == 0 && r.rank_of("clock") == 2);
    CHECK(r.rank_of("unknown") == 12);
    // A prefix is every id it begins; the id before it in the table has its own row.
    CHECK(r.rank_of("sd_space") == 8 && r.rank_of("sd_config") == 9 && r.rank_of("wish.12") == 6);
    CHECK(r.tab_of("sys_firmware") == "" && r.tab_of("sys_hekate") == "console");
    // One that is no prefix is that id only.
    CHECK(r.rank_of("clock_off") == 12 && r.rank_of("pin") == 12 && r.rank_of("games2") == 12);
    CHECK(r.group_of("sd_config") == Group::Console && r.group_of("week") == Group::Main && r.group_of("unknown") == Group::Main);
    CHECK(r.tab_of("unknown") == "home" && Rules().tab_of("unknown") == "");
    CHECK(r.kind_of("week") == "summary" && r.kind_of("sys_hekate") == "system" && r.kind_of("clock") == "" && r.kind_of("x") == "");
    CHECK(r.ignorable("pin_weak") && r.ignorable("sd_space"));
    CHECK(!r.ignorable("sd_config") && !r.ignorable("pin_missing") && !r.ignorable("unknown"));
}

static void test_order()
{
    // The order the sources set them in does not matter: to do, then for
    // information, then the console's in the same way, each in the table's
    // order, the ids it does not know last, as they came.
    Settings a, b;
    Run      ra = a.run(), rb = b.run();
    CHECK(ra.s.visible().empty());
    for (const char* id : { "zebra", "ant", "pin_weak", "games", "pin_missing" }) CHECK(is(ra.todo(id), true, false));
    for (const char* id : { "sys_hekate", "update", "week" }) CHECK(is(ra.info(id), true, false));
    for (const char* id : { "week", "sys_hekate", "update" }) rb.info(id);
    for (const char* id : { "pin_missing", "zebra", "games", "ant", "pin_weak" }) rb.todo(id);
    const char* want = "pin_missing pin_weak zebra ant week update games sys_hekate";
    CHECK(ra.order() == want && rb.order() == want);
}

static void test_replace_keeps_place()
{
    Settings k;
    Run      r = k.run();
    r.todo("a", "A");
    r.todo("b", "B");
    CHECK(is(r.todo("a", "A"), false, false));   // the same text again, as every refresh does
    CHECK(is(r.todo("a", "A", "more"), true, false));
    CHECK(r.order() == "a b" && r.s.visible()[0].detail == "more");
    CHECK(is(r.info("a", "A", "more"), true, false));   // now for information only
    CHECK(r.order() == "b a" && r.s.action_count() == 1 && r.s.info_count() == 1);
    // Gone and back: last, as a new one.
    r.todo("a", "A");
    CHECK(is(r.s.clear("a"), true, false) && !r.s.has("a"));
    CHECK(is(r.s.clear("a"), false, false));
    r.todo("a", "A");
    CHECK(r.order() == "b a");
}

static void test_counts()
{
    Settings k;
    Run      r = k.run();
    for (const char* id : { "pin_missing", "pin_weak", "clock", "games", "zebra" }) r.todo(id);
    for (const char* id : { "week", "sys_hekate" }) r.info(id);
    // The number is everything listed; amber as soon as something is to do.
    CHECK(r.s.unread_count() == 7 && r.s.todo_count() == 5);
    CHECK(r.s.action_count() == 4 && r.s.info_count() == 1 && r.s.console_count() == 1);
    // A tab's badge: to do only, neither for information nor ignored.
    CHECK(r.s.tab_count("security") == 2 && r.s.tab_count("console") == 1 && r.s.tab_count("activity") == 0);
    CHECK(r.s.tab_count("home") == 1);
    r.ack("pin_weak");
    CHECK(r.s.tab_count("security") == 1 && r.s.todo_count() == 4 && r.s.unread_count() == 6);
    // A row's badge, and what it says: the first in the bell's order.
    CHECK(r.s.count_of({ "games", "clock", "week", "pin_weak" }) == 2 && r.s.count_of({}) == 0);
    CHECK(r.s.first_of({ "games", "clock" }) == "clock" && r.s.first_of({ "clock", "games" }) == "clock");
    CHECK(r.s.first_of({ "week", "pin_weak" }) == "" && r.s.first_of({}) == "");
    // With only the console's left, still amber.
    for (const char* id : { "pin_missing", "clock", "zebra" }) r.s.clear(id);
    CHECK(r.s.action_count() == 0 && r.s.todo_count() == 1);
}

static void test_dismiss()
{
    Settings k;
    Run      r = k.run();
    r.todo("clock");
    r.info("week", "8 h", "x");
    CHECK(is(r.dismiss("clock"), false, false) && r.s.has("clock"));   // to do: only its source clears it
    CHECK(is(r.dismiss("unknown"), false, false));
    CHECK(is(r.dismiss("week"), true, true) && !r.s.has("week") && r.s.info_count() == 0);
    CHECK(is(r.dismiss("week"), false, false));
    CHECK(k.read == std::vector<std::string>{ read_key("week", "8 h", "x") });
    CHECK(is(r.info("week", "8 h", "x"), false, false) && !r.s.has("week"));
    // Its source had nothing to say for a while (a check running again), or
    // the app was started again: still read.
    CHECK(is(r.s.clear("week"), false, false));
    CHECK(is(r.info("week", "8 h", "x"), false, false) && !r.s.has("week"));
    Run next = k.run();
    CHECK(is(next.info("week", "8 h", "x"), false, false) && !next.s.has("week"));
    // Something new to say: back, and reading it leaves one key for it.
    CHECK(is(next.info("week", "9 h", "x"), true, false) && next.s.has("week"));
    next.dismiss("week");
    CHECK(k.read == std::vector<std::string>{ read_key("week", "9 h", "x") });
    // Read as information, then it needs doing: shown.
    CHECK(is(next.todo("week", "9 h", "x"), true, false) && next.s.has("week"));
}

static void test_resolved()
{
    Settings k;
    Run      r = k.run();
    r.info("week", "Done", "");
    r.dismiss("week");
    // Over, then again in the same words: told again.
    CHECK(is(r.resolved("week"), false, true) && k.read.empty());
    CHECK(is(r.info("week", "Done", ""), true, false) && r.s.has("week"));
    r.dismiss("week");
    // A source that has read nothing yet since the app started ends nothing.
    Run next = k.run();
    CHECK(is(next.resolved("week"), false, false) && k.read.size() == 1);
    CHECK(!next.info("week", "Done", "").shown);
    // An ignored entry fixed while the app was closed is forgotten all the same.
    next.todo("alarm_off");
    next.ack("alarm_off");
    Run third = k.run();
    CHECK(is(third.resolved("alarm_off"), false, true) && k.acked.empty());
    third.todo("alarm_off");
    CHECK(third.s.has("alarm_off"));
    CHECK(is(third.resolved("alarm_off"), true, false));
}

static void test_ack()
{
    Settings k;
    Run      r = k.run();
    r.todo("clock");
    r.todo("pin_weak", "PIN", "", "4");
    r.todo("sd_space", "SD", "120 MB");
    r.info("week");
    for (const char* id : { "clock", "week", "unknown" }) CHECK(is(r.ack(id), false, false));
    CHECK(is(r.ack("pin_weak"), true, true) && is(r.ack("pin_weak"), false, false));
    CHECK(r.s.acked("pin_weak") && !r.s.has("pin_weak"));
    CHECK(r.order() == "clock week sd_space");
    CHECK(r.s.ignored().size() == 1 && r.s.ignored()[0].id == "pin_weak" && r.s.print_of("pin_weak") == "4");
    CHECK(k.acked == std::vector<std::string>{ "pin_weak:4:2026-12-22" });
    // A new text (the free space read again) keeps it ignored.
    r.ack("sd_space");
    CHECK(r.s.console_count() == 0);
    r.todo("sd_space", "SD", "90 MB");
    CHECK(r.s.acked("sd_space") && r.s.console_count() == 0);
    CHECK(is(r.unack("sd_space"), true, true) && is(r.unack("sd_space"), false, false) && r.s.console_count() == 1);
    CHECK(k.acked.size() == 1);

    // The next start, about the same thing: ignored. About another: counted.
    Run next = k.run();
    CHECK(is(next.todo("pin_weak", "PIN", "", "4"), true, false) && next.s.acked("pin_weak"));
    CHECK(is(next.todo("pin_weak", "PIN", "", "6"), true, false) && next.s.has("pin_weak"));
    // Only for information for a while, then to do again: still ignored.
    next.todo("pin_weak", "PIN", "", "4");
    next.info("pin_weak", "PIN");
    CHECK(!next.s.acked("pin_weak") && next.s.has("pin_weak"));
    next.todo("pin_weak", "PIN", "", "4");
    CHECK(next.s.acked("pin_weak"));
}

static void test_ack_reminder()
{
    Settings k;
    Run      r = k.run();
    r.todo("alarm_off");
    r.ack("alarm_off");
    r.day = "2027-01-20";
    CHECK(is(r.recheck(), false, false) && r.s.acked("alarm_off"));
    r.day = "2027-01-21";   // 30 days
    CHECK(is(r.recheck(), true, false) && r.s.has("alarm_off"));
    r.remind = false;       // the preference turned off: ignored for good
    CHECK(is(r.recheck(), true, false) && r.s.acked("alarm_off"));
    // A clock that cannot be read does not bring it back.
    r.remind = true;
    r.day    = "";
    CHECK(!r.recheck().shown && r.s.acked("alarm_off"));
    // Ignoring it again starts from that day, with one key.
    r.day = "2027-02-01";
    r.recheck();
    CHECK(is(r.ack("alarm_off"), true, true) && k.acked == std::vector<std::string>{ "alarm_off::2027-02-01" });
}

static void test_keys()
{
    // FNV-1a over the title then the detail, as 8 hex digits after the id.
    CHECK(read_key("week", "", "") == "week:811c9dc5");
    CHECK(read_key("x", "a", "") == "x:e40c292c");
    CHECK(read_key("x", "a", "") == read_key("x", "", "a"));   // one stream: where it splits does not count
    CHECK(read_key("x", "Title", "Detail") != read_key("x", "Title", "Detail!"));

    CHECK(ack_key("pin_weak", "4", "2026-10-17") == "pin_weak:4:2026-10-17");
    CHECK(ack_key("alarm_off", "", "2026-10-17") == "alarm_off::2026-10-17");
    std::vector<std::string> keys = { "pin_weak:4:2026-10-17", "alarm_off::2026-09-01", "sd_space::bad-date",
                                      "pin_lock_off::2026-1-1", "clock::2026-02-30" };
    CHECK(ack_day(keys, "pin_weak", "4") == "2026-10-17" && ack_day(keys, "alarm_off", "") == "2026-09-01");
    CHECK(ack_day(keys, "pin_weak", "6") == "" && ack_day(keys, "pin_weak", "") == "");
    CHECK(ack_day(keys, "sd_space", "") == "" && ack_day(keys, "pin_lock_off", "") == "" && ack_day(keys, "clock", "") == "");
    CHECK(ack_day(keys, "pin", "") == "" && ack_day(keys, "pin", "weak:4") == "" && ack_day({}, "pin_weak", "4") == "");

    CHECK(ack_holds(keys, "pin_weak", "4", "2026-11-15", true) && !ack_holds(keys, "pin_weak", "4", "2026-11-16", true));
    CHECK(ack_holds(keys, "pin_weak", "4", "2030-01-01", false) && !ack_holds(keys, "pin_weak", "6", "2026-10-17", false));
    CHECK(ack_until(keys, "pin_weak", "4", true) == "2026-11-16");
    CHECK(ack_until(keys, "pin_weak", "4", false) == "" && ack_until(keys, "pin_weak", "6", true) == "");

    CHECK(ack_forget(keys, "pin_weak") && !ack_forget(keys, "pin_weak") && !ack_forget(keys, "pin"));
    CHECK(keys.size() == 4);
}

// What PlayGuard 1.4.0, published before the apps shared this code, wrote in
// its config.json: these keys were made by that version's own code. Every entry it holds as
// read or ignored stays so, and nothing is written again for it.
static void test_playguard_1_4_0()
{
    const std::vector<std::string> read  = { "week:77728c00", "sys_firmware:eb0c842c", "update:635b1fbb" };
    const std::vector<std::string> acked = { "pin_weak:4:2026-12-15", "sd_space::2026-12-20" };
    Settings k{ read, acked };
    tidy(k.read, k.acked);
    CHECK(k.read == read && k.acked == acked);

    Run r = k.run();
    CHECK(is(r.info("week", "Last 7 days: 8 h played", "1 h 10 a day on average.\nMost played: Ember Vale (3 h)."), false, false));
    CHECK(is(r.info("sys_firmware", "Le firmware 23.6.0 est sorti", "Cette console est en 23.0.1."), false, false));
    CHECK(is(r.info("update", "PlayGuard 1.5.0 is available", "This console runs 1.4.0."), false, false));
    CHECK(!r.todo("pin_weak", "PIN", "", "4").saved && !r.todo("sd_space", "SD", "90 MB").saved);
    CHECK(r.s.unread_count() == 0 && r.s.acked("pin_weak") && r.s.acked("sd_space"));
    CHECK(k.read == read && k.acked == acked);
    // Reading another one keeps those.
    r.info("sys_hekate", "New");
    r.dismiss("sys_hekate");
    CHECK(k.read.size() == 4 && std::vector<std::string>(k.read.begin(), k.read.begin() + 3) == read);
}

// PlayShelf's development builds hashed a line break between the two: the
// entry stays read, and its key is replaced.
static void test_playshelf_key()
{
    // FNV-1a of "a\nb".
    uint32_t h = 2166136261u;
    for (unsigned char c : std::string("a\nb")) h = (h ^ c) * 16777619u;
    char old[32];
    std::snprintf(old, sizeof(old), "wish.12:%08x", (unsigned)h);
    Settings k{ { old, "update:00000000" }, {} };
    Run      r = k.run();
    CHECK(is(r.info("wish.12", "a", "b"), false, true) && !r.s.has("wish.12"));
    CHECK(k.read == std::vector<std::string>({ "update:00000000", read_key("wish.12", "a", "b") }));
    CHECK(is(k.run().info("wish.12", "a", "b"), false, false));
}

// What it says, not its words: `print`.
static void test_print_of_information()
{
    std::vector<std::string> read, acked;
    {
        // Read by its text, by an app that gave no print (PlayGuard 1.4.0):
        // stays read once its source gives one, and its key becomes that.
        read = { read_key("week", "W", ""), read_key("update", "Version 1.5.0 is available", "You have 1.4.0") };
        Run r{ read, acked };
        const Change c = r.info("update", "Version 1.5.0 is available", "You have 1.4.0", "1.5.0");
        CHECK(!r.s.has("update") && c.saved && !c.shown);
        CHECK(read == (std::vector<std::string>{ read_key("week", "W", ""), print_key("update", "1.5.0") }));
        // Another language, or a new wording: still read. Another version: told.
        CHECK(!r.info("update", "La version 1.5.0 est disponible", "Vous avez la 1.4.0", "1.5.0").shown && !r.s.has("update"));
        CHECK(r.info("update", "La version 1.6.0 est disponible", "Vous avez la 1.4.0", "1.6.0").shown && r.s.has("update"));
        CHECK(r.dismiss("update").saved && !r.s.has("update"));
        // The same words about something else.
        CHECK(r.info("update", "La version 1.6.0 est disponible", "Vous avez la 1.4.0", "1.6.1").shown && r.s.has("update"));
    }
    {
        // The next start, in a third language.
        read = { print_key("update", "1.6.0") };
        Run r{ read, acked };
        CHECK(!r.info("update", "Version 1.6.0 ist da", "", "1.6.0").shown && !r.s.has("update"));
        CHECK(r.resolved("update").saved && read.empty());
    }
    // Pinned, as read_key: one that changes brings back what was read.
    CHECK(print_key("update", "1.5.0") == "update:7bb37bb2");
    // Without a print, nothing changed: the words are the key.
    {
        read.clear();
        Run r{ read, acked };
        r.info("week", "W");
        r.dismiss("week");
        CHECK(read == (std::vector<std::string>{ read_key("week", "W", "") }));
        CHECK(r.info("week", "W2").shown && r.s.has("week"));
    }
}

static void test_recent()
{
    std::vector<Past> recent;
    remember_toast(recent, "", 1);
    CHECK(recent.empty());
    for (int i = 0; i < 12; i++) remember_toast(recent, "message " + std::to_string(i), 100 + i);
    CHECK(recent.size() == MAX_RECENT && recent.front().text == "message 11" && recent.back().text == "message 2");
    remember_toast(recent, "message 5", 200);
    CHECK(recent.size() == MAX_RECENT && recent.front().text == "message 5" && recent.front().when == 200);
    CHECK(recent.back().text == "message 2");
}

static void test_limits()
{
    // An id with a ':' has its own key, and only its own goes.
    Settings k;
    Run      r = k.run();
    r.info("wish.a:b", "1");
    r.info("wish.a", "1");
    r.dismiss("wish.a:b");
    r.dismiss("wish.a");
    CHECK(k.read.size() == 2);
    CHECK(r.resolved("wish.a").saved && k.read == std::vector<std::string>{ read_key("wish.a:b", "1", "") });

    // The oldest go first.
    for (size_t i = 0; i < MAX_READ; i++) {
        r.info("n" + std::to_string(i));
        r.dismiss("n" + std::to_string(i));
    }
    CHECK(k.read.size() == MAX_READ && k.read.front().starts_with("n0:") && k.read.back().starts_with("n199:"));

    // A config.json edited by hand.
    std::vector<std::string> read(MAX_READ + 5, "a:1"), acked(MAX_ACKED + 5, "b::2026-12-22");
    read.back()  = "last:1";
    read.front() = "";
    acked.push_back(std::string(MAX_KEY + 1, 'x'));
    acked.push_back(std::string(MAX_KEY, 'x'));
    tidy(read, acked);
    CHECK(read.size() == MAX_READ && read.back() == "last:1");
    CHECK(acked.size() == MAX_ACKED && acked.back().size() == MAX_KEY && acked[MAX_ACKED - 2] == "b::2026-12-22");
}

int main()
{
    test_rules();
    test_order();
    test_replace_keeps_place();
    test_counts();
    test_dismiss();
    test_resolved();
    test_ack();
    test_ack_reminder();
    test_keys();
    test_playguard_1_4_0();
    test_playshelf_key();
    test_print_of_information();
    test_recent();
    test_limits();
    return CHECK_DONE("notice_logic tests passed");
}
