// notice_logic — what the notification bell holds, the same in every app
// (action/notices has the UI side): one entry per thing worth the user's
// eye, set and cleared by the part of the app that sees it. Two kinds: "to
// do", which stays until what it says is fixed (only its source clears it),
// and "for information", which the user can mark as read; one read comes back
// only when what it says changes (its `print` when its source gives one, else
// its text), or when its source says it was over (resolved) before setting it
// again. A few to do (Rule::ignorable) the user can also
// ignore: no longer counted, listed apart, for 30 days or until fixed.
//
// What the app says of its entries is one table, Rules: their fixed order,
// the tab where each is dealt with, the preference that shows it, the group
// it is listed in. Everything else is here.
//
// What was read and ignored is remembered as keys (read_key, ack_key) in the
// app's config.json (kit_settings: notices_read, notices_acked). Their format
// is the one PlayGuard has published since 1.4.0: changing how a key is made
// brings back every entry already read, so tests/notice_logic pins it.
// Plain C++ so the host tests can run it (tests/notice_logic).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace notice_logic
{

enum class Level
{
    Action,   // to do: cleared only by its source
    Info,     // for information: the user can mark it as read
};

enum class Group
{
    Main,      // what the app is about
    Console,   // the console under it (its firmware, its SD card…): listed last, folded on one line
};

// What the app says of one entry, or of every entry of a prefix.
struct Rule
{
    const char* id;                    // "week"; a trailing '_' or '.' makes it a prefix ("sys_", "wish.")
    const char* tab       = "";        // the main screen's tab where it is dealt with; "" none
    const char* kind      = "";        // the preference that shows it (Setup::kind_shown); "" always shown
    Group       group     = Group::Main;
    bool        ignorable = false;     // to do, but the user may choose to ignore it
};

// The app's table: within a group and a kind, the entries come in its order,
// whatever the order their sources set them in; the ids not in it come after,
// in the order they were first set. The first rule that matches an id is its
// own, so a prefix goes after the ids it would hide.
class Rules
{
  public:
    Rules() = default;
    explicit Rules(std::vector<Rule> table, std::string other = "") : rows(std::move(table)), other_tab(std::move(other)) {}

    int         rank_of(const std::string& id) const;
    Group       group_of(const std::string& id) const;
    std::string tab_of(const std::string& id) const;   // `other` for an id not in the table
    std::string kind_of(const std::string& id) const;
    bool        ignorable(const std::string& id) const;

  private:
    std::vector<Rule> rows;
    std::string       other_tab;

    const Rule* find(const std::string& id) const;
};

struct Item
{
    std::string id;
    Level       level = Level::Info;
    Group       group = Group::Main;
    int         rank  = 0;
    std::string title;
    std::string detail;
    uint64_t    order = 0;   // when it was first set: entries keep their place
};

// What is remembered between two starts: the app's settings, changed in place.
struct Saved
{
    std::vector<std::string>&    read;     // read_key()s, the newest last
    std::vector<std::string>&    acked;    // ack_key()s, the newest last
    bool                         remind;   // an entry ignored counts again after 30 days
    std::function<std::string()> today;    // "YYYY-MM-DD", asked only when an ignored entry needs it
};

// What a call changed.
struct Change
{
    bool shown = false;   // what the bell or its list shows
    bool saved = false;   // Saved: the settings are to be written
};

class Store
{
  public:
    Store() = default;
    explicit Store(Rules r) : table(std::move(r)) {}
    const Rules& rules() const { return this->table; }

    // Adds the entry, or replaces the one with the same id. `print` is what
    // it is about, whatever the words and the language (a version: never a
    // secret): information read about the same one stays read, an entry to do
    // ignored about it stays ignored. Without it, information stays read for as
    // long as its text is the same.
    Change set(Saved& saved, const std::string& id, Level level, const std::string& title, const std::string& detail,
               const std::string& print = "");
    // Its source has nothing to say, for now or any more: gone, but what was
    // read or ignored is remembered.
    Change clear(const std::string& id);
    // What it says is over, as its source knows: gone, no longer ignored, and
    // told again if it comes back, even in the same words. (One read is
    // forgotten only when it was there: a source that has read nothing yet
    // ends nothing.)
    Change resolved(Saved& saved, const std::string& id);
    // Marks an entry for information as read. Nothing for one to do.
    Change dismiss(Saved& saved, const std::string& id);
    // Ignores an entry to do the user may ignore, from today; or counts it again.
    Change ack(Saved& saved, const std::string& id);
    Change unack(Saved& saved, const std::string& id);
    // The entries ignored 30 days ago count again (the day, or the
    // preference, changed).
    Change recheck(Saved& saved);

    bool has(const std::string& id) const;     // set and shown
    bool acked(const std::string& id) const;   // set and ignored
    std::string print_of(const std::string& id) const;

    // What the bell lists: the main group's entries to do, its information,
    // then the console's in the same way; each kind in the table's order.
    std::vector<Item> visible() const;
    // The entries ignored, in the same order.
    std::vector<Item> ignored() const;

    int unread_count() const;    // everything visible() lists: the bell's number
    int todo_count() const;      // of which to do, either group: the bell is amber
    int action_count() const;    // the main group's to do
    int info_count() const;      // the main group's information
    int console_count() const;   // the console's to do
    int tab_count(const std::string& tab) const;               // to do on that tab: its badge
    int count_of(const std::vector<std::string>& ids) const;   // to do among `ids`: a row's badge
    // The first to do among `ids`, in the bell's order: what a row's badge is for. "" none.
    std::string first_of(const std::vector<std::string>& ids) const;

  private:
    struct Slot
    {
        Item        item;
        std::string print;
        bool        dismissed = false;
        bool        acked     = false;

        bool shown() const { return !this->dismissed && !this->acked; }
        bool todo() const { return this->shown() && this->item.level == Level::Action; }
    };
    Rules             table;
    std::vector<Slot> slots;
    uint64_t          next_order = 1;

    Slot*             find(const std::string& id);
    const Slot*       find(const std::string& id) const;
    int               count(Group group, Level level) const;
    std::vector<Item> sorted(bool acked) const;
    bool              recheck(const Saved& saved, Slot& slot) const;
};

constexpr size_t MAX_READ  = 200;   // keys kept, the oldest go first
constexpr size_t MAX_ACKED = 16;
constexpr size_t MAX_KEY   = 96;    // characters; a longer one is dropped

// The keys as read from config.json: none empty or too long, the newest
// kept. For the app's own check of its settings.
void tidy(std::vector<std::string>& read, std::vector<std::string>& acked);

// An entry read: its id and a hash of its text ("week:1a2b3c4d").
std::string read_key(const std::string& id, const std::string& title, const std::string& detail);

// The same for an entry whose source gives a `print`: a new wording or another
// language does not bring it back. One read by its text before that stays read:
// set() replaces its key.
std::string print_key(const std::string& id, const std::string& print);

// An entry ignored: its id, what it was about (`print`, "" for nothing) and
// the day ("pin_weak:4:2026-10-17").
std::string ack_key(const std::string& id, const std::string& print, const std::string& day);
// The day `keys` says `id` was ignored, while about the same `print`; "" when it was not.
std::string ack_day(const std::vector<std::string>& keys, const std::string& id, const std::string& print);
// Still ignored on `today`: for 30 days with `remind`, for good without.
bool ack_holds(const std::vector<std::string>& keys, const std::string& id, const std::string& print,
               const std::string& today, bool remind);
// The day it counts again ("" without `remind`, or not ignored).
std::string ack_until(const std::vector<std::string>& keys, const std::string& id, const std::string& print, bool remind);
// `keys` without `id`'s. True when one went.
bool ack_forget(std::vector<std::string>& keys, const std::string& id);

// The toasts gone by since the app started, for who looked away: the newest
// first, a text said again only at its last time. Never saved nor counted.
struct Past
{
    std::string text;
    int64_t     when = 0;   // seconds since 1970
};
constexpr size_t MAX_RECENT = 10;
void remember_toast(std::vector<Past>& recent, const std::string& text, int64_t when);

}   // namespace notice_logic
