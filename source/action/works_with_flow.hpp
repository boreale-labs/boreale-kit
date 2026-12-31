// works_with_flow — "Apps and companions": what works with the app, ours and
// other authors' (util/works_with), on its own screen
// (activity/works_with_activity). Free to read: nothing is downloaded,
// installed or allowed there, each entry is an address to scan.
//
// The app copies boreale-site's works-with.json to
// resources/boreale/works-with.json and puts line() under its Connections.
// The published list is read once a day at most and shared by every app.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <vector>

#include "util/settings_lines.hpp"
#include "util/works_with.hpp"

namespace works_with_flow
{

struct App
{
    // The app has read the integration's retained message (Home Assistant).
    // Unset: never shown as set up.
    std::function<bool()> integration{};
};
void set_app(App app);

struct Item
{
    works_with::Entry entry;
    works_with::State state = works_with::State::NONE;
};
// What goes with this app on this console, as the card says it now. UI thread.
std::vector<Item> items();

// Asks for the published list when the copy is a day old. Blocking: off the UI
// thread. True when what is listed changed.
bool refresh();

// "Apps and companions", for the app's Connections; does not apply when
// nothing goes with the app.
settings_lines::Line line();
void                 open();

}   // namespace works_with_flow
