// seen_messages — the messages seen on this console and not said yet to their
// servers (no network): <data folder>/seen_messages.json, `schema` 2. Only
// ids, and only since the account agreed to say them (SPEC.md L-5.9-56): what
// was seen before it is never kept, and the end of the agreement erases them.
//
// The keys not known are kept; a file of a newer version is read as absent
// and never written over.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace seen_messages
{

constexpr int    SCHEMA = 2;
constexpr size_t MAX_KEPT = 100;   // of a server; the oldest go first

struct Kept
{
    std::string              server;          // its uid
    bool                     agreed = false;   // the last answer of the server
    std::vector<std::string> ids;
    bool operator==(const Kept&) const = default;
};

std::string file();
Kept        load(const std::string& server);   // `server`'s, empty when there is none
bool        save(const Kept& kept, std::string* why);   // the other servers' stay

// What `kept` becomes: a message seen, the agreement as the server says it is,
// and ids said. True when it changed.
bool saw(Kept& kept, const std::string& id);
bool agree(Kept& kept, bool agreed);
bool said(Kept& kept, const std::vector<std::string>& ids);

void forget(const std::string& server);   // no longer signed in to; the file goes with the last one

}   // namespace seen_messages
