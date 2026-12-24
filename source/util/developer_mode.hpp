// developer_mode — the developer mode saved once for every Boréale app of the
// console, in sd:/config/boreale/developer.json (`schema` 1, `on`): turned on
// or off in one, the others follow at their next start.
//
// An app calls start() as it starts, before its journal's level is set, with
// what its own config.json still says; app::dev_mode() (kit_app.hpp) then
// answers on(), and turning the mode on or off is set(). A mode for this run
// only stays the app's own affair.
//
// Plain C++ (tests/developer_mode).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace developer_mode
{

constexpr int SCHEMA = 1;

// Reads the shared mode. `own`: the app's earlier `dev_mode`, false once it
// was handed over. The shared answer wins, on or off; with none yet, an `own`
// that is on is written there for every app, and one that is off says nothing
// (another app may have it on). True when the app can drop its own value;
// false when the file could not take it (a full card, a newer version's file):
// `own` is what this run follows, and the app keeps it for the next start.
bool start(bool own);

// Whether start() was called: the app follows the shared mode.
bool followed();

// One atomic load: asked as often as needed, from any thread.
bool on();

// For this app now, and the others at their next start. False, with why, when
// it could not be saved: it then holds for this run only.
bool set(bool on, std::string* why = nullptr);

std::string file();

}   // namespace developer_mode
