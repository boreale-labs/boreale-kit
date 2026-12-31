// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "sealed_link.h"

#include <switch.h>

// boreale-link's modules/playguard/sync/agent_ipc.h: AGENT_SERVICE_NAME and
// AgentCmd_SealedLink (not included here: an app need not have that folder).
#define AGENT_SERVICE    "pg:agent"
#define CMD_SEALED_LINK  20

uint32_t sealed_link_ask_on(Service *session, uint32_t *reads)
{
    u32 said = 0;
    const Result rc = serviceDispatchOut(session, CMD_SEALED_LINK, said);
    if (R_SUCCEEDED(rc) && reads) *reads = said;
    return rc;
}

uint32_t sealed_link_ask(uint32_t *reads)
{
    Service srv;
    Result rc = smGetService(&srv, AGENT_SERVICE);
    if (R_FAILED(rc)) return rc;
    rc = sealed_link_ask_on(&srv, reads);
    serviceClose(&srv);
    return rc;
}
