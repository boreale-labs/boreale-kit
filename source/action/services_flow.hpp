// services_flow — turning a server's services on and off (SPEC.md § 5.12):
// what was agreed to before a pairing, the yes to send it saves, the warning
// before a required service is turned off, and staying away from the server
// until it is on again. util/services keeps the answers; the yes to the
// backups stays lantern_kit/backup_choice's.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "lantern_kit/servers.hpp"
#include "util/services.hpp"

namespace lantern
{
class Client;
}

namespace services_flow
{

// The servers this app stays away from, told to lantern_kit at start-up
// (lantern_sign_in_flow::share_servers() calls it).
void restore();

// A pairing ended: `accepted` is on, `required` is what the server requires
// among them. UI thread.
void agreed_at_pairing(const lantern_kit::Server& server, services::Set accepted, services::Set required);
// Signed out of the server of this uid, or signed in to it again.
void forget(const std::string& uid);

// Whether the person said yes to sending this server saves, and it takes new
// ones. An app asks before every save it sends (L-5.12-3). Any thread.
bool may_send_save(const lantern::Client& client, const std::string& uid);

// The yes to send saves, asked when it was not given. `done` with the answer,
// at once when it was. UI thread.
void ask_saves(const lantern_kit::Server& server, std::function<void(bool yes)> done);

// Whether turning `service` off on `server` is to be warned of: it requires it
// (`server_requires`, as it says now) and this console agreed to that.
bool warns_before_off(const lantern_kit::Server& server, services::Service service, bool server_requires);
// "… requires …: turned off, this app no longer uses it."
std::string warning(const lantern_kit::Server& server, services::Service service);
// The person turned a required service off, past the warning: this app calls
// the server no more. What it was to erase there is erased first.
void left(const lantern_kit::Server& server, services::Service service);
// Saves turned off, warned of first where the server requires them. `done`
// once off.
void stop_saves(const lantern_kit::Server& server, bool server_requires, std::function<void()> done);
// Turned on again after left(), asked first. `done` once it is.
void resume(const lantern_kit::Server& server, services::Service service, std::function<void()> done);

}   // namespace services_flow
