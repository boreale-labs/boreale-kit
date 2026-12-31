// link_seal_flow — link.conf's password sealed for the console when every
// reader can open it, in clear otherwise (the rule: action/link_conf_logic's
// judge(), from boreale-link's docs/reference.md). What it looks at: the
// console (never a Switch 2), the registry of homebrews
// (action/boreale_apps_logic) and the agent on the card and running. The
// app declares itself with shared_bell_logic::app_text(..., reads_sealed)
// before the first settle(). UI thread; nothing of the password is logged.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace link_seal_flow
{

// Seals, or writes back in clear, what link.conf holds. The app calls it at
// start, once its registry file is written; the kit after a change on the
// broker's screen and after an agent is put in place.
void settle();

// Before an agent is installed over the one on the card, which may be older:
// the password in clear, or that agent has none. settle() seals it again.
void before_agent();

// Before another build of the app takes its .nro's place (a build from
// earlier, a development build): its declaration withdrawn and the password
// in clear, until that build says otherwise.
void before_other_build();

}   // namespace link_seal_flow
