// Signing in to a Lantern server (SPEC.md § 5) as the kit's sign-in screen
// asks for it (util/sign_in.hpp): an attempt asks one of the server's
// addresses for a code, or redeems an invitation, then asks until it is
// settled. The token stays in memory until the screen has it kept: sealed in
// lantern.json, with the server's uid in servers.json.
//
// The key a server showed is remembered from one attempt to the next: an
// invitation, a secret, goes to that key alone, the one the person could
// compare. A server signed in to before must show the key kept for it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "lantern_kit/session.hpp"
#include "lantern_kit/servers.hpp"
#include "util/sign_in.hpp"

namespace lantern_kit
{

// What an attempt runs on, its own: an older one may still be asking.
struct SignInWorld
{
    std::shared_ptr<void>     owner;   // holds the two below
    Env*                      env = nullptr;
    lantern::CredentialStore* store = nullptr;
    std::string               problem;   // why there is no transport, "" when there is one
};

class SignIn
{
  public:
    // `server` is in servers.json, but for a companion another one named
    // (lantern_kit/companions): it enters it with its credentials, and only that
    // server gets the invitation, at its addresses in the order given.
    // `reads`: the sections of telemetry this app can read, for a server that
    // requires some before it gives a code (SPEC.md § 5.10).
    SignIn(Server server, std::function<SignInWorld()> make_world, std::optional<lantern::Companion> companion = {},
           sharing::Items reads = {})
        : server_(std::move(server)), make_world_(std::move(make_world)), companion_(std::move(companion)), reads_(reads)
    {
    }

    // Blocking, off the UI thread (SignInActivity::Service::start).
    sign_in::Started start(const sign_in::Request& request);

    // The credentials the ones just kept took the place of, once: the server
    // still lists their access, to be withdrawn. On the UI thread.
    struct Replaced
    {
        std::string          uid;
        lantern::Credentials credentials;
    };
    std::optional<Replaced> take_replaced();

    // What the person accepted before the code of the access just kept, with
    // the screen they answered, once: the app agrees to it with the server
    // (lantern_kit::Sharing::answer) before anything else. On the UI thread.
    struct Agreed
    {
        sharing::State shown;
        sharing::Items yes;
    };
    std::optional<Agreed> take_agreed();

    // The services accepted on that screen (§ 5.12) and those of them the server
    // requires, once, for the access just kept. On the UI thread.
    struct Pledge
    {
        services::Set accepted;
        services::Set required;
    };
    std::optional<Pledge> take_pledge();

  private:
    Server                        server_;
    std::function<SignInWorld()>           make_world_;
    std::optional<lantern::Companion>      companion_;
    sharing::Items                         reads_;
    std::shared_ptr<std::optional<Agreed>> agreed_ = std::make_shared<std::optional<Agreed>>();   // the UI thread's
    std::shared_ptr<std::optional<Pledge>> pledge_ = std::make_shared<std::optional<Pledge>>();   // the UI thread's
    std::mutex                             lock_;
    std::map<std::string, lantern::Digest> shown_;   // by address: the key shown with a code
    std::shared_ptr<std::optional<Replaced>> replaced_ = std::make_shared<std::optional<Replaced>>();   // the UI thread's
};

}   // namespace lantern_kit
