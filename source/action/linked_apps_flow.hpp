// linked_apps_flow — what the screen of the linked apps
// (activity/linked_apps_activity) asks of the console's agent: whether the one
// there asks for the parent's agreement at all. UI thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace linked_apps_flow
{

enum class Agent
{
    Ready,      // running, and it applies the parent's decisions
    Absent,     // not installed: no app goes through the link
    Stopped,    // installed, not running: it cannot say what it is
    Old,        // running, from before the agreement
    Unknown,    // running, not answering now
};
Agent agent();

}   // namespace linked_apps_flow
