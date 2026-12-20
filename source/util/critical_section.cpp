// critical_section — see critical_section.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/critical_section.hpp"

#include <mutex>

#include "core/platform.h"
#include "util/klog.hpp"

namespace critical_section
{
namespace
{
std::mutex g_mutex;
int        g_depth = 0;
bool       g_home_blocked = false;   // what the console accepted
bool       g_refused_said = false;
Listener   g_listener = nullptr;

// The lock is held. Brings the console and the listener to `g_depth > 0`.
void apply(const char* why)
{
    const bool want = g_depth > 0;
    if (want == g_home_blocked) {
        klog::verbose("critical", "{}: HOME already {} (depth {})", why, want ? "blocked" : "free", g_depth);
    } else if (platform_set_home_blocked(want)) {
        g_home_blocked = want;
        klog::info("critical", "{}: HOME button {} (depth {})", why, want ? "blocked" : "free again", g_depth);
    } else if (want) {
        // Not a failure of the job: the exit is still held back by the listener.
        if (!g_refused_said) {
            klog::warn("critical", "{}: the console refused to block HOME (applet mode?), the exit is only held back", why);
            g_refused_said = true;
        } else {
            klog::debug("critical", "{}: the console refused the HOME block again", why);
        }
    } else {
        // Letting go failed: nothing more to do, the state is dropped.
        klog::warn("critical", "{}: the console refused to free the HOME button", why);
        g_home_blocked = false;
    }
    if (g_listener) {
        klog::debug("critical", "{}: exit {}", why, want ? "held back" : "released");
        g_listener(want);
    }
}
}   // namespace

Guard::Guard(const char* why) noexcept : why_(why ? why : "job")
{
    std::lock_guard<std::mutex> lock(g_mutex);
    ++g_depth;
    klog::debug("critical", "enter: {} (depth {})", why_, g_depth);
    if (g_depth == 1) apply(why_);
}

Guard::~Guard()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_depth <= 0) {
        klog::error("critical", "leave without an enter: {}", why_);
        return;
    }
    --g_depth;
    klog::debug("critical", "leave: {} (depth {})", why_, g_depth);
    if (g_depth == 0) apply(why_);
}

void set_listener(Listener listener)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_listener = listener;
    klog::debug("critical", "listener {} (depth {})", listener ? "set" : "removed", g_depth);
    if (listener && g_depth > 0) listener(true);
}

bool active()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_depth > 0;
}

int depth()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_depth;
}

bool home_blocked()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_home_blocked;
}

}   // namespace critical_section
