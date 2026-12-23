// lantern_sign_in_flow — signing this console in to a Lantern server, on the
// shared sign-in screen (activity/sign_in_activity): a QR code and a code
// approved on a phone, or an invitation's code. lantern_kit/sign_in_attempt
// does the protocol and keeps what the server gave.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>

#include "lantern_kit/servers.hpp"

namespace lantern_sign_in_flow
{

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
// access until someone removes it there (lantern_kit::sign_out tells it).
void forget(const lantern_kit::Server& server);

}   // namespace lantern_sign_in_flow
