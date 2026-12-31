// sealed_link — the running agent asked whether it opens a sealed password of
// link.conf (boreale-link's AgentCmd_SealedLink, on pg:agent, no session
// needed). Only asked of a running agent: the service is waited for.
// source/sim/sim_sealed_link.c stands in for it on the desktop.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// An agent from before the question (AGENT_RC_UNKNOWN_CMD).
#define SEALED_LINK_UNKNOWN ((uint32_t)(412u | (1u << 9)))

// 0 and the answer in `reads` (1: it opens a box), else the Result.
uint32_t sealed_link_ask(uint32_t *reads);

#ifdef __SWITCH__
// The same, on a pg:agent session already open (a Switch 2, where the agent is
// a kaiHEN plugin: util/kaihen_session). `session` is a libnx Service.
struct Service;
uint32_t sealed_link_ask_on(struct Service *session, uint32_t *reads);
#endif

#ifdef __cplusplus
}
#endif
