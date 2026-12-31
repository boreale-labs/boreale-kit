// The simulated agent is of this kit's time: it opens a sealed password.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "core/sealed_link.h"

uint32_t sealed_link_ask(uint32_t *reads)
{
    if (reads) *reads = 1;
    return 0;
}
