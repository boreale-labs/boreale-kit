// app_backup_flow — the app's own backups on a Lantern server: the shared
// screen (activity/app_backups_activity) over lantern_kit/app_backups, whether
// to name them in a menu at all, and the one sent a day without being asked
// for. The app says what it holds and how to put it back; the rest, the key,
// the consent and the protocol are here, the same for every app.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "lantern_kit/servers.hpp"
#include "util/app_backup.hpp"

namespace app_backup_flow
{

// What a backup holds: util/backup_pack makes one file of several. It must
// have no token, no key and no password in it, and should say its own format's
// version, when it was made and by which console, which the server's word does
// not prove.
struct Made
{
    std::string content{};
    std::string print{};   // the same as long as nothing changed (a hash of what it holds, without the date)
    // With App::parts: set before `make` to the ids the person wants in it. `make` takes out those it had
    // nothing to put for; a part it could not read makes it fail instead, so that no backup goes short.
    std::vector<std::string> parts{};
};

struct App
{
    std::string homebrew;   // its id on every server, never changed: "dev.boreale.playguard"
    std::string what;       // AppBackupsActivity::Service::what; with `parts`, their names are said instead
    // Both blocking, off the UI thread; false with why.
    std::function<bool(Made* made, std::string* why)>                 make;
    // Checks all of `content` before it changes anything.
    std::function<bool(const std::string& content, std::string* why)> restore;
    std::function<void()>                                             restored;   // on the UI thread, after
    // What `content` (make's) holds, named in the person's language, for the
    // screen. Any thread. Unset: the screen does not say.
    std::function<std::vector<app_backup::Item>(const std::string& content)> contents;
    // How the app signs in to `server` again, for a console signed in before
    // the backups were asked for; `done` once it did. Unset:
    // lantern_sign_in_flow::start, which knows nothing of what the app is
    // reading from that server nor of what it keeps of it.
    std::function<void(const lantern_kit::Server& server, std::function<void()> done)> sign_in_again;
    // The kinds of data a backup may hold. The person chooses which, and, where the server asks, whether
    // it is told their ids and the app's version. `restore` must accept a backup that lacks some. Empty:
    // the backups are whole and say nothing, and a server that requires it takes none.
    std::vector<app_backup::Part> parts{};
    // The ids of the parts a file of the backup belongs to (util/backup_pack names it); none: every restore
    // takes it. With it, the person chooses what to put back before anything is downloaded, only those files
    // are, and `restore` gets a pack of them alone. Unset: a backup is downloaded and restored whole.
    app_backup::PartsOf parts_of{};
};

// The screen. `server` is in servers.json, signed in to.
void open(const lantern_kit::Server& server, App app);

// Whether to name the backups in a menu for this server (app_backup::shown).
// Blocking, off the UI thread; NONE without an answer.
app_backup::Offer offer(const lantern_kit::Server& server);

// The backup of the day: sent when the person agreed to this server, a day
// passed and something changed; nothing, and no question, otherwise. Blocking,
// off the UI thread.
// First, what became of a backup left for the console's agent, in `found`.
std::optional<app_backup::Sent> send_if_due(const lantern_kit::Server& server, const App& app,
                                            app_backup::Waiting* found = nullptr);

// The same from the UI thread, once the first screen is there: in the
// background, and what the next start would not mend by itself goes to the
// bell, as the entry NOTICE that `see` opens. `sent` after one went.
constexpr const char* NOTICE = "server_backup";
struct Bell
{
    std::string           label;   // the entry's button
    std::function<void()> see;
};
void start_daily(const lantern_kit::Server& server, App app, Bell bell, std::function<void()> sent = nullptr);
// That one is on its way (any thread): lantern_sign_in_flow::start's `in_use`.
bool sending();

}   // namespace app_backup_flow
