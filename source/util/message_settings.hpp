// message_settings — how the messages of the servers may show on this console,
// as its user decided: server by server, and for all of them. The same for
// every Boréale app, in sd:/config/boreale/messages.json (`schema` 1; the keys
// not known are kept, a file of a newer version is read as absent and never
// written over). No server ever learns what is in it.
//
// plan() tells what is shown now: the user has the last word, then the
// server, whose `display` is only the most it asks for (util/rich_message).
//
// Plain C++ for the host tests (tests/message_settings).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "util/rich_message.hpp"

namespace message_settings
{

using rich_message::Display;
using rich_message::Level;

struct Server
{
    bool    allowed = true;    // false: its messages are read in their screen, and nothing tells of them
    Display most = Display::BANNER;   // a poster is allowed by hand, server by server
    bool    badge = true;      // counted on the bell
    bool    sound = false;
    bool    important = true;  // its important ones are shown first, and are not held for the summary
    // The messages told already on this console (a toast gone by, a banner or
    // a poster closed), the newest last: none comes back, in any app.
    std::vector<std::string> told{};
    bool operator==(const Server&) const = default;
};
constexpr size_t MAX_TOLD = 100;
constexpr size_t MAX_SERVERS = 32;

constexpr int     NO_SUMMARY = -1;
constexpr int64_t FOR_EVER = -1;
struct Settings
{
    std::map<std::string, Server> servers{};   // by the server's uid
    // The minute of the day the messages are told of together, once.
    int     summary = NO_SUMMARY;
    int64_t summary_day = 0;     // the last day (since 1970, on the console's clock) it was
    int64_t quiet_until = 0;     // do not disturb: until then (POSIX), or FOR_EVER; 0: off
    bool operator==(const Settings&) const = default;
    Server of(const std::string& server) const;
    bool   quiet(int64_t now) const { return quiet_until == FOR_EVER || quiet_until > now; }
};

std::string file();
// The defaults when there is no file; `newer`: it comes from a newer version.
Settings read(const std::string& path, bool* newer = nullptr);
// Reads the file again, lets `change` do its work and writes it. False, with why.
bool update(const std::string& path, const std::function<void(Settings&)>& change, std::string* why);
void tell(Settings& settings, const std::string& server, const std::string& message);
bool was_told(const Server& server, const std::string& message);

// ------------------------------------------------------------ what to show now
struct Waiting
{
    std::string server{};
    std::string id{};
    Level       level = Level::INFO;
    Display     display = Display::BRIEF;
    int64_t     when = 0;
    int64_t     expires = 0;
    bool        unread = true;
};
struct Now
{
    int64_t time = 0;         // POSIX
    int64_t day = 0;          // since 1970, on the console's clock
    int     minute = 0;       // of that day
    bool    opening = false;  // the app opens: the only moment for a poster and for the summary
    bool    playing = false;  // a game runs: nothing is shown
};
struct Plan
{
    std::optional<size_t> poster{};    // one at most
    std::optional<size_t> banner{};
    std::vector<size_t>   brief{};     // one toast for all of them
    int                   summary = 0; // the messages one banner tells of, instead of theirs
};
Plan plan(const std::vector<Waiting>& messages, const Settings& settings, const Now& now);
// How one is shown at most, on its own.
Display shown_as(const Waiting& message, const Settings& settings, const Now& now);
// Counted on the bell.
bool counted(const Waiting& message, const Settings& settings, const Now& now);

}   // namespace message_settings
