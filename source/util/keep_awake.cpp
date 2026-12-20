// keep_awake — see keep_awake.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/keep_awake.hpp"

#include <mutex>

#include "core/platform.h"
#include "util/klog.hpp"

namespace keep_awake
{
namespace
{
std::mutex g_mutex;
int        g_jobs = 0;          // the Guards alive
bool       g_always = false;    // the option
bool       g_applied = false;   // what the console was last told
bool       g_refused_said = false;

int total() { return g_jobs + (g_always ? 1 : 0); }

// Brings the console to `total() > 0`; the lock is held.
void apply(const char* why)
{
    const bool want = total() > 0;
    if (want == g_applied) {
        klog::verbose("awake", "{}: console already {} (holds {})", why, want ? "kept awake" : "free to sleep", total());
        return;
    }
    if (!platform_set_auto_sleep_disabled(want)) {
        // Not a failure of the job: it only may be interrupted by the sleep.
        if (!g_refused_said) {
            klog::warn("awake", "{}: the console refused to {} auto sleep (system older than 5.0.0?)",
                       why, want ? "turn off" : "turn back on");
            g_refused_said = true;
        } else {
            klog::debug("awake", "{}: the console refused again", why);
        }
        // Keep the wish, so that a later success is not skipped.
        g_applied = want;
        return;
    }
    g_applied = want;
    klog::info("awake", "{}: auto sleep {} (holds {})", why, want ? "off" : "on", total());
}
}   // namespace

Guard::Guard(const char* why) noexcept : why_(why ? why : "job")
{
    std::lock_guard<std::mutex> lock(g_mutex);
    ++g_jobs;
    klog::debug("awake", "hold: {} (jobs {}, option {})", why_, g_jobs, g_always);
    apply(why_);
}

Guard::~Guard()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_jobs <= 0) {
        klog::error("awake", "release without a hold: {}", why_);
        return;
    }
    --g_jobs;
    klog::debug("awake", "release: {} (jobs {}, option {})", why_, g_jobs, g_always);
    apply(why_);
}

void set_always(bool on)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (on == g_always) {
        klog::verbose("awake", "option already {}", on ? "on" : "off");
        return;
    }
    g_always = on;
    klog::debug("awake", "option {} (jobs {})", on ? "on" : "off", g_jobs);
    apply("option");
}

bool active()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_applied;
}

int holds()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return total();
}

}   // namespace keep_awake
