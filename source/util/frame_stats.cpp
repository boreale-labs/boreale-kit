// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/frame_stats.hpp"

#include <algorithm>
#include <cstdio>

#include <format>

#include "app_id.h"
#include "util/paths.hpp"

namespace frame_stats
{

std::string path() { return paths::logs_dir() + "/frame_stats.txt"; }

void Second::add(uint64_t wall_us, uint64_t cpu_us, int d, int t, bool was_drawn)
{
    this->frames++;
    if (was_drawn) {
        this->drawn++;
        this->draws = d;
        this->tris  = t;
    }
    this->wall_sum_us += wall_us;
    if (wall_us > this->wall_max_us) this->wall_max_us = wall_us;
    this->cpu_sum_us += cpu_us;
    if (cpu_us > this->cpu_max_us) this->cpu_max_us = cpu_us;
    if (wall_us > LATE_US) this->late++;
}

std::string header()
{
    return "# " APP_NAME " frame statistics: one line per second. time  mode size  screen  frames per second  "
           "cpu: the UI thread's own running time per frame, mean (max)  frame: time between two frames, "
           "mean (max)  late: frames more than 20 ms after the one before  drawn, skipped: frames really drawn and "
           "turns of the main loop that skipped the drawing (redraw on demand)  draws, tris: nanovg's draw calls "
           "and triangles of the last frame drawn (- when the build cannot count them)  on-demand: whether "
           "redraw on demand was on (the statistics leave it as it is)\n";
}

namespace
{
// Microseconds as "3.2" (ms, one decimal).
std::string ms(uint64_t us)
{
    return std::format("{}.{}", us / 1000, (us % 1000) / 100);
}

std::string count(int n) { return n < 0 ? "-" : std::to_string(n); }

const char* on_off(int v) { return v < 0 ? "-" : (v ? "on" : "off"); }
}   // namespace

std::string line(const std::string& stamp, const std::string& mode, const std::string& size,
                 const std::string& screen, const Second& s)
{
    std::string out = stamp + "  " + mode + " " + size + "  " + screen + "  ";
    if (s.frames == 0) return out + "no frame\n";
    const uint64_t n = (uint64_t)s.frames;
    out += std::to_string(s.frames) + " fps  cpu " + ms(s.cpu_sum_us / n) + " ms (max " + ms(s.cpu_max_us) + ")  frame "
         + ms(s.wall_sum_us / n) + " ms (max " + ms(s.wall_max_us) + ")  late " + std::to_string(s.late) + "  drawn "
         + std::to_string(s.drawn) + " skipped " + std::to_string(s.skipped()) + "  draws " + count(s.draws) + "  tris "
         + count(s.tris) + "  on-demand " + on_off(s.on_demand) + "\n";
    return out;
}

std::string stall_line(const std::string& stamp, const std::string& mode, const std::string& size,
                       const std::string& screen, uint64_t wall_us, uint64_t cpu_us, double scopes_ms,
                       const std::string& scopes)
{
    const double wall_ms = (double)wall_us / 1000.0;
    char         buf[64];
    std::snprintf(buf, sizeof buf, "%.1f", scopes_ms);
    std::string out = stamp + "  " + mode + " " + size + "  " + screen + "  stall frame " + ms(wall_us) + " ms  cpu "
                    + ms(cpu_us) + " ms  scopes " + buf + " ms";
    if (!scopes.empty()) out += " [" + scopes + "]";
    std::snprintf(buf, sizeof buf, "%.1f", std::max(0.0, wall_ms - scopes_ms));
    return out + "  other " + buf + " ms\n";
}

std::string turn_line(uint64_t wall_us, uint64_t cpu_us, const Phases& p)
{
    // The two clocks are not read at the same instant: never a negative wait.
    const uint64_t waited = wall_us > cpu_us ? wall_us - cpu_us : 0;
    return "turn of " + ms(wall_us) + " ms: worked " + ms(cpu_us) + ", waited " + ms(waited) + "; events " + ms(p.events_us)
         + " input " + ms(p.input_us) + " update " + ms(p.update_us) + " layout " + ms(p.layout_us) + " ("
         + std::to_string(p.layouts) + " passes, " + std::to_string(p.views) + " views) draw " + ms(p.draw_us) + " flush "
         + ms(p.flush_us) + " swap " + ms(p.swap_us);
}

}   // namespace frame_stats
