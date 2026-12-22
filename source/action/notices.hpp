// notices — the notification bell of the main screen, the same in every app:
// what is worth the user's eye, told by the parts of the app and of the kit
// that see it (notice_logic has the rules). Y on the main screen, or a tap on
// the bell in its header (view/notice_bell), opens the list
// (activity/notices_activity). Each entry can carry an action: the fix
// itself, or the screen where it is made. UI thread only.
//
// The app calls start() once with what it says of its entries (Setup), before
// anything sets one, publish() once its main screen is there, then set(),
// clear() and resolved() from what it reads. What was read and ignored is in
// its settings (kit_settings: notices_read, notices_acked).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "action/notice_logic.hpp"

namespace notices
{

using Level = notice_logic::Level;

// A tab of the main screen's sidebar that shows, on a badge, its entries to do.
struct BadgedTab
{
    int         position = 0;   // in the sidebar
    std::string tab;            // its name in the rules (notice_logic::Rule::tab)
};

struct Setup
{
    // The app's entries: their order, tabs, groups, and which can be ignored.
    notice_logic::Rules rules;
    // The tabs with a badge. None: the list does not speak of them.
    std::vector<BadgedTab> tabs;
    // Whether the preference `kind` (Rule::kind) shows its entries. Unset: all are shown.
    std::function<bool(const std::string& kind)> kind_shown;
    // Before an entry is ignored, once the user confirmed: false stops it, the
    // app having said why (a PIN refused). Unset: allowed.
    std::function<bool()> may_ignore;
    // After Preferences changed what is shown: the app reads its state again,
    // for the entries of a kind turned back on. Unset: nothing.
    std::function<void()> refresh;
};
void start(Setup setup);

struct Entry
{
    notice_logic::Item    item;
    std::string           action_label;   // "" when there is nothing to do but read it
    std::function<void()> action;
};

// Adds or replaces the entry `id`. `action` runs from the list, after it
// closed. `print`: what the entry is about, whatever its words (a version, a
// PIN's length, never the PIN): read or ignored for one, it is told again for
// another, but not for a new wording or another language. To give for any
// information whose text can change while it says the same thing.
void set(const std::string& id, Level level, const std::string& title, const std::string& detail,
         const std::string& action_label = "", std::function<void()> action = nullptr, const std::string& print = "");
// Nothing to say, for now or any more: gone. One read or ignored stays so if
// it comes back in the same words.
void clear(const std::string& id);
// What it says is over, as read (not only unknown for now): gone, and told
// again if it comes back.
void resolved(const std::string& id);
// set() while `on`, else clear().
void toggle(bool on, const std::string& id, Level level, const std::string& title, const std::string& detail,
            const std::string& action_label = "", std::function<void()> action = nullptr, const std::string& print = "");
// The same, resolved() when what it is about was read (`known`) and is fine.
void toggle_or_resolve(bool known, bool on, const std::string& id, Level level, const std::string& title,
                       const std::string& detail, const std::string& action_label = "", std::function<void()> action = nullptr,
                       const std::string& print = "");
// "Open <tab>": the label of an action that opens the tab titled `tab`.
std::string open_label(const std::string& tab);

// Marks an entry for information as read, until its text changes; or every one.
void dismiss(const std::string& id);
void dismiss_all();
// Ignores an entry to do that can be (Rule::ignorable), for 30 days
// (notices_ack_remind) or until what it says is over; the list asks first.
void acknowledge(const std::string& id);
// Counted again.
void reactivate(const std::string& id);
bool can_ignore(const std::string& id);
bool may_ignore();   // Setup's
// Entries ignored 30 days ago count again: for an app that stays open past
// midnight (publish()'s minute does it too).
void recheck();
// Preferences › Notifications changed (a kind, the reminder after 30 days,
// the other homebrews'): the entries follow, the app reads its state again.
void apply_preferences();

std::vector<Entry> list();
std::vector<Entry> ignored();
std::string        ignored_until(const std::string& id);   // the day it counts again, "" with no reminder

// The toasts gone by since the app started, the newest first (Aurore's
// notice_sink): listed last, never counted, saved nor shared.
std::vector<notice_logic::Past> recent();

// The bell's number: every entry listed, and the other homebrews' to do or failed.
int bell_count();
int todo_count();      // of which to do, theirs included: the bell is amber
int action_count();    // the main group's to do
int info_count();      // the main group's information
int console_count();   // the console's to do
// The other Boréale homebrews' notices to do or failed (none when
// notices_others is off), as last read: by publish(), every minute while the
// app is in focus, and by count_others().
int  others_count();
void count_others();
int  tab_count(const std::string& tab);
int  tabbed_count();   // the part of the bell's number that the tabs' badges show
const std::vector<BadgedTab>& tabs();
int         count_of(const std::vector<std::string>& ids);   // to do among `ids`: a row's badge
std::string first_of(const std::vector<std::string>& ids);   // what that badge is for

// Once per start, when the main screen is there: the bell written for the
// other Boréale homebrews (sd:/config/boreale/notices/<app>.json,
// action/shared_bell_logic), then again at each change; and theirs counted.
void publish();

// The list, or a toast when it is empty.
void open();

// The main screen was built (NoticeBell::attach). In another language than the
// last time: the app reads its state again (Setup::refresh), so its entries
// are in that language.
void follow_language();

// Called after every change of what the bell or its list shows.
int  listen(std::function<void()> fn);
void unlisten(int id);

}   // namespace notices
