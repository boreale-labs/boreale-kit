// The console's agent as outbox_box asks it (boreale-link's bl_relay_nx):
// link bl_relay_nx.c with it. In a simulator, <APP_ENV>_SIM_AGENT_OUTBOX=1 is
// an agent that takes the box and sends nothing.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/outbox_box.hpp"

#include <chrono>
#include <thread>

#include "app_id.h"
#include "bl_relay_nx.h"
#include "core/sim_env.h"
#include "util/klog.hpp"

namespace lantern_kit
{
namespace
{
// Past the agent's longest wait on the network before it looks again.
constexpr auto BUSY_FOR = std::chrono::seconds(40);
constexpr auto STEP     = std::chrono::milliseconds(100);

Held hold(const std::string& homebrew)
{
    if (sim_env_flag(APP_ENV "_SIM_AGENT_OUTBOX")) return Held::YES;
    const auto until = std::chrono::steady_clock::now() + BUSY_FOR;
    for (;;) {
        bool busy = false;
        if (const uint32_t rc = bl_relay_outbox_hold(homebrew.c_str(), &busy); rc != 0) {
            klog::debug("backup", "outbox: no agent that sends backups ({:#x})", rc);
            return Held::NO_AGENT;
        }
        if (!busy) return Held::YES;
        if (std::chrono::steady_clock::now() >= until) {
            klog::warn("backup", "outbox: the agent has not let go of the box");
            bl_relay_outbox_release();
            return Held::BUSY;
        }
        std::this_thread::sleep_for(STEP);
    }
}
}   // namespace

Courier console_courier()
{
    return { hold, []() { bl_relay_outbox_release(); } };
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
