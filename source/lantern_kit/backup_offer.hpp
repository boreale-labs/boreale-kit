// backup_offer — whether a server takes an app's own backups from this console
// (SPEC.md § 9.5), as its handshake and the account's rights say: apart from
// lantern_kit/app_backups for an app that only reads it along with the rest.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <lantern/lantern.hpp>

#include "util/app_backup.hpp"

namespace lantern_kit
{

// What the server offers a client signed in to it. Blocking: one question at
// most, to a server that offers them to others than this console.
app_backup::Offer offer_of(lantern::Client& client);

}   // namespace lantern_kit
