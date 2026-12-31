// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/link_seal_flow.hpp"

#include <cstdio>
#include <string>
#include <sys/stat.h>

#include "action/boreale_apps_logic.hpp"
#include "action/link_conf_logic.hpp"
#include "action/shared_bell_logic.hpp"
#include "core/sealed_link.h"
#include "core/sys_platform.h"
#include "core/sysmodule_nx.h"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sysmodule.hpp"

namespace link_seal_flow
{

namespace
{
using link_conf_logic::Agent;
using link_conf_logic::Settled;
using link_conf_logic::Verdict;

Agent agent()
{
    if (!sysmodule_running(sysmodule::AGENT_TID, nullptr)) {
        char nsp[64];
        std::snprintf(nsp, sizeof(nsp), "atmosphere/contents/%016llX/exefs.nsp", (unsigned long long)sysmodule::AGENT_TID);
        std::string path = paths::sd_root();
        if (path.empty() || path.back() != '/') path += '/';
        struct stat st;
        return stat((path + nsp).c_str(), &st) == 0 ? Agent::Stopped : Agent::Absent;
    }
    uint32_t reads = 0;
    const uint32_t rc = sealed_link_ask(&reads);
    if (rc == 0) return reads == 1 ? Agent::Reads : Agent::Older;
    klog::debug("link", "the agent asked about a sealed password: rc 0x{:x}", rc);
    return rc == SEALED_LINK_UNKNOWN ? Agent::Older : Agent::NoAnswer;
}

void apply(Verdict verdict)
{
    std::string error;
    switch (link_conf_logic::settle(paths::sd_root(), verdict, &error)) {
        case Settled::Sealed: klog::info("link", "the broker's password sealed for this console"); break;
        case Settled::Cleared: klog::info("link", "the broker's password back in clear: a reader cannot open a sealed one"); break;
        case Settled::Failed: klog::warn("link", "link.conf's password left as it was: {}", error); break;
        case Settled::Nothing: klog::verbose("link", "link.conf's password left as it is"); break;
    }
}
}   // namespace

void settle()
{
    const link_conf_logic::Loaded file = link_conf_logic::load(paths::sd_root());
    const BlLinkPassword state = bl_link_conf_password(&file.conf);
    // Nothing to seal or to open: the agent is not asked at every start.
    if (file.newer || (state != BlLinkPassword_Clear && state != BlLinkPassword_Sealed)) return;

    link_conf_logic::Readers readers{ sys_platform_get_is_switch2(), false, false, Agent::Absent };
    for (const boreale_apps_logic::App& app : boreale_apps_logic::installed(paths::sd_root())) {
        if (app.self) readers.listed = true;
        if (!app.reads_sealed) {
            readers.deaf = true;
            klog::debug("link", "{} {} does not say it reads a sealed password", app.module, app.version);
        }
    }
    if (!readers.switch2) readers.agent = agent();
    const Verdict verdict = link_conf_logic::judge(readers);
    klog::debug("link", "sealed password: verdict {} (listed {}, a reader that cannot {}, agent {})", (int)verdict,
                readers.listed, readers.deaf, (int)readers.agent);
    apply(verdict);
}

void before_agent()
{
    apply(Verdict::Clear);
}

void before_other_build()
{
    const std::string path = shared_bell_logic::app_file(paths::sd_root());
    std::string before;
    if (paths::read_file(path, before)) {
        const std::string after = shared_bell_logic::without_reads_sealed(before);
        std::string error;
        if (!after.empty() && !paths::atomic_write(path, after, &error)) klog::warn("link", "registry file not written: {}", error);
    }
    apply(Verdict::Clear);
}

}   // namespace link_seal_flow
