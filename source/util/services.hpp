// services — the services of a Lantern server that the person turns on and
// off, server by server (SPEC.md § 5.12), as the shared screens say them: what
// a server wishes, how a line of its page reads, and what this app keeps of the
// answers. Only `app_backups` and `saves` may be required: what is shared and
// the messages have their own settings.
//
// Kept in services.json of the app's data folder, by the server's uid, schema
// 1: a newer file is read as no yes at all and never written over; what this
// build does not know is kept. The yes to the backups stays where it was
// (lantern_kit/backup_choice).
//
// The other families with a face on a console (Extra) are not services: a
// server sets no level for them and pairing asks nothing about them. Each is on
// from pairing, and the person turns it off and on again, server by server
// (L-5.12-14 to 16). What a server imposes, such as its line, has no switch.
//
// Plain C++ for the host tests (tests/services).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace services
{

enum class Service : uint8_t
{
    BACKUPS,   // the app's own backups (§ 9.5)
    SAVES,     // the saves of games (§ 9)
};
inline constexpr std::array ALL{ Service::BACKUPS, Service::SAVES };
// The protocol's word, also what the journal and the file say.
constexpr const char* name(Service service) { return service == Service::BACKUPS ? "app_backups" : "saves"; }

template <class E>
class Bits
{
  public:
    constexpr Bits() = default;
    constexpr Bits(std::initializer_list<E> list)
    {
        for (const E e : list) this->add(e);
    }
    constexpr bool has(E e) const { return bits & bit(e); }
    constexpr bool empty() const { return bits == 0; }
    constexpr void add(E e) { bits = (uint16_t)(bits | bit(e)); }
    constexpr void remove(E e) { bits = (uint16_t)(bits & ~bit(e)); }
    constexpr void set(E e, bool on) { on ? this->add(e) : this->remove(e); }
    constexpr Bits operator|(Bits o) const { return of(bits | o.bits); }
    constexpr Bits operator&(Bits o) const { return of(bits & o.bits); }
    constexpr Bits operator-(Bits o) const { return of(bits & ~o.bits); }
    constexpr bool operator==(const Bits&) const = default;

  private:
    static constexpr unsigned bit(E e) { return 1u << (unsigned)e; }
    static constexpr Bits     of(unsigned bits)
    {
        Bits out;
        out.bits = (uint16_t)bits;
        return out;
    }
    uint16_t bits = 0;
};
using Set = Bits<Service>;
inline std::string names(Set set)   // "app_backups,saves", for the journal
{
    std::string out;
    for (const Service s : ALL)
        if (set.has(s)) out += (out.empty() ? "" : ",") + std::string(name(s));
    return out;
}

// The switches of § 5.12's second table, in its order.
enum class Extra : uint8_t
{
    GAMES,        // `library` and `changes`
    TITLES,       // game sheets and their images
    HOMEBREW,
    CHEATS,
    REQUESTS,
    PICKUPS,      // games left for this console: it says it takes none first (§ 23.1)
    WISHES,       // `sync`: wishes and follows
    RANKINGS,     // `sections`
    MIRRORS,      // `peers`: mirrors and consoles nearby
    OFFLINE,      // going on without the server
    COMPANIONS,   // the other servers this one names
};
inline constexpr std::array EXTRAS{ Extra::GAMES,    Extra::TITLES, Extra::HOMEBREW, Extra::CHEATS,  Extra::REQUESTS,  Extra::PICKUPS,
                                    Extra::WISHES,   Extra::RANKINGS, Extra::MIRRORS, Extra::OFFLINE, Extra::COMPANIONS };
// The family's word, also what the journal and the file say.
constexpr const char* name(Extra extra)
{
    constexpr const char* WORDS[] = { "library", "titles", "homebrew", "cheats",  "requests",  "pickups",
                                      "sync",    "sections", "peers",  "offline", "companions" };
    return WORDS[(unsigned)extra];
}
using Extras = Bits<Extra>;
inline std::string names(Extras set)
{
    std::string out;
    for (const Extra e : EXTRAS)
        if (set.has(e)) out += (out.empty() ? "" : ",") + std::string(name(e));
    return out;
}

// What the screen before a code asks (§ 5.12, L-5.12-6): empty when no service
// the app offers is required.
struct Ask
{
    Set  required;
    Set  proposed;
    Set  optional;
    bool empty() const { return required.empty() && proposed.empty() && optional.empty(); }
    bool operator==(const Ask&) const = default;
};

// What this app keeps of one server.
struct Record
{
    bool saves = false;   // the person's yes to send it saves
    Set  pledged;         // required when it was paired with, and agreed to
    Set  stopped;         // of those, turned off since: the app no longer uses the server
    Extras off{};         // switches turned off: the app calls none of their routes there
    bool operator==(const Record&) const = default;
};

// How a service's line reads.
enum class Status
{
    ON,
    OFF,
    PROPOSED,   // off, and the server proposes it
    REQUIRED,   // the server requires it of this console: on, or stopped
};
// `server_requires` and `server_proposes`: what it says now. A required
// service is a proposed one to a console paired before it was (L-5.12-10).
Status status(bool on, bool server_requires, bool server_proposes, bool pledged);
// Whether turning it off is to be warned of: the app will no longer use the
// server (L-5.12-11).
bool warns_before_off(bool server_requires, bool pledged);

std::string file();
Record      load(const std::string& uid);
// Whether the person left this switch on for the server of this uid: what an
// app asks before it calls a family's routes or shows its entries. Any thread.
bool        on(const std::string& uid, Extra extra);
// Turns it off or on again; nothing else is touched or erased (L-5.12-16).
bool        turn(const std::string& uid, Extra extra, bool on, std::string* why);
// Writes what `record` says of this server; an empty one takes its entry
// away. False, with why.
bool save(const std::string& uid, const Record& record, std::string* why);
// The servers this app stays away from: a required service was turned off.
std::vector<std::string> stopped_servers();

}   // namespace services
