// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/server_probe.hpp"

#include <algorithm>
#include <string>

#include "lantern_kit/backup_offer.hpp"

namespace lantern_kit
{

server_list::Seen probe(const Server& server, Env& env, lantern::CredentialStore& store)
{
    using server_list::Reach;
    server_list::Seen seen;
    if (server.uid.empty()) {
        seen.reach = Reach::SIGNED_OUT;
        return seen;
    }
    Connected to = connect(server, env, store);
    seen.detail = to.why;
    if (to.status == Status::Ok) {
        seen.reach = Reach::ONLINE;
        if (const lantern::Handshake* hello = to.client->server()) seen.account = std::string(hello->account.name);
        // Also to a console signed in before its account had the right: their
        // screen is where it signs in again.
        seen.offered.set(services::Service::BACKUPS, app_backup::shown(offer_of(*to.client)));
        seen.offered.set(services::Service::SAVES, to.client->offers(lantern::Family::saves) > 0);
        seen.messages = to.client->offers(lantern::Family::messages) > 0;
        if (const auto* asks = to.client->asks(); asks && asks->services)
            for (const services::Service one : services::ALL) {
                const auto is = [&](const auto& word) { return std::string_view(word) == services::name(one); };
                seen.required.set(one, std::ranges::any_of(asks->services->required, is));
                seen.proposed.set(one, std::ranges::any_of(asks->services->proposed, is));
            }
    } else if (to.suspended) {
        seen.reach      = Reach::SUSPENDED;
        seen.suspension = to.suspension;
    }
    else if (to.away) seen.reach = Reach::AWAY;
    else if (to.status != Status::Failed) seen.reach = Reach::SIGNED_OUT;
    else if (to.closed) seen.reach = Reach::MAINTENANCE;
    else seen.reach = to.silent ? Reach::SILENT : Reach::FAILED;
    return seen;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
