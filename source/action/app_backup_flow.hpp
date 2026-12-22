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
};

struct App
{
    std::string homebrew;   // its id on every server, never changed: "dev.boreale.playguard"
    std::string what;       // AppBackupsActivity::Service::what
    // Both blocking, off the UI thread; false with why.
    std::function<bool(Made* made, std::string* why)>                 make;
    // Checks all of `content` before it changes anything.
    std::function<bool(const std::string& content, std::string* why)> restore;
    std::function<void()>                                             restored;   // on the UI thread, after
};

// The screen. `server` is in servers.json, signed in to.
void open(const lantern_kit::Server& server, App app);

// Whether to name the backups in a menu for this server (app_backup::shown).
// Blocking, off the UI thread; NONE without an answer.
app_backup::Offer offer(const lantern_kit::Server& server);

// The backup of the day: sent when the person agreed to this server, a day
// passed and something changed; nothing, and no question, otherwise. Blocking,
// off the UI thread.
std::optional<app_backup::Sent> send_if_due(const lantern_kit::Server& server, const App& app);

}   // namespace app_backup_flow
