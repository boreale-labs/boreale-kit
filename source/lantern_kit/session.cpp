// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/session.hpp"

#include <mutex>
#include <set>
#include <lantern/companions.hpp>

#include "lantern_kit/line.hpp"
#include "lantern_kit/maintenance.hpp"

#include <aurore/cadran/util/safe_text.hpp>

#include "util/date.hpp"
#include "util/clear_link.hpp"
#include "util/klog.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <vector>

namespace lantern_kit
{
namespace
{
long long ms_since(std::chrono::steady_clock::time_point t0)
{
    return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}

std::string without_slash(std::string u)
{
    while (!u.empty() && u.back() == '/') u.pop_back();
    return u;
}

// `uid`: the server's, whose maintenance and line its clients share; "" when it is not known yet.
lantern::ClientConfig config_of(const Env& env, const std::string& origin, const std::string& uid)
{
    lantern::ClientConfig c;
    c.origin          = origin;
    // Plain HTTP only where the person accepted it (§ 2.6); the SDK then checks every address connected to.
    c.plain_http      = clear_link::allowed(origin);
    c.user_agent      = env.user_agent;
    c.platform        = env.platform;
    c.accept_language = env.language;
    c.random          = &env.random;
    c.clock           = &env.clock;
    c.trust           = &env.trust;
    c.maintenance     = maintenance::shared(uid);
    c.line            = line::shared(uid);   // alone, it tells the others that their turn came
    return c;
}

// The trust for a server of this uid: the key it pinned, else the
// authorities' word.
void prepare_trust(Env& env, const std::string& uid, lantern::CredentialStore& store)
{
    env.trust.require_ca();
    if (uid.empty()) {
        klog::verbose("lantern", "trust: no uid, authorities only");
        return;
    }
    const auto kept = store.load(uid, {});
    if (kept && *kept && (*kept)->spki) {
        env.trust.pin(*(*kept)->spki);
        klog::verbose("lantern", "trust: key pinned from the credential store");
    } else {
        klog::verbose("lantern", "trust: no pinned key, authorities only");
    }
}
}   // namespace

std::string accept_language(std::string_view locale)
{
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    if (locale.size() < 2 || locale.size() > 35 || !letter(locale[0]) || !letter(locale[1])) return "";
    if (!std::ranges::all_of(locale, [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '-'; })) return "";
    std::string            out(locale);
    const std::string_view language = locale.substr(0, locale.find('-'));
    if (language != locale) out += ", " + std::string(language) + ";q=0.9";
    if (language != "en") out += ", en;q=0.5";
    return out;
}

bool session_closed(const lantern::Error& e)
{
    const lantern::Code code = e.effective_code();
    return e.status() == 401 && code != lantern::Code::signature_expired && code != lantern::Code::signature_replayed;
}

bool suspended(const lantern::Error& e) { return e.effective_code() == lantern::Code::account_frozen; }

bool no_answer(const lantern::Error& e)
{
    if (maintenance::in_maintenance(e)) return false;
    return e.category() == lantern::Category::transport || (e.status() >= 502 && e.status() <= 504);
}

bool page_not_https(const lantern::Error& e)
{
    return e.reason() == lantern::Reason::insecure_verify;
}

std::string describe(const lantern::Error& e)
{
    return session_closed(e) ? "the server closed this console's session: sign in again" : plain(e);
}

std::string plain(const lantern::Error& e)
{
    if (maintenance::in_maintenance(e)) return "maintenance: " + (e.detail().empty() ? "the server is in maintenance" : safe_text::clean(std::string(e.detail()), 200, false));
    const std::string_view cat = lantern::category_name(e.category());
    std::string            out(cat);
    if (!e.detail().empty()) out += ": " + std::string(e.detail());
    else if (e.status() != 0) out += ": HTTP " + std::to_string(e.status());
    return out;
}

std::string choose(const Server& server, Env& env, lantern::CredentialStore& store)
{
    const Endpoints e{server.lan_url, server.wan_url, server.connection};
    const auto               t0 = std::chrono::steady_clock::now();
    klog::debug("lantern", "choose endpoint: lan={} wan={} mode={}", !server.lan_url.empty(), !server.wan_url.empty(),
                (int)server.connection);
    std::string chosen = without_slash(choose_endpoint(e, [&](const std::string& url) {
        const auto  p0  = std::chrono::steady_clock::now();
        const char* way = url == server.lan_url ? "lan" : "wan";
        prepare_trust(env, server.uid, store);
        auto client = lantern::Client::create(env.transport, config_of(env, without_slash(url), server.uid));
        if (!client) {
            klog::debug("lantern", "probe {}: no client ({})", way, describe(client.error()));
            return false;
        }
        const auto shake = client->handshake();
        klog::debug("lantern", "probe {}: handshake {} in {} ms", way, shake.has_value() ? "answered" : "failed",
                    ms_since(p0));
        return shake.has_value();
    }));
    klog::debug("lantern", "choose endpoint: {} in {} ms", chosen.empty() ? "none" : "picked", ms_since(t0));
    return chosen;
}

namespace
{
// What the handshake of a suspended access says of it; nothing from a server of before.
suspension::Notice notice_of(const lantern::Client& client, const lantern::Handshake& hs)
{
    suspension::Notice n;
    if (!hs.account.suspension) return n;
    const auto& said = *hs.account.suspension;
    n.reason         = safe_text::clean(std::string(std::string_view(said.reason)), suspension::REASON_BYTES, true);
    if (!date::iso_seconds(std::string(std::string_view(said.until)), &n.until)) n.until = 0;
    n.messages = client.offers(lantern::Family::messages) > 0;
    return n;
}

// Credentials kept before their origin was: it is added, so that the device key can be sent to this server
// again (L-5.4-18). Goes once no lantern.json without `origin` is left to read (workbench plans/lantern/suivi.md).
void keep_origin(lantern::CredentialStore& store, const std::string& uid, const std::string& endpoint)
{
    auto kept = store.load(uid, {});
    if (!kept || !*kept || !(*kept)->key || !(*kept)->origin.empty()) return;
    (*kept)->origin.assign(endpoint);
    if (const auto stored = store.store(uid, **kept); !stored) klog::warn("lantern", "credentials: origin not kept: {}", plain(stored.error()));
}
}   // namespace

Status sign_in(lantern::Client& client, lantern::CredentialStore& store, std::string* why, bool* frozen,
               suspension::Notice* said)
{
    const auto signed_in = client.sign_in(store);
    if (!signed_in) {
        *why = describe(signed_in.error());
        return Status::Failed;
    }
    if (!*signed_in) {
        *why = "this console is not signed in to the server";
        return Status::NotPaired;
    }
    // What a server offers depends on who asks (SPEC.md § 4.2): a private one
    // offers nothing before the token, so its handshake is read again with it.
    const auto mine = client.handshake();
    if (!mine) {
        *why = describe(mine.error());
        if (frozen && suspended(mine.error())) *frozen = true;
        return session_closed(mine.error()) ? Status::Closed : Status::Failed;
    }
    maintenance::note(client);
    if (!*mine) {
        *why = "the server speaks a newer version of Lantern than this one reads";
        return Status::Failed;
    }
    if ((**mine).account.state == "frozen") {
        *why = "the server suspended this console's access";
        if (frozen) *frozen = true;
        if (said) *said = notice_of(client, **mine);
        return Status::Failed;
    }
    return Status::Ok;
}

Connected reach(const Server& server, Env& env, lantern::CredentialStore& store)
{
    Connected c;
    const auto t0 = std::chrono::steady_clock::now();
    klog::debug("lantern", "connect: uid {}", server.uid.empty() ? "unknown" : "known");
    c.endpoint = choose(server, env, store);
    const bool plain_endpoint = clear_link::is_plain(c.endpoint);
    if (!c.endpoint.starts_with("https://") && !clear_link::allowed(c.endpoint)) {
        c.why = plain_endpoint ? "no agreement to reach this server without encryption" : "the server has no https:// address";
        klog::warn("lantern", "connect: {}", c.why);
        return c;
    }
    c.on_lan = !server.lan_url.empty() && c.endpoint == without_slash(server.lan_url);

    prepare_trust(env, server.uid, store);
    auto created = lantern::Client::create(env.transport, config_of(env, c.endpoint, server.uid));
    if (!created) {
        c.why = describe(created.error());
        klog::warn("lantern", "connect: client not created: {}", c.why);
        return c;
    }
    c.client.emplace(std::move(*created));
    auto shake = c.client->handshake();
    // A saved address that does not answer: the server of this uid asked for on the network, before
    // anything secret is sent (the handshake and its key come first, as ever).
    // Never for a server without encryption: the network answers for no address the person did not type.
    if (!shake && !server.uid.empty() && !plain_endpoint && env.relocate) {
        const std::string moved = without_slash(env.relocate(server.uid));
        klog::debug("lantern", "connect: saved address silent, relocated on the network: {}",
                    moved.empty() ? "not found" : "found");
        if (moved.starts_with("https://") && moved != c.endpoint) {
            auto again = lantern::Client::create(env.transport, config_of(env, moved, server.uid));
            if (again) {
                auto answer = again->handshake();
                if (answer && *answer) {
                    c.client.emplace(std::move(*again));
                    c.endpoint = moved;
                    c.on_lan   = true;
                    shake      = std::move(answer);
                }
            }
        }
    }
    if (!shake) {
        c.why    = describe(shake.error());
        c.silent = no_answer(shake.error());
        // It says so itself, or it said that it would be in one now.
        c.closed = maintenance::in_maintenance(shake.error()) || (c.silent && maintenance::closed(server.uid));
        if (c.closed) {
            if (c.silent) c.why = "maintenance: no answer, during a maintenance the server had said";
            c.silent = false;
            klog::info("lantern", "connect: {} ({} ms)", c.why, ms_since(t0));
        } else klog::warn("lantern", "connect: handshake failed: {} ({} ms)", c.why, ms_since(t0));
        // A server of this network with a certificate of its own, never signed
        // in to: signing in is what shows its key and keeps it.
        if (server.uid.empty() && c.on_lan && shake.error().category() == lantern::Category::refused)
            c.status = Status::NotPaired;
        c.client.reset();
        return c;
    }
    if (!*shake) {
        c.why = "the server speaks a newer version of Lantern than this one reads";
        klog::warn("lantern", "connect: {}", c.why);
        c.client.reset();
        return c;
    }
    c.name = safe_text::clean(std::string((**shake).name), 128, false);
    c.uid  = std::string((**shake).uid);
    if (!server.uid.empty() && c.uid != server.uid) {
        c.why = "this is another server than the one that was paired";
        klog::warn("lantern", "connect: {}", c.why);
        c.client.reset();
        return c;
    }
    klog::verbose("lantern", "connect: handshake lan={} in {} ms", c.on_lan, ms_since(t0));
    c.status = Status::Ok;
    return c;
}

namespace
{
std::mutex            away_lock;
std::set<std::string> away_uids;
std::set<std::string> service_away_uids;
thread_local int      agreement_calls = 0;
}   // namespace

void stay_away(const std::string& uid, bool away)
{
    const std::lock_guard hold(away_lock);
    const bool            changed = away ? away_uids.insert(uid).second : away_uids.erase(uid) > 0;
    if (changed) klog::info("lantern", "{}", away ? "a server is called no more: what it requires was refused" : "a server is called again: what it requires is agreed to");
}

bool stays_away(const std::string& uid)
{
    const std::lock_guard hold(away_lock);
    return !uid.empty() && (away_uids.contains(uid) || service_away_uids.contains(uid));
}

void stay_away_for_service(const std::string& uid, bool away)
{
    if (uid.empty()) return;
    const std::lock_guard hold(away_lock);
    const bool            changed = away ? service_away_uids.insert(uid).second : service_away_uids.erase(uid) > 0;
    if (changed) klog::info("lantern", "{}", away ? "a server is called no more: a service it requires was turned off" : "a server's required service is on again");
}

bool away_for_service(const std::string& uid)
{
    const std::lock_guard hold(away_lock);
    return service_away_uids.contains(uid);
}

AgreementCalls::AgreementCalls() { agreement_calls++; }
AgreementCalls::~AgreementCalls() { agreement_calls--; }

Connected connect(const Server& server, Env& env, lantern::CredentialStore& store)
{
    if (!agreement_calls && stays_away(server.uid)) {
        klog::debug("lantern", "connect: not called, what this server requires was refused");
        Connected c;
        c.away = true;
        c.why  = away_for_service(server.uid) ? "a service this server requires was turned off" : "what this server requires was refused";
        return c;
    }
    const auto t0 = std::chrono::steady_clock::now();
    Connected  c = reach(server, env, store);
    if (c.status != Status::Ok) return c;
    c.status = sign_in(*c.client, store, &c.why, &c.suspended, &c.suspension);
    if (c.status == Status::Ok || c.suspended) keep_origin(store, c.uid, c.endpoint);
    if (c.status != Status::Ok) {
        klog::warn("lantern", "connect: not signed in: {}", c.why);
        if (!c.suspension.messages) c.client.reset();
        return c;
    }
    const lantern::Handshake& hs = *c.client->server();
    if (hs.peers) {
        if (const auto key = lantern::grant_key_of(hs)) {
            char hex[3];
            for (uint8_t b : *key) {
                std::snprintf(hex, sizeof hex, "%02x", b);
                c.grant_key += hex;
            }
        }
    }
    klog::info("lantern", "connected ({}) in {} ms", c.on_lan ? "lan" : "wan", ms_since(t0));
    klog::debug("lantern", "connect: grant key {}", c.grant_key.empty() ? "none" : "held");
    return c;
}

SignedOut sign_out(const Server& server, Env& env, lantern::CredentialStore& store, std::string* why)
{
    Connected c = reach(server, env, store);
    bool      everywhere = false;
    if (c.status == Status::Ok) {
        // The token, even of a suspended account: the handshake is not asked
        // again with it.
        if (const auto loaded = c.client->sign_in(store); !loaded) klog::warn("lantern", "sign-out: {}", plain(loaded.error()));
        const auto done = c.client->sign_out(&store);
        if (!done) {
            *why = plain(done.error());
            klog::error("lantern", "sign-out: the access is still kept here: {}", *why);
            return SignedOut::Failed;
        }
        everywhere = *done;
        if (!everywhere) *why = "the server did not withdraw the access";
        if (!everywhere && maintenance::closed(server.uid)) {
            klog::info("lantern", "signed out here, the server is in maintenance: to be told later");
            return SignedOut::Later;
        }
    } else {
        *why = c.why;
        if (const auto erased = store.erase(server.uid); !erased) {
            *why = plain(erased.error());
            klog::error("lantern", "sign-out: the access is still kept here: {}", *why);
            return SignedOut::Failed;
        }
        if (c.closed) {
            klog::info("lantern", "signed out here, the server is in maintenance: to be told later");
            return SignedOut::Later;
        }
    }
    if (everywhere) klog::info("lantern", "signed out, the server withdrew the access");
    else klog::warn("lantern", "signed out here only: {}", *why);
    return everywhere ? SignedOut::Everywhere : SignedOut::HereOnly;
}

namespace
{
lantern::Services services_of(services::Set set)
{
    lantern::Services out;
    if (set.has(services::Service::BACKUPS)) out.insert(lantern::Service::app_backups);
    if (set.has(services::Service::SAVES)) out.insert(lantern::Service::saves);
    return out;
}

services::Set set_of(const lantern::Services& list)
{
    services::Set out;
    if (list.contains(lantern::Service::app_backups)) out.add(services::Service::BACKUPS);
    if (list.contains(lantern::Service::saves)) out.add(services::Service::SAVES);
    return out;
}

services::Ask ask_of(const lantern::ServicesScreen& screen)
{
    return { set_of(screen.required), set_of(screen.proposed), set_of(screen.optional) };
}
}   // namespace

lantern::Result<Pairing> begin_pairing(const std::string& endpoint, bool on_lan, const PairingAsk& ask, Env& env)
{
    // A LAN server vouched for by no authority: its key is taken, shown
    // next to the code and pinned once the code is given (§ 5.3).
    const bool take = !ask.key && on_lan && ask.invitation.empty();
    klog::info("lantern", "pairing: begin ({}, {})", on_lan ? "lan" : "wan",
               ask.key ? "one key accepted" : take ? "key unverified" : "authorities only");
    if (ask.key) env.trust.pin(*ask.key);
    else if (take) env.trust.allow_unverified();
    else env.trust.require_ca();
    auto created = lantern::Client::create(env.transport, config_of(env, without_slash(endpoint), ""));
    if (!created) {
        klog::warn("lantern", "pairing: client not created: {}", plain(created.error()));
        return std::unexpected(created.error());
    }
    Pairing p;
    p.client   = std::make_unique<lantern::Client>(std::move(*created));
    p.endpoint = endpoint;
    p.on_lan   = on_lan;
    const auto shake = p.client->handshake();
    if (!shake) {
        klog::warn("lantern", "pairing: handshake failed: {}", plain(shake.error()));
        return std::unexpected(shake.error());
    }
    if (!*shake) {
        klog::warn("lantern", "pairing: the server speaks a newer version");
        return lantern::fail(lantern::Category::unsupported, "a newer version of Lantern than this one reads");
    }
    p.uid  = std::string((*shake)->uid);
    p.name = safe_text::clean(std::string((*shake)->name), 128, false);
    if (ask.companion && !lantern::may_redeem(*ask.companion, p.uid, env.trust.seen(), !ask.companion->spki)) {
        klog::warn("lantern", "pairing: another server than the one named, nothing sent");
        return lantern::fail(lantern::Category::refused, "another server answers at this address");
    }

    // What the server requires is answered before any code (L-5.10-69): without
    // the person's answer nothing is sent, not even that they were asked.
    const auto plan = p.client->plan_pairing(ask.reads, ask.answer);
    if (!plan) {
        klog::warn("lantern", "pairing: what the server asks for is not understood: {}", plain(plan.error()));
        return std::unexpected(plan.error());
    }
    if (plan->why == lantern::PairingRefusal::older) {
        klog::warn("lantern", "pairing: the server requires a choice this app does not know: no code asked for");
        p.older = true;
        return p;
    }
    // Likewise the services it requires among those this app offers (§ 5.12).
    const lantern::Services offered = services_of(env.offers);
    const auto services_plan        = p.client->plan_services(offered, ask.services ? std::optional(services_of(*ask.services)) : std::nullopt);
    if (!services_plan) {
        klog::warn("lantern", "pairing: the services the server asks for are not understood: {}", plain(services_plan.error()));
        return std::unexpected(services_plan.error());
    }
    if (services_plan->why == lantern::PairingRefusal::older) {
        klog::warn("lantern", "pairing: the server requires a service this app does not know: no code asked for");
        p.older = true;
        return p;
    }
    const bool choices_due  = plan->screen && (!ask.answer || !plan->pair);
    const bool services_due = services_plan->screen && (!ask.services || !services_plan->pair);
    if (choices_due || services_due) {
        klog::info("lantern", "pairing: the server requires {}{}: {}", plan->screen ? "choices" : "", services_plan->screen ? " services" : "",
                   ask.answer || ask.services ? "refused, no code asked for" : "to be answered first");
        p.ask_first = plan->screen;
        if (services_plan->screen) p.ask_services = ask_of(*services_plan->screen);
        return p;
    }
    klog::debug("lantern", "pairing: {}", plan->agreed ? "what is required was agreed to" : "nothing is required");

    // The scope of a required service this app does not offer is not asked for:
    // the server would give no code without an agreement nobody can give here.
    std::vector<std::string_view> scopes;
    const auto*                   asks = p.client->asks();
    for (const std::string& scope : env.scopes) {
        const auto service  = lantern::find_service(scope);
        const bool required = service && asks && asks->services &&
                              std::ranges::any_of(asks->services->required, [&](const auto& word) { return std::string_view(word) == scope; });
        if (required && !offered.contains(*service)) {
            klog::debug("lantern", "pairing: {} is required and not offered here: its right is not asked for", scope);
            continue;
        }
        scopes.push_back(scope);
    }
    // "<app>/<version>": the app beside the console's name in the server's lists.
    lantern::ClientApp app;
    const size_t       slash = env.user_agent.find('/');
    app.name.assign(env.user_agent.substr(0, slash));
    if (slash != std::string::npos) app.version.assign(env.user_agent.substr(slash + 1));
    lantern::PairingOptions opt;
    opt.device = ask.device;
    opt.invitation = ask.invitation;
    opt.scopes = scopes;
    opt.app    = &app;
    opt.agreed = plan->agreed;
    opt.agreed_services = services_plan->agreed_services;
    opt.store  = ask.store;
    auto started = p.client->start_pairing(opt);
    if (!started && agreement_required(started.error())) {
        // What it requires changed since its handshake: its problem says what now.
        klog::info("lantern", "pairing: the server requires more than was agreed to: asked again");
        const auto again_services = p.client->plan_services(offered);
        if (again_services && again_services->why == lantern::PairingRefusal::older) {
            p.older = true;
            return p;
        }
        if (again_services && again_services->screen) p.ask_services = ask_of(*again_services->screen);
        if (const auto again = p.client->plan_pairing(ask.reads); again && again->screen) p.ask_first = again->screen;
        if (p.ask_first || p.ask_services) return p;
        if (const auto again = p.client->plan_pairing(ask.reads); again && again->why == lantern::PairingRefusal::older) {
            p.older = true;
            return p;
        }
    }
    if (!started) {
        klog::warn("lantern", "pairing: start refused: {}", plain(started.error()));
        return std::unexpected(started.error());
    }
    p.pairing         = std::move(*started);
    p.code            = std::string(p.pairing.code.code);
    p.verify          = std::string(p.pairing.code.verify);
    p.verify_complete = std::string(p.pairing.code.verify_complete);
    p.fingerprint     = std::string(p.pairing.fingerprint_view());
    klog::info("lantern", "pairing: code issued for {} right(s), waiting for approval", scopes.size());
    return p;
}

bool agreement_required(const lantern::Error& e) { return e.effective_code() == lantern::Code::agreement_required; }

lantern::Result<bool> poll_pairing(Pairing& p, lantern::CredentialStore& store)
{
    const auto state = p.client->poll_pairing(p.pairing, &store);
    if (!state) {
        klog::warn("lantern", "pairing: poll failed: {}", plain(state.error()));
        return std::unexpected(state.error());
    }
    klog::verbose("lantern", "pairing: poll state {}, standing {}, {} s left", (int)*state, (int)p.pairing.standing.state,
                  (int)p.pairing.left().value_or(0));
    if (*state == lantern::PollState::paired) klog::info("lantern", "pairing: paired");
    return *state == lantern::PollState::paired;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
