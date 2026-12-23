// message_flow — the messages of the servers as they come to the user outside
// of their conversation: a poster as the app opens, a banner on its main
// screen, a toast that goes by itself, one summary a day. What each server may
// do is its user's to say (util/message_settings), and nothing is shown twice.
//
// The app reads its servers' messages as it always did and gives them all to
// show(), as it opens and when new ones come; its main screen holds a slot
// for the banner. The bell stays the app's: one line per server, with
// counted(). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <vector>

#include "util/message_settings.hpp"
#include "util/server_space.hpp"
#include "view/message_view.hpp"

namespace message_flow
{

struct Source
{
    server_space::Server               server;
    message_view::Host                 host;       // host.server: its id in the settings
    std::vector<server_space::Message> messages;   // sanitized (server_space::sanitize)
    std::function<void()>              open;       // its conversation
};

// `opening`: the app opens, the only moment for a poster and the summary.
// `playing`: a game runs under the app, and nothing is shown.
void show(std::vector<Source> sources, bool opening = false, bool playing = false);

// Where the banner goes: an empty box the app's main screen puts at its top.
aurore::Box* slot();

// How many of a server's messages count on the bell.
int counted(const Source& source);

// The settings, read once; a change is there at once and written off the UI
// thread. False when they come from a newer version, and stay as they are.
const message_settings::Settings& settings();
bool                              change(std::function<void(message_settings::Settings&)> how);

}   // namespace message_flow
