// The agent is not asked about the agreement itself: it has no command for it.
// AgentCmd_SealedLink came just before (boreale-link 81c004f, then 5e82301),
// with no release of the agent in between, so a released agent that answers it
// applies the agreement.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/linked_apps_flow.hpp"

#include <cstdint>

#include "core/sealed_link.h"
#include "core/sys_platform.h"
#include "core/sysmodule_nx.h"
#include "util/kaihen_plugin.hpp"
#include "util/kaihen_session.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sysmodule.hpp"

namespace linked_apps_flow
{

namespace
{
Agent from_answer(uint32_t rc)
{
    if (rc == 0) return Agent::Ready;
    klog::debug("linked", "the agent asked what it is: rc 0x{:x}", rc);
    return rc == SEALED_LINK_UNKNOWN ? Agent::Old : Agent::Unknown;
}

// Switch 2: the kaiHEN plugin.
Agent plugin()
{
    const kaihen_session::Run run = kaihen_session::running(kaihen_plugin::AGENT);
    if (run == kaihen_session::Run::TooOld || run == kaihen_session::Run::Unreachable) return Agent::Unknown;
    if (run == kaihen_session::Run::No)
        return kaihen_plugin::state(paths::sd_root(), kaihen_plugin::AGENT).installed ? Agent::Stopped : Agent::Absent;
    uint32_t reads = 0;
#ifdef __SWITCH__
    Service srv{};
    if (R_FAILED(kaihen_session::open(kaihen_plugin::AGENT, &srv))) return Agent::Unknown;
    const uint32_t rc = sealed_link_ask_on(&srv, &reads);
    serviceClose(&srv);
    return from_answer(rc);
#else
    return from_answer(sealed_link_ask(&reads));
#endif
}
}   // namespace

Agent agent()
{
    if (sys_platform_get_is_switch2()) return plugin();
    if (!sysmodule_running(sysmodule::AGENT_TID, nullptr)) {
        const sysmodule::Module m{ "agent", sysmodule::AGENT_TID, true, "Boreale Link" };
        return sysmodule::state(paths::sd_root(), m).installed ? Agent::Stopped : Agent::Absent;
    }
    uint32_t reads = 0;
    return from_answer(sealed_link_ask(&reads));
}

}   // namespace linked_apps_flow
