// direct_link — a radio link between two consoles, with no router and no
// network around them (the games' local communication, ldn): the transport
// under a transfer between two consoles away from home. Lantern § 19.8 says
// what such a link may do; this is where the kit keeps to it.
//
//   direct_link::set_allowed(true);            the app's setting; off by default
//   direct_link::open("Console du salon");     one console, on its user's request
//   direct_link::join();                       the other, on its user's request
//   while (direct_link::busy()) { direct_link::step(); sleep 300 ms; }
//   direct_link::status().other                where the other console is (169.254/16)
//   direct_link::close();                      when the transfer ends
//   direct_link::shutdown();                   when the app closes
//
// The rules, each with its test (tests/direct_link):
//   * off until the app turns it on, and then only when open() or join() is
//     called: nothing here opens a link by itself (L-19.8-3). Call them from
//     what the user does, never from a setting, a timer or a start-up;
//   * never where the parental controls restrict communication with others,
//     nor where that cannot be read (L-19.8-4): the reason comes back;
//   * one other console, and one link at a time (L-19.8-5);
//   * what the radio says is a name and a value drawn at random (L-19.8-6);
//   * closed by close(), by shutdown(), when the other console is gone, and
//     after 2 minutes with nobody (L-19.8-5);
//   * whatever way it ends, an error included, the radio is given back and
//     the console is watched until it is on its network again; the networks
//     the console keeps are never touched.
//
// While a link is up the console is off its network: no server, no broker.
// What goes over the link is the caller's: HTTPS to a pinned certificate
// (L-19.8-1, L-19.8-2, L-19.8-7), which the Lantern SDK does.
//
// step() and the calls that open or close talk to the radio and may take
// seconds: call them from a worker, never from the UI thread. status(),
// busy() and set_allowed() are instant. Thread-safe.
// Not tried on a console yet (docs/direct-link.md says what a trial must
// show). Host-tested with a fake radio (tests/direct_link).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace direct_link
{

enum class Role { None, Open, Join };

enum class Phase {
    Idle,        // no link, and the network settled
    Waiting,     // Open: for the other console; Join: looking for its network
    Linked,      // both consoles on the link
    Returning,   // the link is closed, the console is going back to its network
};

// Why a request was refused, or why the last link ended.
enum class End {
    None,         // accepted (a request), or no link yet
    Off,          // the app did not turn the direct link on
    Busy,         // a link is up, or the console is still going back to its network
    Restricted,   // the parental controls restrict communication with others
    Unread,       // the parental controls could not be read
    Airplane,     // the console's wireless is off
    NoRadio,      // the console gives no local communication to this app
    Failed,       // the radio refused a call (the journal has its code)
    Nobody,       // 2 minutes with nobody
    Lost,         // the link went away: the other console closed, a sleep
    Closed,       // close()
    AppClosing,   // shutdown()
};

// The network the console was on before the link.
enum class Network {
    Untouched,   // no link was opened since the app started
    WasOff,      // the console was on no network before: nothing to go back to
    Returning,   // waited for
    Back,        // on its network again
    NotBack,     // not back after 50 s (airplane mode on and off, or a restart, brings it back)
};

struct Status
{
    Phase       phase   = Phase::Idle;
    Role        role    = Role::None;
    End         end     = End::None;        // of the last link
    Network     network = Network::Untouched;
    std::string other_name;                 // Join: the name the other console says, cleaned
    std::string token;                      // the link's random value, 32 hex digits: the same on both screens
    uint32_t    own     = 0;                // this console's IPv4 address on the link, host order
    uint32_t    other   = 0;                // the other console's; 0 until Linked
    bool        link_local = false;         // both are in 169.254/16 (what Lantern § 19.8 expects)
    unsigned    seconds_left = 0;           // Waiting: before the link closes with End::Nobody
    unsigned    back_ms = 0;                // Network::Back: how long the return took
};

// The app's setting, off by default: while off, open() and join() answer
// End::Off. Turning it off closes nothing: call close().
void set_allowed(bool on);
bool allowed();

// Opens a network and waits for one other console. `name` is what this
// console says of itself by radio (32 bytes of UTF-8 at most, cut and cleaned
// here): a console's name, never an account's. End::None when the link is
// being opened; any other value says why nothing was opened.
End open(const std::string& name);
// Looks for a console that opened, and joins the first one found.
End join();

// Moves the link on: sees the other console arrive or leave, counts the 2
// minutes, joins, and after the end waits for the network. Every 300 ms or so
// while busy(); does nothing otherwise.
void step();
// The link is up, being made, or the network is still waited for.
bool busy();

// Closes the link (the transfer ended, or the user left). The network is
// then waited for by step().
void close();
// The app is closing: closes the link now and gives the radio back, without
// waiting for the network.
void shutdown();

Status status();

// "0x2ecb"-free words for a journal or a test: "restricted", "nobody"…
const char* word(End end);
const char* word(Phase phase);
const char* word(Network network);

// ---- what the radio says (pure) ----
//
// 'B' 'R' 'D' 'L', schema (1), 16 random bytes, the name's length, the name.
// A reader takes a schema it does not know for no network of ours.
namespace advert
{
inline constexpr size_t TOKEN = 16;
inline constexpr size_t NAME_BYTES = 32;
inline constexpr size_t BYTES = 4 + 1 + TOKEN + 1 + NAME_BYTES;   // 54
inline constexpr uint8_t SCHEMA = 1;

struct Said
{
    uint8_t     token[TOKEN] = {};
    std::string name;
};

// `name` cleaned: no control character, cut on a whole UTF-8 character.
std::string clean(const std::string& name);
// Writes the advert into `out` (BYTES at least); its size.
size_t write(uint8_t* out, const uint8_t token[TOKEN], const std::string& name);
// Reads one; false when it is not ours, of another schema, or cut short.
bool read(const uint8_t* data, size_t size, Said& out);
}   // namespace advert

}   // namespace direct_link
