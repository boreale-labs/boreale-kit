// The network half of agent_release.hpp (the rest stays plain C++ for the host tests).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cstdio>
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
#endif
}   // namespace

Check check(const component::Component& c, const sysmodule::State& installed, const sysmodule::Bundle& carried)
{
    Check r;
    std::string body;
#ifndef __SWITCH__
    if (const char* what = sim()) {
        if (std::strcmp(what, "none") == 0) {
            r.verdict = Verdict::NoRelease;
            r.error = "HTTP 404";
            return r;
        }
        if (std::strcmp(what, "offline") == 0) {
            sim_net::offline(&r.error);
            return r;
        }
        body = "{\"schema\": 1, \"version\": \"" + std::string(what) + "\", \"protocol\": " + std::to_string(c.contract) +
               ", \"sha256\": \"" + sha256_of(sim_body(c, what)) + "\", \"kit\": \"simulated\"}";
    } else
#endif
    {
        auto got = http_cache::get(manifest_url(c), component::MAX_MANIFEST, 10);
        if (!got) {
            r.error = got.error().error;
            // GitHub answers 404 for releases/latest while none is published.
            if (got.error().status == 404) r.verdict = Verdict::NoRelease;
            return r;
        }
        body = std::move(got->body);
    }
    if (!component::parse_manifest(body, c, &r.release)) {
        r.error = "unexpected " + c.manifest;
        return r;
    }
    r.verdict = decide(c, installed, carried, r.release);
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
    if (got->version != release.version || got->sha256 != release.sha256) {
        klog::debug("component", "{}: GitHub lists {} as the latest, the manifest says {}: not told apart yet", c.id, got->version, release.version);
        return false;
    }
    *out = *got;
    return true;
}

}   // namespace agent_release
