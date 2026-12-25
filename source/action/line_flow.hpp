// line_flow — waiting for one's turn at a Lantern server that has too many
// downloads at once (SPEC.md § 25), the same in every app: the place kept while the
// app does something else, a pass used once the person said so, the place given back.
// A download that waits by itself needs none of it: its client does (lantern_kit/line).
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "lantern_kit/servers.hpp"
#include "util/waiting_line.hpp"

namespace line_flow
{

using Place = waiting_line::Place;

// Where this console stands at `server`, as last said; nothing when nothing makes it wait.
std::optional<Place> place(const lantern_kit::Server& server);

// Asks the server where this console stands (waiting_line::ask_again()), which keeps the
// place, until let_go() or until it does not wait any more. For what waits while nothing reads from it.
void keep(const lantern_kit::Server& server);
void let_go(const lantern_kit::Server& server);
bool kept(const lantern_kit::Server& server);

// "Go first": asks the person, since passes are few, then uses one and says what came of it.
void use_pass(const lantern_kit::Server& server);
// Nothing here needs `server` any more: its place, or its turn, goes to somebody else at
// once. For an app that waited there.
void leave(const lantern_kit::Server& server);

// Called after each answer to one of these.
int  listen(std::function<void()> fn);
void unlisten(int id);

}   // namespace line_flow
