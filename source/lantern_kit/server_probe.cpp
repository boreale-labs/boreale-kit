// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/server_probe.hpp"

#include <string>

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
    const Connected to = connect(server, env, store);
    seen.detail = to.why;
    if (to.status == Status::Ok) {
        seen.reach = Reach::ONLINE;
        if (const lantern::Handshake* hello = to.client->server()) seen.account = std::string(hello->account.name);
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
