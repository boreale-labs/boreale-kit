// The Lantern client's world on this platform: its transport (libcurl on a
// PC, mbedTLS over the console's sockets on the Switch, none in a browser),
// the trust that transport applies, random bytes, the time, and the
// credentials on the SD card. One per operation: it holds its connections
// and the key it saw, and is not shared between threads, but for lane() and
// close_idle().
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "lantern_kit/credential_store.hpp"
#include "lantern_kit/discovery.hpp"
#include "lantern_kit/session.hpp"
#include "lantern_kit/system.hpp"

namespace lantern_kit
{

// The simulators' demo (sim/sim_lantern): in their place, a transport that
// answers for the demo server (its key looked at by the trust, as a real one has
// it) and the credentials of its pairing. Set at the
// simulator's start; never on a console.
struct SimHooks
{
    std::function<std::unique_ptr<lantern::Transport>(lantern::ServerTrust&)> transport;
    std::function<std::unique_ptr<lantern::CredentialStore>()> store;
    std::function<std::vector<Found>()> found;   // what answers on its network
};
void set_sim(SimHooks hooks);

// What the app says of itself, once at start-up and before any thread.
struct Setup
{
    // The rights it asks for when it signs in, beyond those of the Boréale
    // apps, which are always added: one access serves them all. A server
    // ignores the ones it does not know.
    std::vector<std::string> scopes;
    // The services of SPEC.md § 5.12 this app has: what a server that requires
    // one is told it agreed to, and what its pages offer. One it does not list
    // is not asked for when a server requires it.
    services::Set services{};
    // The switches of SPEC.md § 5.12 this app has: a server's page offers each
    // one the server offers, on until the person says otherwise. The app asks
    // services::on() before it calls a family's routes.
    services::Extras extras{};
    // The console's certificate authorities (PEM): the app ships the file.
    std::string authorities = "romfs:/data/ca-bundle.pem";
    // The connections a console keeps open between requests, about 40 KB each:
    // more for an app that reads a file over several at once (Platform::lane).
    std::size_t kept_connections = 2;
};
void                     set_up(Setup setup);
std::vector<std::string> scopes();
services::Set            offers();   // Setup::services
services::Extras         extras();   // Setup::extras

// The language of the app's strings ("fr-CA"), told to every server from then
// on: some of what they write is in it. Given by server_messages_flow, which
// follows the preference. From any thread.
void set_language(const std::string& locale);

// The servers that answer on the console's network. Blocking, off the UI
// thread; `why` when the network could not be asked.
std::vector<Found> find_servers(std::string* why);

class Platform
{
  public:
    Platform();
    Platform(const Platform&)            = delete;
    Platform& operator=(const Platform&) = delete;

    Env&                      env() { return *env_; }
    lantern::CredentialStore& store() { return sim_store_ ? *sim_store_ : store_; }
    // Why the transport could not be made ("" when it was).
    const std::string& problem() const { return problem_; }

    // For one more request at the same time: a transport of its own with the
    // trust it applies (still to be set), or neither when env()'s transport
    // serves several threads at once, each request on a connection of its own
    // (mbedTLS's). Not `ok` when it could not be made. From any thread.
    struct Lane
    {
        bool                                  ok = false;
        std::unique_ptr<lantern::ServerTrust> trust;
        std::unique_ptr<lantern::Transport>   transport;
    };
    Lane lane();
    // The connections kept open between requests are closed: after a cut (the
    // console slept, the network changed) they may be dead too. From any thread.
    void close_idle();

  private:
    lantern::ServerTrust               trust_;
    SystemRandom                       random_;
    SystemClock                        clock_;
    FileCredentialStore                store_;
    std::unique_ptr<lantern::CredentialStore> sim_store_;
    std::string                        ca_;   // the Switch's authorities (PEM)
    std::unique_ptr<lantern::Transport> transport_;
    std::unique_ptr<Env>               env_;
    std::string                        problem_;
};

// A Platform of its own for one attempt or one call.
struct SignInWorld;
SignInWorld make_world();

// "<app>/<version>", as the client names itself to servers.
std::string user_agent();

}   // namespace lantern_kit
