// The maintenance of the Lantern servers this console is signed in to
// (SPEC.md § 4.4): one state for each, shared by all its clients, so that a
// single one reads the handshake for all that waits. Any thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <lantern/lantern.hpp>

#include "util/maintenance.hpp"

namespace lantern_kit::maintenance
{

using Said = ::maintenance::Said;

// What every client of the server `uid` is given (ClientConfig::maintenance);
// nullptr for "", a server not known yet. It lives as long as the app.
lantern::ServerMaintenance* shared(const std::string& uid);

// After a handshake read signed in: only then does a server say why it is in
// maintenance and what it plans (L-4.4-6), so what an address asked without the
// token leaves out is not taken for its end.
void note(const lantern::Client& client);

// Planned or under way, as last said; nothing without one, or once it is past.
std::optional<Said> said(const std::string& uid);
// Whether the server is in maintenance now for this console: its library waits. An account
// that may go on during one (an administrator's) finds it open.
bool closed(const std::string& uid);
// In how long to read the handshake again because of one, nothing when
// nothing asks for it.
std::optional<std::chrono::milliseconds> due(const std::string& uid);
// Signed out of it, or signed in with another account.
void forget(const std::string& uid);

// Whether the server answered that it is in maintenance: no failure, nor a sign-out.
bool in_maintenance(const lantern::Error& e);

// The clock its times are held against, in POSIX seconds: the C library's until
// the app's side gives the one its screens show (action/maintenance_flow).
void    set_clock(int64_t (*clock)());
int64_t now();

// How it is said to a person, where a screen only has a line for a reason:
// `words` makes the sentence, set by the app's side with a language
// (action/maintenance_flow). Without it, the operator's words.
void        set_words(std::function<std::string(const Said&)> words);
std::string words(const std::string& uid);
// The reason of `e`, answered to `client`: words(), or plain() for another error.
std::string reason(const lantern::Client& client, const lantern::Error& e);

}   // namespace lantern_kit::maintenance
