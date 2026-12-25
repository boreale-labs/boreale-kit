// maintenance_flow — the maintenance of the Lantern servers an app uses, the
// same in every app: told on the bell before and while it lasts, a word shortly
// before it begins and when the server is back, and the server asked again by
// itself at the moment it gave (SPEC.md § 4.4), once for all that waits. The app
// draws what it shows of it from sentence(), and holds what needs the server
// while closed().
//
// What is known comes with any call signed in to a server
// (lantern_kit/maintenance): nothing more is asked when there is none.
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only,
// but for App::servers.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "lantern_kit/servers.hpp"
#include "util/maintenance.hpp"

namespace maintenance_flow
{

// The bell's entries, by the server's id, for the app's notice table.
constexpr const char* NOTICE = "maintenance.";

struct App
{
    // Those of servers.json as they are now, signed in to. Any thread.
    std::function<std::vector<lantern_kit::Server>()> servers;
    // Where the bell's entry leads, and the words on it; unset: it is only read.
    std::string                                     see_label;
    std::function<void(const lantern_kit::Server&)> see;
};

// As the main screen opens: what a sign-out left to say is said too.
void start(App app);
// The main screen's minute, and after a call that may have learned something: what
// changed is told to who listens.
void tick();
// In another language: the bell's entries said again.
void say_again();

// Called when the maintenance of a server is planned, changes, begins or is over.
int  listen(std::function<void()> fn);
void unlisten(int id);

// Whether what needs `server` waits; and what is known of it.
bool                             closed(const lantern_kit::Server& server);
std::optional<maintenance::Said> said(const lantern_kit::Server& server);
// "In maintenance, back at about 23:30", or what is planned; "" without one.
std::string sentence(const lantern_kit::Server& server);
// The same with the operator's words under it.
std::string sentence_and_words(const lantern_kit::Server& server);

// "Try again": the server is asked now. Said to the person when it is still in it.
void check(const lantern_kit::Server& server, std::function<void(bool over)> done = nullptr);

}   // namespace maintenance_flow
