// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/clear_warning.hpp"
#include "action/lantern_sign_in_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <algorithm>
#include <chrono>
#include <ctime>
#include <map>
#include <memory>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "action/companion_flow.hpp"
#include "action/services_flow.hpp"
#include "action/sharing_flow.hpp"
#include "activity/sign_in_activity.hpp"
#include "kit_text.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "lantern_kit/leaving.hpp"
#include "lantern_kit/maintenance.hpp"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/shared_servers.hpp"
#include "lantern_kit/sharing.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "util/clear_link.hpp"
#include "util/klog.hpp"

namespace lantern_sign_in_flow
{
namespace
{
bool s_leaving = false;   // a server is being told of a sign-out (UI thread)
bool s_telling = false;   // tell_due() is at work (UI thread)
std::chrono::steady_clock::time_point s_told;   // and when it last was
constexpr auto TELL_EVERY = std::chrono::minutes(10);
// Kept with its code (sign_in::resumable): what the screen reads once signed in is the attempt's.
std::map<std::string, std::shared_ptr<lantern_kit::SignIn>> s_attempts;   // by server id (UI thread)

int64_t seconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string code_key(const lantern_kit::Server& server) { return "lantern:" + server.id; }

std::string code_mark(const lantern_kit::Server& server)
{
    return server.uid + " " + server.lan_url + " " + server.wan_url + " " + std::to_string((int)server.connection);
}

void withdraw_replaced(lantern_kit::SignIn& attempts, lantern_kit::Server server, const std::function<bool()>& in_use)
{
    auto old = attempts.take_replaced();
    if (!old) return;
    if (in_use && in_use()) {
        klog::info("pairing", "the access replaced is still in use: left on the server");
        return;
    }
    server.uid = old->uid;
    ui::in_background("Old access", [server = std::move(server), credentials = std::move(old->credentials)]() {
        lantern_kit::Platform    platform;
        lantern_kit::MemoryStore store;
        store.held = credentials;
        std::string why;
        (void)lantern_kit::leave(server, platform.env(), store, &why);
    });
}

// Signed in to it again, it is asked again.
void forget_backups(const lantern_kit::Server& server)
{
    services_flow::forget(server.uid);
    std::string why;
    if (lantern_kit::load_choice().server == server.uid && !lantern_kit::save_choice({}, &why))
        klog::warn("pairing", "forget: the yes to its backups is still kept: {}", why);
}

// Another app signed out of it, or signed in again.
void forget_agreed(const std::string& uid)
{
    lantern_kit::Server server;
    server.uid = uid;
    forget_backups(server);
    lantern_kit::Sharing::forget(uid);
    if (!lantern_kit::has_access(uid)) lantern_kit::Sharing::erased(uid);
}
}   // namespace

std::vector<std::pair<std::string, std::string>> share_servers()
{
    lantern_kit::Shared      shared = lantern_kit::share_servers();
    std::vector<std::string> gone = lantern_kit::stale_accesses();
    gone.insert(gone.end(), shared.replaced.begin(), shared.replaced.end());
    for (const std::string& uid : gone)
        forget_agreed(uid);
    if (!gone.empty()) klog::info("pairing", "{} access(es) changed by another app: what was agreed to is asked again", gone.size());
    services_flow::restore();
    return std::move(shared.renamed);
}

std::string removal_note()
{
    return kit_text::str("server/remove_everywhere");
}

void start(const lantern_kit::Server& server, std::function<void(bool)> done, std::function<bool()> in_use)
{
    if (ui::refuse_read_only()) {
        klog::debug("pairing", "start: refused, read-only mode");
        if (done) done(false);
        return;
    }
    if (s_leaving) {
        klog::info("pairing", "start: refused, still signing out");
        ui::notify(kit_text::str("account/signing_out"));
        if (done) done(false);
        return;
    }
    // Without encryption and not accepted (any more): asked before anything is sent.
    if (const std::string plain = lantern_kit::plain_url(server); !plain.empty() && !clear_link::allowed(plain)) {
        clear_warning::server(plain, [server, done = std::move(done), in_use = std::move(in_use)](bool keep) {
            if (keep) (void)lantern_kit::keep_clear(server.id);
            const auto  all = lantern_kit::load_servers();
            const auto* now = lantern_kit::find_server(all, server.id);
            start(now ? *now : server, done, in_use);
        });
        return;
    }
    klog::info("pairing", "sign-in asked (connection mode {}, lan={}, wan={})", (int)server.connection,
               !server.lan_url.empty(), !server.wan_url.empty());
    // What a server may require before its code is asked on this app's behalf.
    const sharing_flow::App* app = sharing_flow::app();
    if (!app) klog::debug("pairing", "no sharing_flow::set_app(): a server that requires a section finds none read here");
    const std::string key = code_key(server), mark = code_mark(server);
    auto&             slot = s_attempts[server.id];
    if (!slot || !sign_in::keeps_code(key, mark, seconds()))
        slot = std::make_shared<lantern_kit::SignIn>(server, lantern_kit::make_world, std::nullopt, app ? app->reads : sharing::Items{});
    const std::shared_ptr<lantern_kit::SignIn> attempts = slot;

    SignInActivity::Service service;
    service.server     = server.name;
    service.address    = text::short_url(server.lan_url.empty() || server.connection == lantern_kit::Connection::Wan
                                             ? (server.wan_url.empty() ? server.lan_url : server.wan_url)
                                             : server.lan_url);
    service.device     = lantern_kit::load_device_name();
    service.invitation = true;   // every server that pairs takes one (SPEC.md § 5.5)
    if (app) service.allowed = app->allowed;
    service.rename     = [](const std::string& name) {
        std::string why;
        if (!lantern_kit::save_device_name(name, &why)) ui::error(kit_text::str("signin/name_not_kept"), why);
    };
    service.start = [start = sign_in::resumable(key, mark, [attempts](const sign_in::Request& r) { return attempts->start(r); }, seconds)](
                        const sign_in::Request& request) {
        sign_in::Started started = start(request);
        if (started.reply.outcome == sign_in::Outcome::FAILED && started.reply.wait > 0)
            started.reply.detail = kit_text::str("signin/too_many", started.reply.wait);
        if (started.reply.detail == sign_in::HTTPS_REQUIRED) started.reply.detail = kit_text::str("clear/https_required");
        return started;
    };
    // A yes to the backups given here moves them from where they go now.
    if (const std::string at = lantern_kit::load_choice().server; !at.empty() && at != server.uid)
        for (const lantern_kit::Server& other : lantern_kit::load_servers())
            if (other.uid == at) service.backups_elsewhere = other.name.empty() ? text::short_url(other.wan_url.empty() ? other.lan_url : other.wan_url) : other.name;
    service.done = [done, attempts, server, in_use = std::move(in_use)](bool signed_in) {
        klog::info("pairing", "sign-in screen closed: {}", signed_in ? "signed in" : "not signed in");
        if (signed_in) {
            // Another access: what was agreed to share went with the old one.
            lantern_kit::Sharing::forget(server.uid);
            services_flow::forget(server.uid);
            (void)lantern_kit::stale_accesses();   // what is agreed from now on is for this access
            withdraw_replaced(*attempts, server, in_use);
            const auto all = lantern_kit::load_servers();
            const auto* now = lantern_kit::find_server(all, server.id);
            if (now) companion_flow::signed_in(*now);
            if (const auto pledge = attempts->take_pledge(); pledge && now)
                services_flow::agreed_at_pairing(*now, pledge->accepted, pledge->required);
            // What the server required before its code: agreed to with it at once, and
            // the first document sent, before the app goes on (it would be held otherwise).
            const sharing_flow::App* mine = sharing_flow::app();
            if (auto agreed = attempts->take_agreed(); agreed && now && mine) {
                klog::info("pairing", "agreeing with the server to what was accepted before its code");
                lantern_kit::Sharing::forget(now->uid);
                sharing_flow::agreed_before(now->uid, agreed->shown, agreed->yes);
                sharing_flow::ask(*now, *mine, [done]() {
                    if (done) done(true);
                });
                return;
            }
        }
        if (done) done(signed_in);
    };
    if (!SignInActivity::show(std::move(service)) && done) done(false);
}

void forget(const lantern_kit::Server& server)
{
    if (server.uid.empty()) {
        klog::debug("pairing", "forget: server was not paired, nothing to do");
        return;
    }
    klog::info("pairing", "forgetting a server");
    sign_in::forget_code(code_key(server));
    s_attempts.erase(server.id);
    std::string why;
    forget_backups(server);
    lantern_kit::FileCredentialStore store;
    (void)store.erase(server.uid);
    lantern_kit::Sharing::forget(server.uid);
    std::vector<lantern_kit::Server> all = lantern_kit::load_servers();
    for (lantern_kit::Server& s : all)
        if (s.id == server.id) {
            s.uid.clear();
            s.named_by.clear();
            s.asked.clear();
        }
    const bool saved = lantern_kit::save_servers(all, &why);
    if (saved) klog::debug("pairing", "forget: credential erased, servers.json saved");
    else klog::error("pairing", "forget: credential erased, servers.json not saved: {}", why);
}

void leave(const lantern_kit::Server& server, std::function<void(bool)> done)
{
    if (s_leaving) return ui::notify(kit_text::str("account/signing_out"));
    if (server.uid.empty()) {
        klog::debug("pairing", "leave: server was not paired, nothing to tell");
        if (done) done(true);
        return;
    }
    klog::info("pairing", "leaving a server");
    s_leaving = true;
    // Both yeses first: nothing is sent while the server is asked.
    forget_backups(server);
    const bool shared = lantern_kit::Sharing::forget(server.uid);
    ui::notify(kit_text::str("account/signing_out"));
    ui::in_background("Sign out", [server, shared, done = std::move(done)]() {
        lantern_kit::Platform platform;
        std::string           why;
        const auto            how = lantern_kit::leave(server, platform.env(), platform.store(), &why);
        if (how == lantern_kit::SignedOut::Everywhere) lantern_kit::Sharing::erased(server.uid);
        aurore::sync([server, shared, how, why, done]() {
            s_leaving = false;
            if (how == lantern_kit::SignedOut::Failed) {
                ui::error(kit_text::str("account/sign_out_failed"), why);
                if (done) done(false);
                return;
            }
            forget(server);
            sharing_flow::tell_stopped();
            companion_flow::removed(server);   // another server that names it does not offer it again
            if (how == lantern_kit::SignedOut::Later)
                ui::notice("tools", ui::Check::Ok, kit_text::str("account/signed_out"), kit_text::str("maintenance/signed_out"));
            else if (how == lantern_kit::SignedOut::Everywhere) ui::notify(kit_text::str("account/signed_out"), ui::Toast::Done);
            else
                ui::notice("alert", ui::Check::Warn, kit_text::str("account/signed_out_here"),
                           kit_text::str(shared ? "account/signed_out_here_shared" : "account/signed_out_here_text"));
            if (done) done(true);
        });
    });
}

void tell_due()
{
    const auto now = std::chrono::steady_clock::now();
    if (s_telling || s_leaving || (s_told.time_since_epoch().count() && now - s_told < TELL_EVERY)) return;
    s_telling = true;
    s_told    = now;
    ui::in_background("Late sign-out", []() {
        for (const lantern_kit::Leaving& l : lantern_kit::load_leaving((int64_t)std::time(nullptr))) {
            lantern_kit::Platform    platform;
            lantern_kit::MemoryStore store;
            store.held = l.credentials;
            std::string why;
            const auto  reached = lantern_kit::reach(l.server, platform.env(), store);
            if (reached.status != lantern_kit::Status::Ok) {
                klog::debug("pairing", "late sign-out: the server cannot be told yet: {}", reached.why);
                continue;
            }
            const auto how = lantern_kit::sign_out(l.server, platform.env(), store, &why);
            if (how == lantern_kit::SignedOut::Later) continue;
            klog::info("pairing", "late sign-out: {}", how == lantern_kit::SignedOut::Everywhere ? "the server withdrew the access" : why);
            lantern_kit::drop_leaving(l.server.uid);
            const auto all = lantern_kit::load_servers();
            if (how == lantern_kit::SignedOut::Everywhere && std::ranges::none_of(all, [&](const auto& s) { return s.uid == l.server.uid; }))
                lantern_kit::Sharing::erased(l.server.uid);
        }
        aurore::sync([]() { s_telling = false; });
    });
}

}   // namespace lantern_sign_in_flow

#endif   // the Lantern SDK
