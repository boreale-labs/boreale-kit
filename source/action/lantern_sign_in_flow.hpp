// lantern_sign_in_flow — signing this console in to a Lantern server, on the
// shared sign-in screen (activity/sign_in_activity): a QR code and a code
// approved on a phone, or an invitation's code. lantern_kit/sign_in_attempt
// does the protocol and keeps what the server gave.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "lantern_kit/servers.hpp"

namespace lantern_sign_in_flow
{

// The servers are every Boréale app's (lantern_kit/shared_servers): call once
// at start-up, after the app's own migrations and before anything reads them.
// Takes what this app kept for itself into the shared files, and forgets what
// it agreed to send with an access another app has since removed or replaced.
// Returns (old id, id now) for the servers another app had already added.
std::vector<std::pair<std::string, std::string>> share_servers();

// "This server is removed from all the Boréale apps of this console.": for the
// app's own question before it takes a server off the list.
std::string removal_note();

// `server` is in servers.json already. `done(true)` once signed in and the
// screen closed; `done(false)` when it was left, refused or failed (the
// person was told).
//
// Signed in again, the access the new one took the place of is withdrawn from
// the server, whose list would show this console twice: in the background, and
// a failure changes nothing here. Not while `in_use` (asked on the UI thread)
// says that something still reads with it.
void start(const lantern_kit::Server& server, std::function<void(bool signed_in)> done, std::function<bool()> in_use = nullptr);

// Forgets this console's credentials for `server` and its uid in
// servers.json, so it signs in again, and the yes to send it this app's
// backups (lantern_kit/backup_choice). The server is not told: it lists the
// access until someone removes it there. leave() tells it.
void forget(const lantern_kit::Server& server);

// Signs out for good, the person having confirmed: nothing more is sent from
// now on, the server is asked in the background to withdraw this console's
// access and to erase what it shared, then all of it is forgotten here,
// whatever the server answered. The person is told when it could not be: the
// access is then still listed there; a server in maintenance is told later (tell_due). `done(true)` once forgotten (server.uid is
// empty in servers.json, the rest of it is the caller's to remove);
// `done(false)` when the access could not be erased from the SD card, which
// they were told too. UI thread; one at a time, and no sign-in meanwhile.
void leave(const lantern_kit::Server& server, std::function<void(bool left)> done);

// The servers left during their maintenance (leave) are told now, in the background, if they
// can be: maintenance_flow calls it as the app starts and from time to time.
void tell_due();

}   // namespace lantern_sign_in_flow
