// direct_link_page — which page of the two consoles' screen (activity/direct_link_activity) a link's state asks
// for, and the words it takes. Pure: host-tested in tests/direct_link.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include "util/direct_link.hpp"

namespace direct_link_page
{

enum class Page {
    Choose,      // no link asked for
    Starting,    // asked, the radio not answering yet
    Waiting,     // for the other console
    Linked,
    Returning,   // the console goes back to its network
    Over,        // why the link ended, or why none was opened
};

// `asked`: this screen asked for a link (open or join) since the last Choose. `refused`: what open() or join()
// answered, End::None when it took the request.
Page page(bool asked, direct_link::End refused, const direct_link::Status& status);

// The code both screens show for one link: the first 8 digits of its random value, in capitals, "3FA9 1C07".
// "" when there is none yet.
std::string code(const std::string& token);

// The kit string that says why ("direct/end_restricted"); "" for End::None and for the app closing.
std::string end_key(direct_link::End end);
// What became of the network: "direct/network_back", "direct/network_lost"; "" when there is nothing to say.
std::string network_key(direct_link::Network network);

}   // namespace direct_link_page
