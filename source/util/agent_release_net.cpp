// The network half of agent_release.hpp (the rest stays plain C++ for the host tests).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "app_id.h"
#ifndef __SWITCH__
#include "sim/sim_net.hpp"
#endif
#include "util/agent_release.hpp"
#include "util/component_install.hpp"
#include "util/dev_builds.hpp"
#include "util/http.hpp"
#include "util/http_cache.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

namespace agent_release
{

namespace
{
std::string sha256_of(const std::string& bytes)
{
    Sha256 h;
    h.update(std::string_view(bytes));
    return h.hex();
}

#ifndef __SWITCH__
// One variable for every component: tools/check_web_params.py reads its name here.
const char* sim()
{
    return sim_net::value(APP_ENV "_SIM_AGENT_RELEASE");
}

// The simulated release's file: made of its version, so its manifest can say its SHA-256.
std::string sim_body(const component::Component& c, const std::string& version)
{
    return "SIMULATED " + c.id + " " + version;
}

bool sim_is_file(const std::string& what)
{
    return what.ends_with(".json");
}

// A simulated release and what it speaks: `version`, the latest for "". Its
// version is "" when there is no such release, or no connection.
struct Simulated
{
    std::string version;
    int         protocol = 0, ipc = 0;
};
Simulated simulated(const std::string& what, const component::Component& c, const std::string& version)
{
    if (what == "offline") return {};
    if (!sim_is_file(what)) {
        const size_t colon = what.find(':');
        return { what.substr(0, colon), colon == std::string::npos ? c.contract : std::atoi(what.c_str() + colon + 1), c.ipc };
    }
    std::string    text;
    compat::Matrix m;
    if (!paths::read_file(what, text) || !compat::parse(text, APP_ID, &m) || m.agents.empty()) return {};
    const compat::Agent* a = version.empty() ? &m.agents.front() : compat::find(m, version);
    return a ? Simulated{ a->version, a->relay, a->ipc } : Simulated{};
}
#endif
}   // namespace

namespace
{
// The manifest at `url` (the latest release's for no `version`), read against its sheet.
bool get_manifest(const component::Component& c, const std::string& version, Manifest* out, std::string* error, long* status)
{
    std::string body;
#ifndef __SWITCH__
    if (const char* what = sim()) {
        const Simulated s = simulated(what, c, version);
        if (s.version.empty()) return sim_net::offline(error);
        body = "{\"schema\": 1, \"version\": \"" + s.version + "\", \"protocol\": " + std::to_string(s.protocol) + ", \"protocols\": {\"relay\": " +
               std::to_string(s.protocol) + ", \"ipc\": " + std::to_string(s.ipc) + "}, \"sha256\": \"" + sha256_of(sim_body(c, s.version)) +
               "\", \"kit\": \"simulated\"}";
    } else
#endif
    {
        auto got = http_cache::get(version.empty() ? manifest_url(c) : manifest_url(c, version), component::MAX_MANIFEST, 10);
        if (!got) {
            *error = got.error().error;
            *status = got.error().status;
            return false;
        }
        body = std::move(got->body);
    }
    if (component::parse_manifest(body, c, out)) return true;
    *error = "unexpected " + c.manifest;
    return false;
}

// What goes with what. Not read: nothing is claimed, the manifests still decide.
compat::Matrix get_compat(const component::Component& c)
{
    compat::Matrix m;
    if (c.compat.empty()) return m;
    std::string body;
#ifndef __SWITCH__
    if (const char* what = sim()) {
        if (!sim_is_file(what) || !paths::read_file(what, body)) return m;
    } else
#endif
    {
        auto got = http_cache::get(c.compat, compat::MAX_SIZE, 10);
        if (!got) {
            klog::warn("component", "{}: what goes with what could not be asked: {}", c.id, got.error().error);
            return m;
        }
        body = std::move(got->body);
    }
    if (!compat::parse(body, APP_ID, &m)) klog::warn("component", "{}: what goes with what cannot be read (damaged, or for a later version)", c.id);
    else klog::debug("component", "{}: {} release(s) described, {} pair(s) tried with this app", c.id, m.agents.size(), m.tried.size());
    return m;
}

// The latest cannot be taken: the newest that can, when its own manifest agrees.
void find_usable(const component::Component& c, const std::string& running, Check* r)
{
    const compat::Agent* best = compat::newest(c, r->compat, running);
    if (!best) {
        klog::info("component", "{}: {} cannot be used by this version, and no other release is known that can", c.id, r->release.version);
        return;
    }
    std::string error;
    long        status = 0;
    if (!get_manifest(c, best->version, &r->usable, &error, &status)) {
        klog::warn("component", "{}: {} would do, but its manifest could not be read: {}", c.id, best->version, error);
        return;
    }
    r->has_usable = r->usable.version == best->version && component::compatible(c, r->usable);
    if (r->has_usable) klog::info("component", "{}: {} cannot be used by this version, {} can", c.id, r->release.version, best->version);
    else klog::warn("component", "{}: the manifest of {} says otherwise: left out", c.id, best->version);
}
}   // namespace

Check check(const component::Component& c, const sysmodule::State& installed, const sysmodule::Bundle& carried, const std::string& running)
{
    Check r;
#ifndef __SWITCH__
    if (const char* what = sim(); what && std::strcmp(what, "none") == 0) {
        r.verdict = Verdict::NoRelease;
        r.error = "HTTP 404";
        return r;
    }
#endif
    long status = 0;
    if (!get_manifest(c, "", &r.release, &r.error, &status)) {
        // GitHub answers 404 for releases/latest while none is published.
        if (status == 404) r.verdict = Verdict::NoRelease;
        return r;
    }
    r.verdict = decide(c, installed, carried, r.release);
    r.compat = get_compat(c);
    if (!compat::usable(compat::say(c, r.compat, r.release.protocol, r.release.ipc, r.release.version, running).word)) find_usable(c, running, &r);
    return r;
}

std::string download(const component::Component& c, const Manifest& release, const std::string& dir,
                     std::function<void(uint64_t done, uint64_t total)> progress, const std::atomic<bool>* cancel)
{
    // The answer the user saw may be old by now: the contract is asked again.
    if (!component::compatible(c, release)) return dev_builds::OTHER_CONTRACT;
    if (release.size > c.max_size) return "too large for " APP_NAME;
    if (!paths::ensure_dir(dir)) return "cannot create " + dir;
    const std::string file = dir + "/" + c.id + ".new";
    // Nothing of a download that did not end well stays on the card.
    const auto fail = [&file](const std::string& why) {
        std::remove(file.c_str());
        return why;
    };
    std::remove(file.c_str());
#ifndef __SWITCH__
    if (sim()) {
        const std::string body = sim_body(c, release.version);
        if (std::string why; !paths::atomic_write(file, body, &why)) return fail(why);
        if (progress) progress(body.size(), body.size());
    } else
#endif
    {
        const auto got = http::download(file_url(c, release.version), file, (size_t)c.max_size, 600, std::move(progress), 0, cancel);
        if (!got) return fail(got.error().error);
    }
    std::string body;
    if (!paths::read_file(file, body)) return fail("cannot read the download");
    if (release.size && body.size() != release.size) return fail("the download does not have its size");
    if (sha256_of(body) != release.sha256) return fail("the download does not match its checksum");
    const auto staged = component_install::stage(c, release, sysmodule::CHANNEL_RELEASE, file, dir);
    return staged ? "" : fail(staged.error());
}

bool details(const component::Component& c, const Manifest& release, dev_builds::Build* out)
{
#ifndef __SWITCH__
    // A simulated release is on no GitHub, unless its answers are given too.
    if (sim() && !sim_net::value(APP_ENV "_SIM_DEV_BUILDS")) return false;
#endif
    const auto got = dev_builds::fetch_release(c);
    if (!got) {
        klog::debug("component", "{}: nothing more is known of {}: {}", c.id, release.version, got.error());
        return false;
    }
    if ((c.takes_over.empty() && got->version != release.version) || got->sha256 != release.sha256) {
        klog::debug("component", "{}: GitHub lists {} as the latest, the manifest says {}: not told apart yet", c.id, got->version, release.version);
        return false;
    }
    *out = *got;
    return true;
}

}   // namespace agent_release
