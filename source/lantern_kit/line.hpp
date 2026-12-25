// The lines of the Lantern servers this console is signed in to (SPEC.md § 25):
// one place for each server, shared by all its clients, so that a single one asks
// for all that waits. Any thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <optional>
#include <string>

#include <lantern/lantern.hpp>

#include "util/waiting_line.hpp"

namespace lantern_kit::line
{

using Place = waiting_line::Place;

// What every client of the server `uid` is given (ClientConfig::line); nullptr for
// "", a server not known yet. It lives as long as the app. The server is told that
// a client can wait only when it has a ClientConfig::pace too.
lantern::ServerLine* shared(const std::string& uid);

Place read(const lantern::QueuePlace& p);
// The server had this console wait: no failure.
bool  queued(const lantern::Error& e);

// Where this console stands, as last said; nothing when nothing makes it wait.
std::optional<Place> place(const std::string& uid);

enum class Asked
{
    OK,
    NO_PASS,   // none left, or no place any more: nothing was spent
    FAILED,
};
// The calls of a signed-in client, which block. Each leaves what the server said in
// place(); `out`, when given: that too.
Asked look(lantern::Client& client, Place* out = nullptr);   // asking keeps the place
Asked use_pass(lantern::Client& client, Place* out = nullptr);
// The place, or the turn, goes to somebody else at once. Best effort: one not given
// back ends by itself.
bool  leave(lantern::Client& client);

}   // namespace lantern_kit::line
