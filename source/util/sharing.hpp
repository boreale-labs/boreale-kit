// sharing — what a person may let a server know of this console and of them
// (SPEC.md § 5.10, § 5.9), as the shared screens ask for it
// (activity/sharing_ask_activity, activity/sharing_choices_activity). This is
// the part without a screen nor the protocol: plain sets of choices, which of
// them do something together, and what is new enough to be asked.
//
// Plain C++ for the host tests (tests/sharing).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>

#include "util/server_space.hpp"

namespace sharing
{

// One yes or no each, in the order of the screens.
enum class Item : uint8_t
{
    // What the console sends.
    SYSTEM,
    GAMES,
    HOMEBREW,
    PLAY,
    // What the server does with it.
    VIEW,         // shown to those who run it, console by console
    STATISTICS,
    MESSAGES,     // chooses by it whom to write to
    RANKINGS,     // counts the games in lists that every user of the server sees
    DOWNLOADS,    // looks at the downloads too, for the three above
    HISTORY,      // keeps what changed, not only the last state
    // Apart from it, and for the whole account.
    SEEN,         // says which of its messages were seen
};
inline constexpr std::array ITEMS{ Item::SYSTEM, Item::GAMES, Item::HOMEBREW, Item::PLAY, Item::VIEW, Item::STATISTICS,
                                   Item::MESSAGES, Item::RANKINGS, Item::DOWNLOADS, Item::HISTORY, Item::SEEN };
const char* name(Item item);   // for the journal and the file

class Items
{
  public:
    constexpr Items() = default;
    constexpr Items(std::initializer_list<Item> items)
    {
        for (const Item i : items) this->add(i);
    }
    constexpr bool  has(Item i) const { return bits & bit(i); }
    constexpr bool  empty() const { return bits == 0; }
    constexpr void  add(Item i) { bits = (uint16_t)(bits | bit(i)); }
    constexpr void  remove(Item i) { bits = (uint16_t)(bits & ~bit(i)); }
    constexpr void  set(Item i, bool on) { on ? this->add(i) : this->remove(i); }
    constexpr Items operator|(Items o) const { return of(bits | o.bits); }
    constexpr Items operator&(Items o) const { return of(bits & o.bits); }
    constexpr Items operator-(Items o) const { return of(bits & ~o.bits); }
    constexpr bool  operator==(const Items&) const = default;

  private:
    static constexpr unsigned bit(Item i) { return 1u << (unsigned)i; }
    static constexpr Items    of(unsigned bits)
    {
        Items out;
        out.bits = (uint16_t)bits;
        return out;
    }
    uint16_t bits = 0;
};
std::string names(Items items);   // "system,play", for the journal

inline constexpr Items SECTIONS{ Item::SYSTEM, Item::GAMES, Item::HOMEBREW, Item::PLAY };
inline constexpr Items USES{ Item::VIEW, Item::STATISTICS, Item::MESSAGES, Item::RANKINGS, Item::DOWNLOADS, Item::HISTORY };

// What of `chosen` does something: a section goes nowhere without a use that
// reads it, a use has nothing to read without a section.
Items working(Items chosen);
// What of `fresh` is worth a question to a person who said yes to `on`: what
// would do nothing even with all of it is not asked.
Items worth_asking(Items fresh, Items on);

// Why nothing would leave, for a person who made choices all the same.
enum class Missing
{
    NOTHING,
    SECTION,   // uses, and nothing they can read
    USE,       // sections, and nothing to do with them
};
Missing missing(Items chosen);

// What the server says of itself, as far as this console can tell.
enum class Offer
{
    NONE,         // it asks for nothing
    ASKS,
    OLD_ACCESS,   // this console's access is too old to tell: signing in again would
};
const char* name(Offer offer);

constexpr int64_t NO_LIMIT = -1;   // of days

struct State
{
    server_space::Got got = server_space::Got::FAILED;
    std::string       detail{};
    Offer             offer = Offer::NONE;
    Items             offered{};   // what this server asks for and this app can give
    Items             on{};        // what the person said yes to
    Items             ask{};       // what is new to them: to be asked
    int64_t           accounts = 1;   // how many accounts a game needs to be in a list
    int64_t           days = 0;       // how long a history is kept, or NO_LIMIT
    // What they had said yes to, when it is asked again because it changed; 0: it is not.
    int64_t accounts_before = 0;
    int64_t days_before = 0;
    int64_t days_on = 0;       // what the history that is on was agreed for, or NO_LIMIT
    bool    untold = false;    // the server does not know yet of a choice made here
};

// How a choice ended.
struct Reply
{
    bool              kept = false;   // written: it holds, whatever the server answered
    std::string       detail{};
    // Whether the server knows what it has to: what was stopped, the messages
    // seen. Not OK: told at the next call that reaches it.
    server_space::Got told = server_space::Got::OK;
};

// What tells a question from another: the same one is shown twice at most.
std::string print_of(const State& state);
constexpr int TIMES = 2;   // "later" brings it back once

// At 1 or 2 accounts, the others can guess who plays (L-5.10-58).
constexpr bool can_guess(int64_t accounts) { return accounts <= 2; }

// A number of days in the unit a person would use.
struct Span
{
    enum class Unit { FOREVER, MONTHS, DAYS } unit = Unit::FOREVER;
    int64_t n = 0;
};
Span span_of(int64_t days);

}   // namespace sharing
