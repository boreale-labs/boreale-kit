// shared_bell_logic — what the app shares with the other Boréale homebrews
// (boreale-link): its entry in their registry (sd:/config/boreale/apps/,
// bl_app), and the bell they share (sd:/config/boreale/notices/,
// bl_notices). The app's side, <APP_ID>.json: each entry with the tab
// where it is dealt with as its route (the app says it), so that a click in
// another homebrew's bell opens the app there (--open=<tab>);
// the app's notices write it. Plain C++ so the host tests can run it
// (tests/shared_bell_logic).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "app_id.h"

namespace shared_bell_logic
{

// The app's module: its files' names, as its topics' level would be.
constexpr const char* MODULE = APP_ID;

// The registry's file under `sd_root` ("/" on the console), and its text
// for this version and .nro (from the SD card's root, "/switch/…"; "" keeps
// the one `previous` says), read over `previous`: "" when nothing changed
// (the SD card is not written at each start) or when a newer version wrote
// it. `publish` is the app's setting that lets the shared agent carry its
// module: 1 writes `publish=1`, 0 writes `publish=0`, -1 keeps what `previous`
// says (absent: not published). `reads_sealed` says this version opens
// link.conf's sealed password wherever it reads it (link_conf_logic::key()):
// said for this version only, never inherited from `previous`. Without it, the
// password stays, or goes back, in clear.
std::string app_file(const std::string& sd_root);
std::string app_text(const std::string& version, const std::string& nro, const std::string& previous, int publish = -1,
                     bool reads_sealed = false);
// The registry's file without that declaration, before another build takes
// the .nro's place: "" when there is nothing to take back or it cannot be written.
std::string without_reads_sealed(const std::string& previous);

struct Entry
{
    std::string id;
    bool        todo = false;   // to do (else for information)
    std::string title;
    std::string detail;
    std::string route;          // its tab (the app says it); "" the home
};

// The file under the SD card's root `sd_root` ("/" on the console).
std::string file(const std::string& sd_root);

// The file's text for `entries` in `lang`, the app's .nro being `nro`
// (from the SD card's root; "" keeps the one `previous` says), read over
// `previous` (the file as it is, "" none): an entry that did not change
// keeps its `updated`, the members the app does not know are kept. ""
// when nothing changed (the SD card is not written), or when `previous` was
// written by a newer version (never written over).
std::string text(const std::vector<Entry>& entries, const std::string& lang, const std::string& nro,
                 const std::string& previous, int64_t now);

// Another homebrew's notice, as the app's bell shows it.
struct Notice
{
    std::string id;
    bool        attention = false;   // to do or failed: amber
    std::string title;
    std::string detail;              // with its progress, when it has one ("40 %")
    std::string route;               // the screen it opens at
};

struct Other
{
    std::string         module;   // "pulka"
    std::string         name;     // its registry's (config/boreale/apps/), else the module
    std::string         nro;      // from the SD card's root, with its '/': "/switch/Pulka/Pulka.nro"; "" unknown
    std::vector<Notice> notices;
    // Its newest release when newer than the one installed (its registry
    // file's version), as the last update check made for all found it
    // (config/boreale/updates.conf, boreale-link's bl_updates); "" none.
    std::string         update;
};

// The other homebrews' notices shown at `now` on a console in `lang`, read
// from under `sd_root`, and their updates: by name; a homebrew whose .nro is
// no longer there, or with nothing to show, left out, and the app itself.
std::vector<Other> others(const std::string& sd_root, const std::string& lang, int64_t now);

}   // namespace shared_bell_logic
