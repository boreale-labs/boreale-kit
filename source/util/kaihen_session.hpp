// kaihen_session — what an app asks kaiHEN (Switch 2) about a plugin: whether it
// runs, starting and stopping it, a session with the service it publishes. On
// the console through RO's ldr:ro session, which hbloader passes to the NRO
// (kaihen_session_nx.cpp); simulated on the desktop
// (sim/sim_kaihen_session.cpp, <APP>_SIM_HEN="running", "stopped" or "old").
// UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace kaihen_session
{

enum class Run
{
    Yes,
    No,
    TooOld,        // a kaiHEN that does not say (before 20261219)
    Unreachable,   // no kaiHEN session: not started from hbmenu
};
Run running(const std::string& name);

// Starts or stops /kaihen/plugins/<name>/<name>.nso. Returns 0 once kaiHEN has
// taken the request (a libnx result otherwise): action_done() follows it.
uint32_t start(const std::string& name);
uint32_t stop(const std::string& name);
// False while kaiHEN is still at it; then *out says how it ended.
bool action_done(uint32_t* out);

#ifdef __SWITCH__
// Whether `name` publishes a service (it runs and takes sessions), and one.
bool   published(const std::string& name);
Result open(const std::string& name, Service* out);
#endif

}   // namespace kaihen_session
