// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/platform.hpp"

#include <algorithm>
#include <mutex>

#include "lantern_kit/discovery.hpp"
#include "lantern_kit/system.hpp"
#include "lantern_kit/servers.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "app_id.h"
#include "kit_app.hpp"

#if defined(__SWITCH__)
#include <mbedtls_transport.hpp>
#elif !defined(__EMSCRIPTEN__)
#include <curl_transport.hpp>
#endif

namespace lantern_kit
{
namespace
{
// A browser has no sockets to reach a server with.
struct NoNetwork final : lantern::Transport
{
    lantern::Result<void> send(const lantern::Request&, lantern::ResponseHandler&) override
    {
        return lantern::fail(lantern::Category::transport, "no connection to a server from a browser");
    }
};

#if !defined(__EMSCRIPTEN__)
// The address a server of this uid answers at on the network now, asked by broadcast (discovery.hpp);
// kept as the server's LAN address, so the next start does not ask again. "" when nothing answers.
std::string relocate_by_uid(const std::string& uid)
{
    klog::debug("lantern", "relocate: asking the network for a known server");
    auto socket = BroadcastSocket::open();
    if (!socket) {
        klog::warn("lantern", "relocate: no UDP socket");
        return "";
    }
    for (const Found& f : discover(*socket, directed_broadcast().value_or(""))) {
        if (f.uid != uid) continue;
        std::vector<Server> all = load_servers();
        bool                         changed = false;
        for (Server& s : all) {
            if (s.uid == uid && s.lan_url != f.url) {
                s.lan_url = f.url;
                changed   = true;
            }
        }
        std::string why;
        if (changed) (void)save_servers(all, &why);   // not kept: it is asked again next time
        klog::info("lantern", "relocate: server found again on the network (address changed: {})", changed);
        return f.url;
    }
    klog::debug("lantern", "relocate: the server did not answer");
    return "";
}
#endif

SimHooks s_sim;
Setup    s_setup;

std::mutex  s_language_lock;   // a Platform is made on any thread
std::string s_language;        // Accept-Language

std::string language()
{
    const std::lock_guard hold(s_language_lock);
    return s_language;
}
}   // namespace

void set_language(const std::string& locale)
{
    std::string           said = accept_language(locale);
    const std::lock_guard hold(s_language_lock);
    if (said == s_language) return;
    klog::debug("lantern", "language told to the servers: {}", said.empty() ? "none" : said);
    s_language = std::move(said);
}

void set_up(Setup setup) { s_setup = std::move(setup); }
services::Set offers() { return s_setup.services; }
services::Extras extras() { return s_setup.extras; }

std::vector<std::string> scopes()
{
    std::vector<std::string> all = s_setup.scopes;
    // One access serves every Boréale app (lantern_kit/shared_servers), and a
    // token never gains a right: whichever app signs in asks for all of them.
    for (const char* mine : { "library", "saves", "cheats", "requests", "account", "messages", "pickups", "sync.read", "sync.write", "app_backups" })
        if (std::ranges::find(all, mine) == all.end()) all.emplace_back(mine);
    return all;
}

void set_sim(SimHooks hooks) { s_sim = std::move(hooks); }

std::vector<Found> find_servers(std::string* why)
{
    if (s_sim.found) return s_sim.found();
#if defined(__EMSCRIPTEN__)
    *why = "a browser cannot search a network";
    return {};
#else
    auto socket = BroadcastSocket::open();
    if (!socket) {
        *why = describe(socket.error());
        return {};
    }
    return discover(*socket, directed_broadcast().value_or(""));
#endif
}

std::string user_agent() { return std::string(APP_NAME "/") + app::version(); }

Platform::Platform()
{
    if (s_sim.transport) {
        klog::debug("lantern", "platform: simulator transport");
        transport_ = s_sim.transport(trust_);
        if (s_sim.store) sim_store_ = s_sim.store();
        env_ = std::make_unique<Env>(Env{ *transport_, trust_, random_, clock_, user_agent(), "switch", language(), scopes() });
        env_->offers = s_setup.services;
        return;
    }
#if defined(__SWITCH__)
    if (!paths::read_file(s_setup.authorities, ca_)) problem_ = "the certificate authorities cannot be read";
    lantern::mbedtls::Options options;
    options.random = &random_;
    options.trust  = &trust_;
    options.ca_pem = ca_;
    options.kept_connections = s_setup.kept_connections;
    auto made      = lantern::mbedtls::MbedTlsTransport::create(options);
    if (made) transport_ = std::make_unique<lantern::mbedtls::MbedTlsTransport>(std::move(*made));
    else problem_ = std::string(made.error().detail());
#elif defined(__EMSCRIPTEN__)
    transport_ = std::make_unique<NoNetwork>();
#else
    lantern::curl::Options options;
    options.trust = &trust_;
    auto made     = lantern::curl::CurlTransport::create(options);
    if (made) transport_ = std::make_unique<lantern::curl::CurlTransport>(std::move(*made));
    else problem_ = std::string(made.error().detail());
#endif
    if (!transport_) {
        klog::warn("lantern", "platform: no transport, network off ({})", problem_.empty() ? "unknown" : problem_);
        transport_ = std::make_unique<NoNetwork>();
    } else {
        klog::debug("lantern", "platform: transport ready");
    }
    env_ = std::make_unique<Env>(Env{ *transport_, trust_, random_, clock_, user_agent(), "switch", language(), scopes() });
    env_->offers = s_setup.services;
#if !defined(__EMSCRIPTEN__)
    env_->relocate = relocate_by_uid;
#endif
}

Platform::Lane Platform::lane()
{
    Lane lane;
    if (s_sim.transport) {
        lane.trust     = std::make_unique<lantern::ServerTrust>();
        lane.transport = s_sim.transport(*lane.trust);
        lane.ok        = lane.transport != nullptr;
        return lane;
    }
#if defined(__SWITCH__)
    lane.ok = problem_.empty();   // the one there is serves every thread
#elif !defined(__EMSCRIPTEN__)
    lane.trust = std::make_unique<lantern::ServerTrust>();
    lantern::curl::Options options;
    options.trust = lane.trust.get();
    auto made     = lantern::curl::CurlTransport::create(options);
    if (made) lane.transport = std::make_unique<lantern::curl::CurlTransport>(std::move(*made));
    else klog::warn("lantern", "platform: no other transport ({})", made.error().detail());
    lane.ok = lane.transport != nullptr;
#endif
    return lane;
}

void Platform::close_idle()
{
#if defined(__SWITCH__)
    if (s_sim.transport || !problem_.empty()) return;
    static_cast<lantern::mbedtls::MbedTlsTransport&>(*transport_).close_idle();
#endif
}

SignInWorld make_world()
{
    auto platform = std::make_shared<Platform>();
    return { platform, &platform->env(), &platform->store(), platform->problem() };
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
