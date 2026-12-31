// server_address — the address of a Lantern server as a person types it:
// made whole (https:// unless http:// is typed, no space, no slash at the end), and said to be on the
// home network or not, which decides how its certificate is trusted: a home
// server shows its own key, one on the Internet needs a known authority.
// Plain C++: host-tested (tests/server_address).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

#include "util/privacy.hpp"

namespace server_address
{

struct Address
{
    std::string url;         // "" when what was typed is no https:// or http:// address
    bool        lan = false;
    // Typed as http://: nothing is encrypted, and the person is asked (action/clear_warning).
    bool        plain = false;
    // http:// to a number that is not of a local network: never taken (§ 2.6).
    bool        public_plain = false;
};
Address read(const std::string& typed);

// What stands for the server's addresses and uid in a report, from the text of
// servers.json; and that rule given to every way out (util/outgoing).
std::vector<privacy::Word> words(const std::string& servers);
void                       install(std::string servers_file);

}   // namespace server_address
