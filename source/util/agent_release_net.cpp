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

std::string download(const component::Component& c, const Manifest& release, const std::string& dir)
{
    // The answer the user saw may be old by now: the contract is asked again.
    if (!component::compatible(c, release)) return dev_builds::OTHER_CONTRACT;
    std::string body;
#ifndef __SWITCH__
    if (sim()) body = sim_body(c, release.version);
    else
#endif
    {
        auto got = http::get(file_url(c, release.version), (size_t)c.max_size, 60);
        if (!got) return got.error().error;
        body = std::move(got->body);
    }
    if (release.size && body.size() != release.size) return "the download does not have its size";
    if (sha256_of(body) != release.sha256) return "the download does not match its checksum";
    if (!paths::ensure_dir(dir)) return "cannot create " + dir;
    const std::string file = dir + "/" + c.id + ".new";
    std::string why;
    if (!paths::atomic_write(file, body, &why)) return why;
    const auto staged = component_install::stage(c, release, sysmodule::CHANNEL_RELEASE, file, dir);
    if (staged) return "";
    std::remove(file.c_str());
    return staged.error();
}

}   // namespace agent_release
