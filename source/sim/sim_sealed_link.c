// The simulated agent is of this kit's time: it opens a sealed password.
// <APP>_SIM_AGENT_OLD=1 makes it one from before that question, which is also
// one that asks no agreement for another author's app.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "app_id.h"
#include "core/sealed_link.h"
#include "core/sim_env.h"

uint32_t sealed_link_ask(uint32_t *reads)
{
    if (sim_env_flag(APP_ENV "_SIM_AGENT_OLD")) return SEALED_LINK_UNKNOWN;
    if (reads) *reads = 1;
    return 0;
}
