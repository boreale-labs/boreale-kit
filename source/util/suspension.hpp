// Why the person who runs a server suspended an access, and until when
// (SPEC.md § 5.11), as the screens say it. Pure.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

namespace suspension
{

struct Notice
{
    std::string reason{};           // what they wrote to be read, cleaned; "": nothing
    int64_t     until = 0;          // lifted then, 0: until they lift it (or not said)
    bool        messages = false;   // the conversation with them stays open meanwhile
};

// A server's reason at most (L-5.11-3).
constexpr size_t REASON_BYTES = 512;

}   // namespace suspension
