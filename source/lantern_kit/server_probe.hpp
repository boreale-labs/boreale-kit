// server_probe — one Lantern server read for the shared screen of the servers
// (util/server_list): whether it answers, as whom this console is signed in,
// or why not. What is shared with it is read apart (lantern_kit/sharing).
//
// Blocks: off the UI thread. For an app linked with the Lantern SDK.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include "lantern_kit/session.hpp"
#include "util/server_list.hpp"

namespace lantern_kit
{

server_list::Seen probe(const Server& server, Env& env, lantern::CredentialStore& store);

}   // namespace lantern_kit
