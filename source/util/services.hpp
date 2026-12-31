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

class Set
{
  public:
    constexpr Set() = default;
    constexpr Set(std::initializer_list<Service> list)
    {
        for (const Service s : list) this->add(s);
    }
    constexpr bool has(Service s) const { return bits & bit(s); }
    constexpr bool empty() const { return bits == 0; }
    constexpr void add(Service s) { bits = (uint8_t)(bits | bit(s)); }
    constexpr void remove(Service s) { bits = (uint8_t)(bits & ~bit(s)); }
    constexpr void set(Service s, bool on) { on ? this->add(s) : this->remove(s); }
    constexpr Set  operator|(Set o) const { return of(bits | o.bits); }
    constexpr Set  operator&(Set o) const { return of(bits & o.bits); }
    constexpr Set  operator-(Set o) const { return of(bits & ~o.bits); }
    constexpr bool operator==(const Set&) const = default;

  private:
    static constexpr unsigned bit(Service s) { return 1u << (unsigned)s; }
    static constexpr Set      of(unsigned bits)
    {
        Set out;
        out.bits = (uint8_t)bits;
        return out;
    }
    uint8_t bits = 0;
};
inline std::string names(Set set)   // "app_backups,saves", for the journal
{
    std::string out;
    for (const Service s : ALL)
        if (set.has(s)) out += (out.empty() ? "" : ",") + std::string(name(s));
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
// Writes what `record` says of this server; an empty one takes its entry
// away. False, with why.
bool save(const std::string& uid, const Record& record, std::string* why);
// The servers this app stays away from: a required service was turned off.
std::vector<std::string> stopped_servers();

}   // namespace services
