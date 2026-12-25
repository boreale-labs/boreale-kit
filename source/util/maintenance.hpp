// maintenance — a server's maintenance as this console keeps it (Lantern's
// SPEC.md § 4.4): planned or under way, until when, and the operator's words. It is
// no failure: what waits for the server goes on by itself afterwards.
//
// Plain C++ for the host tests (tests/maintenance). lantern_kit/maintenance
// fills it, ui/maintenance_text says it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

namespace maintenance
{

struct Said
{
    bool        active = false;   // under way, else planned
    int64_t     start = 0;        // POSIX, 0: not said
    int64_t     end = 0;          // when the server expects to be back, 0: not said. No promise.
    std::string text{};           // a server's words: cleaned, bounded, nothing in it opens
    int64_t     seen = 0;         // when the server last said it
    bool operator==(const Said& o) const { return active == o.active && start == o.start && end == o.end && text == o.text; }
};

// From the protocol's own strings; a time that cannot be read is not said.
Said read(bool active, const std::string& start, const std::string& end, const std::string& text, int64_t now);
constexpr size_t MAX_TEXT = 512;   // bytes, the protocol's limit

// An end that has passed is waited for a little longer, and a maintenance with none
// for a day at most: a server that stopped answering in the middle of one is
// still in it, not broken down.
constexpr int64_t GRACE = 30 * 60;
constexpr int64_t LONGEST = 24 * 3600;
// Whether the server is in it now, as far as is known: what was planned and has begun
// counts, until the server says otherwise.
bool under_way(const Said& said, int64_t now);
// Whether it is still ahead.
bool ahead(const Said& said, int64_t now);

// What to say of it.
enum class Phrase
{
    NONE,
    NOW,            // "In maintenance"
    NOW_UNTIL,      // "In maintenance, back at about 23:30"
    PLANNED,        // "Maintenance planned: 22:00 – 23:30"
    PLANNED_FROM,   // "Maintenance planned from 22:00"
};
Phrase phrase_of(const Said& said, int64_t now);

}   // namespace maintenance
