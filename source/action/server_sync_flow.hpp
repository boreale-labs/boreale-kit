// server_sync_flow — "Synchronise" on "My account": what an app holds of one
// Lantern server, read again, and what is due to it sent. In this order: the
// app's own part (its catalogue…), the server's messages, then what the person
// agreed to send and is due (what is shared, the backup of the day), never
// more. The account itself is read by the screen once this ends.
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <optional>

#include "action/app_backup_flow.hpp"
#include "lantern_kit/servers.hpp"

namespace server_sync_flow
{

struct App
{
    // The app's own part: what it keeps of this server read again. Called on
    // the UI thread, `done` on it too, false when it could not be. Unset: none.
    std::function<void(const lantern_kit::Server& server, std::function<void(bool ok)> done)> read;
    // Its backups, for the one of the day. Unset: it has none.
    std::optional<app_backup_flow::App> backups;
};

// For ServerAccountActivity::Service::sync.
std::function<void(std::function<void(bool ok)> done)> of(const lantern_kit::Server& server, App app);

}   // namespace server_sync_flow
