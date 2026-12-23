// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/lantern_sign_in_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <memory>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "activity/sign_in_activity.hpp"
#include "kit_text.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/sharing.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace lantern_sign_in_flow
{
namespace
{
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
        (void)lantern_kit::sign_out(server, platform.env(), store, &why);
    });
}
}   // namespace

void start(const lantern_kit::Server& server, std::function<void(bool)> done, std::function<bool()> in_use)
{
    if (ui::refuse_read_only()) {
        klog::debug("pairing", "start: refused, read-only mode");
        if (done) done(false);
        return;
    }
    klog::info("pairing", "sign-in asked (connection mode {}, lan={}, wan={})", (int)server.connection,
               !server.lan_url.empty(), !server.wan_url.empty());
    auto attempts = std::make_shared<lantern_kit::SignIn>(server, lantern_kit::make_world);

    SignInActivity::Service service;
    service.server     = server.name;
    service.address    = text::short_url(server.lan_url.empty() || server.connection == lantern_kit::Connection::Wan
                                             ? (server.wan_url.empty() ? server.lan_url : server.wan_url)
                                             : server.lan_url);
    service.device     = lantern_kit::load_device_name();
    service.invitation = true;   // every server that pairs takes one (SPEC.md § 5.5)
    service.rename     = [](const std::string& name) {
        std::string why;
        if (!lantern_kit::save_device_name(name, &why)) ui::error(kit_text::str("signin/name_not_kept"), why);
    };
    service.start = [attempts](const sign_in::Request& request) {
        sign_in::Started started = attempts->start(request);
        if (started.reply.outcome == sign_in::Outcome::FAILED && started.reply.wait > 0)
            started.reply.detail = kit_text::str("signin/too_many", started.reply.wait);
        return started;
    };
    service.done = [done, attempts, server, in_use = std::move(in_use)](bool signed_in) {
        klog::info("pairing", "sign-in screen closed: {}", signed_in ? "signed in" : "not signed in");
        if (signed_in) {
            // Another access: what was agreed to share went with the old one.
            lantern_kit::Sharing::forget(server.uid);
            withdraw_replaced(*attempts, server, in_use);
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
    std::string why;
    // The yes to its backups first: signed in to it again, it is asked again.
    if (lantern_kit::load_choice().server == server.uid && !lantern_kit::save_choice({}, &why))
        klog::warn("pairing", "forget: the yes to its backups is still kept: {}", why);
    lantern_kit::FileCredentialStore store;
    (void)store.erase(server.uid);
    lantern_kit::Sharing::forget(server.uid);
    std::vector<lantern_kit::Server> all = lantern_kit::load_servers();
    for (lantern_kit::Server& s : all)
        if (s.id == server.id) {
            s.uid.clear();
            s.asked.clear();
        }
    const bool saved = lantern_kit::save_servers(all, &why);
    if (saved) klog::debug("pairing", "forget: credential erased, servers.json saved");
    else klog::error("pairing", "forget: credential erased, servers.json not saved: {}", why);
}

}   // namespace lantern_sign_in_flow

#endif   // the Lantern SDK
