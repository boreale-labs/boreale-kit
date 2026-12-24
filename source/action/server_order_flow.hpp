// server_order_flow — the Lantern servers in the user's order, for an app's
// Connections: a line there with two servers or more (none with one), then the
// list, where A on a server changes its place. An app whose downloads can go on
// with another server also shows "Also download elsewhere" for each: it asks
// lantern_kit::may_help() before it uses a second one.
//
// Written to servers.json at once; the app reads it again when it is back on
// its own screen (lantern_kit::load_servers()).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include "util/settings_lines.hpp"

namespace server_order_flow
{

struct Options
{
    // Whether the app honours may_help(). Off, only the order is shown: a
    // switch that does nothing is not offered.
    bool elsewhere = false;
};

// "Order of the servers" and their names; does not apply with fewer than two.
settings_lines::Line line(Options options = {});
// The list itself.
void open(Options options = {});

}   // namespace server_order_flow
