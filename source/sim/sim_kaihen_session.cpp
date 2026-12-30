// The desktop build's kaiHEN (util/kaihen_session.hpp): <APP>_SIM_HEN says what
// it answers for a plugin ("running", "stopped" or "old"; unset: no kaiHEN).
// Starting and stopping change that answer.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#ifndef __SWITCH__
#include <cstring>

#include <aurore.hpp>

#include "app_id.h"
#include "core/sim_env.h"
#include "util/kaihen_session.hpp"

namespace kaihen_session
{

namespace
{
int s_running = -1;   // -1: not asked for yet, the variable says
}

Run running(const std::string&)
{
    const char* v = sim_env(APP_ENV "_SIM_HEN");
    if (!v) return Run::Unreachable;
    if (!std::strcmp(v, "old")) return Run::TooOld;
    if (s_running < 0) s_running = !std::strcmp(v, "running");
    return s_running ? Run::Yes : Run::No;
}

uint32_t start(const std::string& name)
{
    aurore::Logger::info("sim kaihen: start {}", name);
    s_running = 1;
    return 0;
}

uint32_t stop(const std::string& name)
{
    aurore::Logger::info("sim kaihen: stop {}", name);
    s_running = 0;
    return 0;
}

bool action_done(uint32_t* out)
{
    *out = 0;
    return true;
}

}   // namespace kaihen_session
#endif
