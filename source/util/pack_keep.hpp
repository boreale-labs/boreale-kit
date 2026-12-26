// pack_keep — the app's lines in the list of what a pack installer keeps, so
// installing a pack does not take the app's modules and settings away.
// AIO-Switch-Updater and its forks (OQB-updater) read
// /config/aio-switch-updater/preserve.txt, one path per line from the SD card's
// root. OQB-updater empties /atmosphere/contents/ and /SaltySD/ before it
// installs a pack, then removes from /config the folders it matches to no app
// on the card: what the file lists stays. The same lines also keep a pack from
// writing over those paths, which no pack does for an app's own folders.
//
// The file is the user's. The app adds lines at its end and removes those it
// added, nothing else: every other byte stays as it is. What it added is
// noted in sd:/config/boreale/pack-keep.json (schema 1), with the apps that
// asked for each line: a line the user wrote is never noted, so never removed,
// and one that two apps share stays until the last one lets it go.
// The readers have no comment syntax and take a line of one "\r" for an empty
// path, which then matches everything: no line is ever written empty.
// No UI and no console calls: host-tested (tests/pack_keep) on a fake SD card.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace pack_keep
{

// From the SD card root: "/config/aio-switch-updater/preserve.txt".
std::string sd_path();

// Whether such an installer is on the SD card: its folder in /config (made at
// its first start) or its .nro where it is put.
bool tool_found();

// What every app keeps besides its modules: the folder all Boréale apps share,
// its own settings and its own folder in /switch.
std::vector<std::string> own_paths(const std::string& app_id);

// A path as the readers compare it: slashes one way and single, one in front,
// none at the end, lower case (the card's file system does not tell cases).
std::string canonical(const std::string& line);

// Whether a line of `existing` already keeps `path`: the same path, or a folder
// that holds it.
bool covered(const std::string& existing, const std::string& path);

struct Edit
{
    std::string              text;      // the file's new text ("" when no line is left)
    std::vector<std::string> added;     // the lines put at the end
    std::vector<std::string> removed;   // the lines taken out
    bool                     changed = false;
};

// `existing` without the lines of `drop` (those exact lines, as the app wrote
// them) and with one line for each path of `add` nothing covers yet. The line
// ends of the file are kept, a last line without one gets it first.
Edit edit(const std::string& existing, const std::vector<std::string>& add, const std::vector<std::string>& drop);

struct Done
{
    enum class Outcome
    {
        Unchanged,   // nothing to do (already right, or no such installer on the card)
        Written,
        Failed,
    };
    Outcome outcome = Outcome::Unchanged;
    size_t  added = 0, removed = 0;
};

// Brings the file in line with About › Kept when a pack is installed (`on`)
// for `app_id`: `paths` are what it wants kept now (own_paths() and the
// folders of its modules that are on the card). Off, or for a path it no
// longer gives, its lines go unless another app still asks for them.
// Blocking (SD card): not on the UI thread.
Done sync(bool on, const std::string& app_id, const std::vector<std::string>& paths, std::string* error = nullptr);

}   // namespace pack_keep
