// companion_flow — "Also add Holiday house?": the other servers that the
// person who runs one of the user's names to its consoles (SPEC.md § 26). Told
// on the bell, asked once with the name, the host and the server that names it,
// then added without typing anything. A no is kept and can be changed in the
// settings (line()); a server taken off the console counts as a no. A server
// that no longer answers is found again at the address another one gives.
//
// Each server's list is read once a day at most, while it answers. Nothing the
// user agreed to on one server is agreed to on the other.
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>

#include "lantern_kit/servers.hpp"
#include "util/settings_lines.hpp"

namespace companion_flow
{

// The bell's entries, by the server's uid, for the app's notice table: one to
// add, and one whose address changed.
constexpr const char* NOTICE       = "companion.";
constexpr const char* NOTICE_MOVED = "companion_moved.";

struct App
{
    // servers.json changed: one was added, or has another address.
    std::function<void()> changed;
};

// As the main screen opens; then its minute.
void start(App app);
void tick();
// In another language: the bell's entries said again.
void say_again();
// After a sign-in to `server`: its list is read now, and the question asked
// at once when it names one. `done` in any case.
void ask(const lantern_kit::Server& server, std::function<void()> done = nullptr);

// "Servers not added": those refused that a server still names, each to be
// asked about again; does not apply without any.
settings_lines::Line line();

// What the kit's own sign-in and sign-out say (lantern_sign_in_flow).
void signed_in(const lantern_kit::Server& server);
void removed(const lantern_kit::Server& server);

}   // namespace companion_flow
