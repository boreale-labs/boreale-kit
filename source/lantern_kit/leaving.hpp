// The sign-outs a server could not be told of because it was in maintenance:
// the access and the server's addresses, kept apart from those in use in
// lantern-leaving.json until the server is told, a month at most. Any thread,
// one call at a time.
//
// The file is lantern.json's kind (credential_store: sealed for this console,
// schema 1, a newer one never written over), with the addresses beside; removed
// once empty.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <lantern/credentials.hpp>

#include "lantern_kit/session.hpp"

namespace lantern_kit
{

struct Leaving
{
    Server               server;   // its uid and addresses
    lantern::Credentials credentials;
};
constexpr int64_t LEAVING_KEPT = 30 * 86400;   // seconds

std::string leaving_file();
// One for each server: a second sign-out before the server was told of the
// first takes its place.
// sign_out(), and what is needed to tell the server afterwards kept when its
// maintenance refused it (Later). What an app calls.
SignedOut leave(const Server& server, Env& env, lantern::CredentialStore& store, std::string* why);
bool keep_leaving(const Server& server, const lantern::Credentials& credentials, int64_t now, std::string* why);
// Those still to tell; the ones kept for too long are dropped.
std::vector<Leaving> load_leaving(int64_t now);
void                 drop_leaving(const std::string& uid);

}   // namespace lantern_kit
