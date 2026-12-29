// A server's companions (SPEC.md § 26): the other servers of the person who
// runs it, that it names to its consoles. What each one named when it was last
// read, and which the user said no to, in sd:/config/boreale/companions.json;
// what may be offered from it; adding one without typing anything; and the new
// address of a server that moved, once the same key answered there.
//
// The file has `schema` 1: a newer one is read as empty and never written over,
// and the keys this build does not know are written back. It holds no secret.
// The book is the UI thread's; what blocks says so.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <lantern/types.hpp>

#include "lantern_kit/servers.hpp"
#include "lantern_kit/sign_in_attempt.hpp"

namespace lantern_kit::companions
{

// One a server names.
struct Named
{
    std::string              uid, name;
    std::vector<std::string> urls;   // https:// origins, in the order to try them
    std::string              spki;   // its key as 64 hex digits; "" when an authority vouches for it
    bool operator==(const Named&) const = default;
};

// What the server `by` (a uid) named when it was last read, at `at`.
struct List
{
    std::string        by;
    int64_t            at = 0;
    std::vector<Named> items;
};

// One never offered again by itself.
struct Refused
{
    std::string uid, name;
};

struct Book
{
    std::vector<List>    lists;
    std::vector<Refused> refused;
};

constexpr int     SCHEMA      = 1;
constexpr int64_t EVERY       = 86400;   // seconds between two reads of a server's list
constexpr size_t  MAX_REFUSED = 64;      // past it, the oldest no is forgotten

std::string file();
Book        load();
bool        save(const Book& book, std::string* why);

// Whether the list of this server is to be read now: signed in to, not itself
// known only as a companion, and not read for a day.
bool due(const Book& book, const Server& server, int64_t now);
// The list just read, in the place of the last one; those of servers that are
// no longer there go.
void keep(Book& book, List list, const std::vector<Server>& servers);
void refuse(Book& book, const std::string& uid, const std::string& name);
void allow(Book& book, const std::string& uid);

// One to offer, and the server that names it (the first one, in the user's order).
struct Offer
{
    Named  there;
    Server by;
};
// Those never answered; and those refused that a server still names, for the
// settings.
std::vector<Offer> offers(const Book& book, const std::vector<Server>& servers);
std::vector<Offer> said_no(const Book& book, const std::vector<Server>& servers);

// "holidays.example.org" of its first address: what the user is shown.
std::string host(const Named& there);
// servers.json's entry for it, not saved yet: at home and away, from its addresses.
Server entry(const Offer& offer);

// The list of `by`, asked now. Blocks. Nothing, and `why`, when it could not be
// read: what was read before stays.
std::optional<List> read(const Server& by, Env& env, lantern::CredentialStore& store, int64_t now, std::string* why);

enum class How
{
    ADDED,          // `keep` writes it
    AWAY,           // it does not answer, or gives no invitation for now
    OTHER_SERVER,   // another server, or another key, answers there: nothing was sent
    FAILED,
};
struct Joined
{
    How         how = How::FAILED;
    std::string why;
    // The credentials and servers.json, both or none (SignIn). UI thread.
    std::function<bool(std::string* why)> keep;
};
// Its user having said yes: an invitation asked of the server that names it,
// used at once there, under a key of its own. `wait` sleeps that many seconds,
// false to give up. Blocks.
Joined join(const Offer& offer, const std::string& device, const std::function<SignInWorld()>& make_world, const std::function<bool(int)>& wait);

// A server that no longer answers at its address, found at the one another
// server gives for its uid (L-26.3-9).
struct Moved
{
    Server      server;          // with its new addresses, not saved
    std::string by;              // the name of the server that says so
    bool        ask = false;     // its key was never pinned: the user says first
};
// Those of `list` that moved. Only a silent server is looked for. Blocks.
std::vector<Moved> moved(const List& list, const std::vector<Server>& servers, Env& env, lantern::CredentialStore& store);

}   // namespace lantern_kit::companions
