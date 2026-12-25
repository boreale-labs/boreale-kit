// waiting_line — this console's place in the line of a server that has too many
// downloads at once (Lantern's SPEC.md § 25), as the app keeps it. It is no
// failure: what waits begins by itself when its turn comes. The place is the
// console's, not a file's.
//
// Plain C++ for the host tests (tests/waiting_line). lantern_kit/line fills it,
// view/line_text says it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace waiting_line
{

enum class Stand
{
    FREE,      // no place: a file asked now is sent
    FULL,      // no place: a file asked now would wait
    WAITING,
    TURN,      // its turn has come
};

struct Place
{
    Stand                   stand = Stand::FREE;
    uint32_t                position = 0;        // 1: the next one; 0: not said
    std::optional<uint32_t> minutes{};           // about how long still, never 0; not said when the server cannot tell
    bool                    priority = false;    // a pass was used for it, or the person goes first there
    std::optional<uint32_t> passes{};            // those left this week; nothing: the server has none
    uint32_t                retry = 60;          // seconds before a file may be asked again
    bool operator==(const Place&) const = default;
};

// From the seconds a server says, rounded up.
std::optional<uint32_t> minutes_of(std::optional<uint64_t> seconds);

// Seconds before the place is asked again, which keeps it: a server lets a turn go
// when its console does not come (after 60 s, 10 at least), and its `retry`, minutes
// when the wait is long, is for the files only. Near the front, or without a rank, more often.
constexpr uint32_t NEAR_POSITION = 3, NEAR_SECONDS = 25;
uint32_t ask_again(const Place& p);

// Whether a pass can be used now: it waits, not first already, and has one left.
bool can_pass(const Place& p);

// How a language that counts by the last digit writes a rank: 1st, 2nd, 3rd, 4th,
// 11th, 21st.
enum class Ending
{
    FIRST,   // the 1 alone, which some languages write apart
    ONE,
    TWO,
    THREE,
    OTHER,
};
Ending ending(uint32_t position);

}   // namespace waiting_line
