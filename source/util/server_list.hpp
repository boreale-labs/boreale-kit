// server_list — what the shared screen of the Lantern servers
// (activity/servers_activity, activity/server_page_activity) says of each one:
// its state from what was last read of it, the words and colour of that state,
// and when it is to be read again. Nothing of the protocol here: what was read
// is given by lantern_kit/server_probe.
//
// Plain C++ for the host tests (tests/server_list).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "util/services.hpp"
#include "util/suspension.hpp"

namespace server_list
{

// How the server answered the last time.
enum class Reach : uint8_t
{
    ASKING,        // not answered yet
    ONLINE,
    SILENT,        // no answer
    MAINTENANCE,   // it says it is in one: nothing is wrong
    SIGNED_OUT,    // it no longer takes this console's access
    AWAY,          // not called: what it requires was refused or stopped
    SUSPENDED,     // this console's access is suspended on the server
    FAILED,        // it answered, and not as expected
};

// What was read of one server.
struct Seen
{
    Reach       reach = Reach::ASKING;
    std::string account;        // who this console is signed in as; "" when not told
    std::string detail;         // why not ONLINE, for the journal and the page
    suspension::Notice suspension{};   // with SUSPENDED
    // What of the sharing was read (ONLINE, for an app that shares).
    bool        sharing_read = false;
    bool        offers_sharing = false;   // it asks for something, or something is on
    int         shared = 0;     // how many choices are on
    bool        owes = false;   // it requires more than was agreed to
    bool        held = false;   // and answers nothing but that until then
    int64_t     held_from = 0;  // POSIX: from when it counts; 0: now
    // ONLINE: the services it offers, and what it asks of them (SPEC.md § 5.12).
    services::Set offered{}, required{}, proposed{};
    services::Extras families{};                // ONLINE: the other families it offers this console
    bool        no_library = false;         // it holds no game (§ 6): not an error, nor a limit
    bool        messages = false;           // it has messages for this console
    bool        sharing_required = false;   // it requires a choice of what is shared
    bool        sharing_proposed = false;
};

// What the screen says of a server.
enum class State : uint8_t
{
    NOT_SIGNED_IN,
    CHECKING,
    ONLINE,
    UNREACHABLE,
    MAINTENANCE,
    SIGNED_OUT,
    WAITING,       // "waiting for your agreement"
    AWAY,          // "not used any more", after a refusal
    SUSPENDED,     // "access suspended", by who runs the server
    FAILED,
    CLEAR,         // reached without encryption, which is not accepted (any more)
};
const char* name(State state);   // for the journal

// `signed_in`: the server has a uid in servers.json.
// `in_maintenance`: what another call to it has learned since it was read.
// `clear`: its address is http:// and util/clear_link does not allow it.
State state_of(bool signed_in, const Seen& seen, bool in_maintenance = false, bool clear = false);

// The kit's text of a state ("servers/state_..."), without the "kit/".
const char* text_key(State state);
// The theme colour of its mark: teal when all is well, amber when the person
// has something to do, the second ink when there is only something to know.
const char* color_key(State state);
// The CadranIcon of its mark.
const char* icon(State state);
// Something the person is to do: said in amber on the line that opens the list.
bool wants_action(State state);

// Whether it is asked again, `age` seconds after its answer: soon when it did
// not answer or holds this app, else now and then. Never while one is asked.
bool stale(const Seen& seen, int64_t age);
constexpr int64_t RETRY_SECONDS = 60;
constexpr int64_t KEEP_SECONDS = 300;

// Its name, else the host of the address it is reached at.
std::string name_of(const std::string& name, const std::string& lan_url, const std::string& wan_url);
// "lan.example.org · wan.example.org", one when there is one.
std::string addresses(const std::string& lan_url, const std::string& wan_url);
// The host (and port) of an https:// address; the text itself when it is none.
std::string host_of(const std::string& url);

}   // namespace server_list
