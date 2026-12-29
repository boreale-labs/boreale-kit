// shared_servers — the Lantern servers are every Boréale app's: a server
// added, paired, changed or removed in one is so in all. They are in
// sd:/config/boreale/: servers.json (lantern_kit/servers), lantern.json (one
// access per server, lantern_kit/credential_store), lantern-leaving.json and
// companions.json. What a person agreed to send stays each app's own
// (sharing.json, backups.json).
//
// share_servers() moves what an app kept for itself before, once, then erases
// it. stale_accesses() tells what another app signed out or replaced, for the
// app to forget what was agreed for the earlier access. Plain C++, no SDK.
// An app calls lantern_sign_in_flow::share_servers(), which does both.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace lantern_kit
{

struct Shared
{
    // Servers another app had already added: the id this app knew one by,
    // then the one it has now, for what the app keeps by id.
    std::vector<std::pair<std::string, std::string>> renamed;
    // uids for which this app's own access was not the one kept.
    std::vector<std::string> replaced;
};

// Takes this app's servers.json, lantern.json, lantern-leaving.json and
// companions.json (in paths::data_dir()) into the shared files. A server both
// have (same uid, or same address before pairing) is listed once, with the
// access that holds the most rights; the other access goes to
// lantern-leaving.json for its server to be told. One removed by another app
// is not brought back. A file of a newer version, or one that cannot be read
// or written, stays where it is and is taken another time.
// Once at start-up, before any thread, after the app's own migrations.
// Migration: goes from 2027-06 on.
Shared share_servers();

// The uids of the servers whose access is no longer the one this app last saw
// (signed out, removed or signed in again, here or in another app), and notes
// what it sees now, in accesses.json of the app's data folder.
std::vector<std::string> stale_accesses();
// Whether an access to the server of this uid is kept on the console.
bool has_access(const std::string& uid);

std::string accesses_file();

}   // namespace lantern_kit
