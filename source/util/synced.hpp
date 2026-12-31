// synced — when this app last synchronised with each server, for "My account"
// (activity/server_account_activity): synced.json in the app's data folder,
// by the server's uid. A time as ui::now_stamp() writes it.
//
// Plain C++ for the host tests (tests/synced).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace synced
{

constexpr int SCHEMA = 1;

std::string file();
// "" when never, or when the file cannot be read or is of a newer version.
std::string load(const std::string& server);
// false when not written: a file of a newer version is left as it is.
bool save(const std::string& server, const std::string& stamp);

}   // namespace synced
