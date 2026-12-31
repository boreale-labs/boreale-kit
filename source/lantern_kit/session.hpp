// A Lantern server read from this console: the address chosen (LAN or WAN),
// the key pinned at pairing, the handshake, and signing in to it. What is
// read there is the app's business. The platform gives the transport (libcurl on a PC,
// mbedTLS on the console), its trust, a random source and a clock.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <lantern/lantern.hpp>

#include "lantern_kit/servers.hpp"
#include "util/services.hpp"
#include "util/suspension.hpp"

namespace lantern_kit
{

// What the platform provides; `trust` is the one the transport was made with.
struct Env
{
    lantern::Transport&   transport;
    lantern::ServerTrust& trust;
    lantern::RandomSource& random;
    lantern::Clock&       clock;
    std::string           user_agent;
    std::string           platform = "switch";
    std::string           language;   // Accept-Language, "" for none
    std::vector<std::string> scopes = {};   // the rights asked for when signing in
    // The https:// address a server of this uid answers at on the local network now ("" when none is
    // found): asked when the one saved does not answer (a router gave the server another address).
    // Left empty where nothing can be asked (the simulator, the tests).
    std::function<std::string(const std::string& uid)> relocate = nullptr;
    // The services of § 5.12 this app offers: it has them and asks for their scope.
    services::Set offers = {};
};

// Accept-Language for strings in `locale` ("fr-CA"): it, its language alone, then
// English, for what a server has in neither. "" for what is not a language's code.
std::string accept_language(std::string_view locale);

// Closed: the server no longer takes the token kept here (401: revoked on its
// side, or expired): the person signs in again.
enum class Status { Ok, Failed, NotPaired, Closed };

// Whether this answer says that the token sent is no good any more (§ 5.1), as
// opposed to a request to sign again (a clock or a nonce, § 5.4).
bool session_closed(const lantern::Error& e);
// Whether it is the access that is suspended (a 403 `account_frozen`).
bool suspended(const lantern::Error& e);

// An SDK error, for a person: that the session was closed, else plain().
std::string describe(const lantern::Error& e);
// Whether it is no answer at all: nothing came back, or a proxy says that the
// server behind it is away. Not a server that says it is in maintenance.
bool no_answer(const lantern::Error& e);
// Whether a pairing stopped because the page to approve on is not https: often
// a proxy in front of the server that does not say it speaks https.
bool page_not_https(const lantern::Error& e);
// "category: detail" of it, "maintenance: …" for a server that says it is in one.
std::string plain(const lantern::Error& e);

// The address to use: the one set, or in Auto the LAN one when its
// handshake answers, else the WAN one. "" when there is none.
std::string choose(const Server& server, Env& env, lantern::CredentialStore& store);

// The credentials kept for the server `client` shook hands with, given to it,
// then its handshake read again: what it offers this console. `why` says why
// not: NotPaired when none are kept, Closed when it no longer takes them.
// `frozen`: the access is suspended; `said` then what the server says of it.
Status sign_in(lantern::Client& client, lantern::CredentialStore& store, std::string* why, bool* frozen = nullptr,
               suspension::Notice* said = nullptr);

// A client for `server`, signed in: its address chosen, the key pinned at
// pairing trusted, its handshake read (the uid must be the paired one) and
// this console's token loaded (sign_in()). `status` tells why not.
struct Connected
{
    Status                       status = Status::Failed;
    std::string                  why;
    bool                         silent = false;   // Failed: no answer, rather than one that says no
    bool                         closed = false;   // Failed: the server is in maintenance (lantern_kit/maintenance), nothing is wrong
    std::optional<lantern::Client> client;
    std::string                  endpoint;
    bool                         on_lan = false;
    std::string                  name, uid;
    std::string                  grant_key;   // the handshake's `peers.key` as 64 hex digits, "" when it gives none
    // Failed, and the server was not called: the person refused what it requires
    // of this app (stay_away()). Nothing is wrong; the sharing setting brings it back.
    bool                         away = false;
    // Failed: the server suspended this console's access (its account is frozen, SPEC.md § 4.2).
    // Signing in again changes nothing; it is lifted on the server's side.
    bool                         suspended = false;
    // With `suspended`: why and until when. `client` is then kept when the messages stay open
    // (`suspension.messages`): for them alone, the status stays Failed.
    suspension::Notice           suspension{};
};
Connected connect(const Server& server, Env& env, lantern::CredentialStore& store);
// The same without signing in: Ok once the paired server answered. What
// signing out needs, which a suspended account does too.
Connected reach(const Server& server, Env& env, lantern::CredentialStore& store);

enum class SignedOut
{
    Everywhere,   // no access is left on the server
    HereOnly,     // it could not be told: the access is still listed there
    Later,        // the same, for its maintenance: to be told again afterwards (lantern_kit/leaving)
    Failed,       // the credentials are still in `store`
};
// Asks the server to withdraw this console's access, then erases it from
// `store` whatever the answer; `why` unless Everywhere. servers.json is the
// caller's. Blocks.
SignedOut sign_out(const Server& server, Env& env, lantern::CredentialStore& store, std::string* why);

// A pairing in progress: the code to enter on the server's page, the
// address to open (a QR code carries `verify_complete`), the key it showed
// for a person to compare.
struct Pairing
{
    std::unique_ptr<lantern::Client> client;
    lantern::Pairing                 pairing;
    std::string                      code, verify, verify_complete, fingerprint;
    std::string                      uid, name, endpoint;
    bool                             on_lan = false;
    // No code was asked for, and nothing was sent (SPEC.md § 5.10): the server
    // requires choices, to be shown first and answered (PairingAsk::answer)…
    std::optional<lantern::PairingScreen> ask_first = {};
    // …or it requires one this app does not know: it is to be updated.
    bool                             older = false;
    // With or without `ask_first`: it requires a service this app offers (§ 5.12),
    // to be answered first (PairingAsk::services).
    std::optional<services::Ask>     ask_services = {};
};

struct PairingAsk
{
    std::string device;       // what the server's list calls this console
    std::string invitation;   // § 5.5, or empty. A secret: never logged, and
                              // sent only to a key vouched for or given below
    std::optional<lantern::Digest> key = {};   // the only key accepted: the one kept, or shown before
    // The one another server named (§ 26): the invitation goes to it alone.
    std::optional<lantern::Companion> companion = {};
    // The sections of telemetry this app can read, and what the person accepted
    // on the screen of Pairing::ask_first; nothing before they answered.
    lantern::TelemetrySections              reads = {};
    std::optional<lantern::TelemetryChoices> answer = {};
    // The services the person accepted on the screen of Pairing::ask_services;
    // nothing before they answered.
    std::optional<services::Set> services = {};
    // Where the credentials are kept: the device key held there for this server is sent again, so that pairing
    // again does not lift a suspension (§ 5.11). Null: a new key.
    lantern::CredentialStore* store = nullptr;
};

// Opens a pairing with the server at `endpoint`. Without `key`, a self-signed
// LAN server's key is taken and shown, pinned once paired; not for an
// invitation, which would go to whoever answers.
lantern::Result<Pairing> begin_pairing(const std::string& endpoint, bool on_lan, const PairingAsk& ask, Env& env);
// The person refused what the server of this uid requires of this app, or took
// it back: this app calls it no more (connect() fails with Connected::away),
// until they agree again. Kept by lantern_kit/sharing, in memory here. Any thread.
void stay_away(const std::string& uid, bool away);
bool stays_away(const std::string& uid);
// The same for a required service that was turned off (§ 5.12, L-5.12-12),
// kept by util/services. Either reason keeps the app away. Any thread.
void stay_away_for_service(const std::string& uid, bool away);
bool away_for_service(const std::string& uid);
// While one lives on this thread, connect() goes to such a server all the same:
// for what shows and changes the agreement, which a server answers even then.
struct AgreementCalls
{
    AgreementCalls();
    ~AgreementCalls();
    AgreementCalls(const AgreementCalls&) = delete;
    AgreementCalls& operator=(const AgreementCalls&) = delete;
};

// Whether an answer is the server holding this app to what it requires (a 403
// `agreement_required`): it answers nothing but the handshake, the account and
// the telemetry until the person agrees (sharing_flow::held shows what).
bool agreement_required(const lantern::Error& e);
// One poll: true once paired (the credentials are in `store`).
lantern::Result<bool> poll_pairing(Pairing& p, lantern::CredentialStore& store);

}   // namespace lantern_kit
