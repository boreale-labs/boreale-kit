// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/sign_in_attempt.hpp"
#include "lantern_kit/maintenance.hpp"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/telemetry_words.hpp"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include <lantern/tls.hpp>

#include "util/clear_link.hpp"
#include "util/klog.hpp"

namespace lantern_kit
{
namespace
{
using sign_in::Outcome;

struct Attempt
{
    SignInWorld world;
    Pairing     pairing;
    uint32_t    interval = 5;
    MemoryStore got;   // the credentials, until they are kept
    Server      server;
    bool        companion = false;   // to be entered in servers.json
    std::optional<SignIn::Agreed> agreed;   // what was answered before the code
    std::optional<SignIn::Pledge> pledge;   // the same for the services
};

// The addresses to try, the first that answers wins: this network's before
// the Internet's unless the server is set to one of them.
std::vector<std::pair<std::string, bool>> candidates(const Server& s)
{
    std::vector<std::pair<std::string, bool>> out;
    const auto ok  = [](const std::string& url) { return url.starts_with("https://") || clear_link::allowed(url); };
    const auto lan = [&] { if (ok(s.lan_url)) out.emplace_back(s.lan_url, true); };
    const auto wan = [&] { if (ok(s.wan_url)) out.emplace_back(s.wan_url, false); };
    switch (s.connection) {
        case Connection::Lan: lan(); if (out.empty()) wan(); break;
        case Connection::Wan: wan(); if (out.empty()) lan(); break;
        default: lan(); wan(); break;
    }
    return out;
}

std::string short_key(const lantern::Digest& key)
{
    const auto text = lantern::short_form(key);
    return { text.data(), text.size() };
}

// What an SDK error means for the screen; `trust` is the attempt's.
sign_in::Reply reply_of(const lantern::Error& e, const lantern::ServerTrust& trust)
{
    sign_in::Reply r;
    r.detail = plain(e);
    // Told apart by the screen, which says it in the person's language (lantern_sign_in_flow).
    if (e.effective_code() == lantern::Code::https_required) r.detail = sign_in::HTTPS_REQUIRED;
    if (e.category() == lantern::Category::refused) {
        r.outcome = Outcome::INSECURE;
        if (trust.pinned() && trust.seen() && *trust.pinned() != *trust.seen()) {
            r.outcome   = Outcome::KEY_CHANGED;
            r.known_key = short_key(*trust.pinned());
            r.seen_key  = short_key(*trust.seen());
            r.detail.clear();
        }
    } else if (page_not_https(e)) {
        r.outcome = Outcome::INSECURE_PAGE;
        r.detail.clear();   // the screen says it in the person's language
    } else if (maintenance::in_maintenance(e)) {
        r.outcome = Outcome::MAINTENANCE;
        r.detail  = std::string(e.detail());
    } else if (no_answer(e)) {
        r.outcome = Outcome::UNREACHABLE;
    } else if (e.effective_code() == lantern::Code::gone) {
        r.outcome = Outcome::GONE;
        r.detail.clear();
    } else if (e.effective_code() == lantern::Code::slow_down) {
        r.outcome = Outcome::SLOW_DOWN;
        r.wait    = (int)e.retry_after();
    }
    return r;
}

sign_in::Reply ask(Attempt& a)
{
    // The SDK makes `wait` longer on a 429, and says nothing else of it.
    a.pairing.pairing.wait = a.interval;
    const auto     paired = poll_pairing(a.pairing, a.got);
    sign_in::Reply r;
    // Where it stands by the server's word, when it gives one (SPEC.md § 5.2).
    const lantern::PairingStanding& standing = a.pairing.pairing.standing;
    if (!paired) {
        r = reply_of(paired.error(), a.world.env->trust);
        if (r.outcome == Outcome::GONE && standing.state == lantern::PairingStage::refused) r.outcome = Outcome::DENIED;
        else if (r.outcome == Outcome::GONE && standing.state == lantern::PairingStage::expired) r.outcome = Outcome::EXPIRED;
        return r;
    }
    if (*paired) {
        r.outcome = Outcome::APPROVED;
    } else if (standing.state == lantern::PairingStage::expired) {
        r.outcome = Outcome::EXPIRED;   // by this console's own count: the server is not asked again
    } else if (standing.state == lantern::PairingStage::refused) {
        r.outcome = Outcome::DENIED;
    } else if (a.pairing.pairing.wait > a.interval) {
        r.outcome = Outcome::SLOW_DOWN;
        r.wait    = (int)a.pairing.pairing.wait;
    } else {
        r.outcome = Outcome::PENDING;
    }
    if (r.outcome == Outcome::PENDING || r.outcome == Outcome::SLOW_DOWN) {
        r.seen = standing.state == lantern::PairingStage::seen;
        // Only a server that says the time left is believed over this console's count.
        if (standing.left) r.left = (int)a.pairing.pairing.left().value_or(*standing.left);
    }
    return r;
}

// What of the accepted services the server requires: nothing where it requires none.
std::optional<SignIn::Pledge> pledge_of(Pairing& p, const Env& env, services::Set accepted)
{
    lantern::Services offered;
    if (env.offers.has(services::Service::BACKUPS)) offered.insert(lantern::Service::app_backups);
    if (env.offers.has(services::Service::SAVES)) offered.insert(lantern::Service::saves);
    const auto plan = p.client->plan_services(offered);
    if (!plan || !plan->screen) return std::nullopt;
    services::Set required;
    if (plan->screen->required.contains(lantern::Service::app_backups)) required.add(services::Service::BACKUPS);
    if (plan->screen->required.contains(lantern::Service::saves)) required.add(services::Service::SAVES);
    return SignIn::Pledge{ accepted, required };
}

// Both files or none: the credentials, then the uid (and the name, when none
// was given) of the server's entry.
bool keep(Attempt& a, std::optional<SignIn::Replaced>* replaced, std::optional<SignIn::Agreed>* agreed,
          std::optional<SignIn::Pledge>* pledge, std::string* why)
{
    if (!a.got.held) {
        *why = "no token to keep";
        return false;
    }
    lantern::CredentialStore& store = *a.world.store;
    const std::string&        uid = a.pairing.uid;
    const auto                before = store.load(uid, {});
    if (const auto stored = store.store(uid, *a.got.held); !stored) {
        *why = plain(stored.error());
        klog::warn("pairing", "credentials not kept: {}", *why);
        return false;
    }
    std::vector<Server> all = load_servers();
    // The person may have signed in to it meanwhile: not listed twice.
    if (a.companion && std::ranges::none_of(all, [&](const Server& s) { return s.uid == uid; })) all.push_back(a.server);
    for (Server& s : all)
        if (s.id == a.server.id) {
            s.uid = uid;
            s.asked = a.world.env->scopes;
            if (s.name.empty()) s.name = a.pairing.name;
        }
    if (!save_servers(all, why)) {
        klog::error("pairing", "servers.json not saved after signing in: {}", *why);
        if (before && *before) (void)store.store(uid, **before);
        else (void)store.erase(uid);
        return false;
    }
    if (before && *before && (*before)->token != a.got.held->token) replaced->emplace(uid, **before);
    *agreed = std::move(a.agreed);
    *pledge = a.pledge;
    klog::info("pairing", "signed in, uid kept in servers.json, an access replaced: {}", replaced->has_value());
    return true;
}
}   // namespace

std::optional<SignIn::Replaced> SignIn::take_replaced() { return std::exchange(*replaced_, std::nullopt); }
std::optional<SignIn::Agreed> SignIn::take_agreed() { return std::exchange(*agreed_, std::nullopt); }
std::optional<SignIn::Pledge> SignIn::take_pledge() { return std::exchange(*pledge_, std::nullopt); }

sign_in::Started SignIn::start(const sign_in::Request& request)
{
    sign_in::Started out;
    auto             addresses = candidates(server_);
    if (companion_ && !companion_->urls.empty() && addresses.size() > 1 && addresses[1].first == std::string_view(companion_->urls.front())) std::swap(addresses[0], addresses[1]);
    const bool       invited = !request.invitation.empty();
    klog::info("pairing", "sign-in: {} address(es) to try, invitation {}", addresses.size(), invited);
    if (addresses.empty()) {
        out.reply.outcome = Outcome::INSECURE;
        return out;
    }
    auto a = std::make_shared<Attempt>();
    a->server    = server_;
    a->companion = companion_.has_value();

    bool failed = false;
    for (const auto& [url, on_lan] : addresses) {
        a->world = make_world_();   // its trust and connection: this address' alone
        if (!a->world.problem.empty()) {
            klog::warn("pairing", "sign-in: no transport: {}", a->world.problem);
            out.reply = {};
            out.reply.detail = a->world.problem;
            return out;
        }
        PairingAsk ask_for{ request.device, request.invitation, std::nullopt, companion_ };
        ask_for.reads = sections_of(reads_);
        if (request.agreed) ask_for.answer = choices_of(*request.agreed);
        ask_for.services = request.services;
        ask_for.store = &*a->world.store;
        if (companion_) ask_for.key = companion_->spki;
        if (!server_.uid.empty())
            if (const auto kept = a->world.store->load(server_.uid, {}); kept && *kept) ask_for.key = (*kept)->spki;
        if (!ask_for.key && invited && on_lan) {
            const std::lock_guard hold(lock_);
            if (const auto it = shown_.find(url); it != shown_.end()) ask_for.key = it->second;
        }
        const char* way = on_lan ? "LAN" : "Internet";
        auto        p = begin_pairing(url, on_lan, ask_for, *a->world.env);
        if (p && p->older) {
            out.reply = {};
            out.reply.outcome = Outcome::OUTDATED;
            return out;
        }
        if (p && (p->ask_first || p->ask_services)) {
            // Nothing was sent: the screen asks, and the next attempt carries the answer.
            klog::info("pairing", "sign-in: the server at the {} address asks for an agreement before a code", way);
            out.reply = {};
            out.reply.outcome = Outcome::AGREEMENT;
            out.terms    = p->ask_first ? terms_of(*p->ask_first) : sharing::State{};
            out.services = p->ask_services.value_or(services::Ask{});
            return out;
        }
        if (p) {
            klog::debug("pairing", "sign-in: code given by the {} address", way);
            if (request.agreed)
                if (const auto plan = p->client->plan_pairing(ask_for.reads); plan && plan->screen)
                    a->agreed = Agreed{ terms_of(*plan->screen), *request.agreed };
            if (request.services) a->pledge = pledge_of(*p, *a->world.env, *request.services);
            a->pairing = std::move(*p);
            a->interval = a->pairing.pairing.wait;
            if (a->pairing.pairing.spki) {
                const std::lock_guard hold(lock_);
                shown_.insert_or_assign(url, *a->pairing.pairing.spki);
            }
            out.reply = {};
            out.reply.outcome = Outcome::PENDING;
            out.offer = { .code = a->pairing.code, .address = a->pairing.verify, .qr = a->pairing.verify_complete,
                          .fingerprint = a->pairing.fingerprint, .interval = (int)a->interval,
                          .expires_in = (int)std::min<uint64_t>(a->pairing.pairing.code.expires, 3600),
                          .plain = clear_link::is_plain(url) };
            out.ask  = [a]() { return ask(*a); };
            out.keep = [a, replaced = replaced_, agreed = agreed_, pledge = pledge_](std::string* why) {
                return keep(*a, replaced.get(), agreed.get(), pledge.get(), why);
            };
            return out;
        }
        sign_in::Reply reply = reply_of(p.error(), a->world.env->trust);
        klog::warn("pairing", "sign-in: the {} address failed: {}", way, plain(p.error()));
        // The first failure that says more than "no answer" is the one told.
        const bool answered = p.error().status() != 0 && reply.outcome != Outcome::UNREACHABLE;
        if (!failed || out.reply.outcome == Outcome::UNREACHABLE) out.reply = std::move(reply);
        failed = true;
        if (answered) break;   // the server's own word: its other address says the same
        if (companion_ && p.error().category() == lantern::Category::refused) break;   // not the one named: it stops there (L-26.3-6)
    }
    // Nothing to wait for yet: the person tries again, `wait` seconds later.
    if (out.reply.outcome == Outcome::SLOW_DOWN) out.reply.outcome = Outcome::FAILED;
    return out;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
