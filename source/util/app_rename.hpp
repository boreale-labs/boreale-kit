// app_rename — the app's files follow it to data_dir().
//
// relocate(): sd:/config/<app> moved to sd:/config/boreale/<app>, the whole
// folder in one rename, so a cut leaves it at one place or the other. Where
// the new one is there already, each entry it lacks is moved and the others
// stay; a file that will not move and is not a log or a cache stops the app
// (State::Stopped). A card that refuses the rename keeps the earlier folder
// for this run (State::Waiting). This goes with the first release after
// PlayGuard 1.6.0 and Pulka 1.0.0 (workbench plans/*/suivi.md).
//
// run(): an app that changed its name (APP_ID) takes over what it kept
// under the earlier one: its files, moved from the earlier data folder to
// data_dir(), and its secrets, sealed again under the new id
// (util/secret_box). The app gives the earlier id and the closed list of
// what is its own; the kit's own files are kit_items().
//
// The earlier folder may be another program's too (on the SD card, names
// that differ only by their case are the same folder), so nothing is taken
// but what the list names and, where an item tells how, what its content
// shows to be the app's. Anything else stays where it is, and the folder goes
// only once it is empty. A file already in the new folder is never written
// over: the earlier one stays too, and the report says so.
//
// Files are renamed, never copied: nothing is there twice or half-written,
// and a full card is no obstacle once the new folder is made. So:
// - cut anywhere: the next start goes on from what is left;
// - no room for the new folder (State::Waiting): nothing moved, and
//   data_dir() is the earlier folder for this run, so what the user changes
//   meanwhile is kept in the one place it will be taken from;
// - the card refuses to move a file the app cannot do without
//   (State::Stopped): the app must say so and quit without writing in its
//   data folder, or its defaults would take that file's place;
// - no room to seal a secret again: it stays as it was, and still opens
//   (secret_box::add_former_id, called here), until a later start.
//
// Both are called at every start, relocate() first, for as long as the app
// keeps this code (once everything is taken, it costs a look for the earlier
// folder and, for run(), the reading of the files in Plan::sealed), before
// anything reads or writes the data folder: migrations::run, the
// configuration, the session journal, and the desktop's device_key().
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace app_rename
{

enum class Kind
{
    File,     // with what paths::atomic_write and put_aside leave beside it (.tmp, .part, .bad)
    Folder,   // with all it holds; one already in the new folder takes what it does not have
};

// Whether what is at `path` is the app's, from its content.
using Check = std::function<bool(const std::string& path)>;

struct Item
{
    std::string name;   // from the data folder: "config.json", "logs/sessions"
    Kind        kind = Kind::File;
    // The app would write another one at once if it were missing (its
    // settings, its accounts): State::Stopped when it cannot be moved.
    bool        needed = false;
    Check       ours   = nullptr;   // none: its name is enough
};

// A JSON object that has every one of `keys`.
Check json_with(std::initializer_list<const char*> keys);
// A text whose first line starts with `start`.
Check first_line(const std::string& start);

// What the kit itself keeps in an app's data folder, for Plan::items.
std::vector<Item> kit_items();

struct Plan
{
    std::string              from;     // the earlier APP_ID
    std::vector<Item>        items;    // kit_items(), then the app's: of two of one name, the later
    std::vector<std::string> sealed;   // files that hold sealed secrets ("github_token" is the kit's)
};

enum class State
{
    Nothing,   // no earlier folder, or nothing of the app's in it
    Done,      // everything that could be taken was
    Waiting,   // no room for the new folder: this run keeps to the earlier one
    Stopped,   // a needed file could not be moved: the app must not go on
};

struct Report
{
    State  state      = State::Nothing;
    size_t moved      = 0;   // items, or entries of a folder already there
    size_t resealed   = 0;   // secrets
    size_t unreadable = 0;   // secrets no key of this console opens, left as they are
    std::vector<std::string> kept;     // in both folders: the earlier one left where it is
    std::vector<std::string> foreign;  // named as one of ours, but its content is not: left
    std::vector<std::string> failed;   // could not be moved, or resealed: tried again at the next start
    // The journal is in the folder being moved: its lines wait here for log().
    std::vector<std::pair<char, std::string>> lines;
};

Report relocate();

Report run(const Plan& plan);

// The report's lines, once the session journal is open. Names and counts,
// nothing of what the files hold.
void log(const Report& report);

}   // namespace app_rename
