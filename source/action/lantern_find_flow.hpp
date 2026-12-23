// lantern_find_flow — a Lantern server a person does not have yet: looked for
// on the network the console is on, or its address typed. What is done with it
// (kept, signed in to) is the caller's.
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "util/server_address.hpp"

namespace lantern_find_flow
{

struct Picked
{
    std::string name;   // the server's own; "" when it gave none
    std::string url;    // on this network
};

// Asks the network behind a dialog that B or Cancel ends, then which of those
// that answered. `picked` is not called when none was; the person was told why.
void find(std::function<void(const Picked&)> picked);

// The keyboard, on `url` when there is one already. `typed` gets a whole
// https:// address; anything else is refused in words.
void type(const std::string& url, std::function<void(const server_address::Address&)> typed);

}   // namespace lantern_find_flow
