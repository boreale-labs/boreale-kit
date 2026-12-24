// frame_stats — the per-second frame statistics of the developer tools
// (About › Help & diagnostics › Developer › Frame statistics): how long the app's own thread
// works for each frame, how far apart the frames come and how many come late,
// so one screen can be weighed against another on the console, docked and
// handheld (the visual effects full against lighter, Preferences › Visual
// effects), in logs/frame_stats.txt. This part is plain C++ (no libnx, no UI) for the host
// tests (tests/frame_stats); action/frame_stats_flow runs it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

namespace frame_stats
{

std::string path();   // logs_dir()/frame_stats.txt

// A frame that came this long after the one before is late: more than a
// 60 Hz frame and the next, the console having skipped a vsync.
constexpr uint64_t LATE_US = 20000;

// One second of frames. `cpu_us` is the thread's own running time over the
// frame, `wall_us` the time since the frame before; `draws` and `tris`
// (nanovg's draw calls and triangles, -1 when the build cannot count them)
// are those of the last frame drawn, the same every frame on a still screen.
// `frames` counts the turns of the main loop; with redraw on demand
// (aurore::Application::setRedrawOnDemand) a turn can skip the drawing, so
// `drawn` counts the frames really drawn and `frames - drawn` those skipped.
// `on_demand` says whether that mode was on (-1 when unknown): the statistics
// only watch, they never switch it off.
struct Second
{
    int      frames = 0, drawn = 0;
    int      on_demand = -1;
    uint64_t wall_sum_us = 0, wall_max_us = 0;
    uint64_t cpu_sum_us = 0, cpu_max_us = 0;
    int      late  = 0;
    int      draws = -1, tris = -1;

    // `was_drawn` false: the turn skipped the drawing, its `draws` and `tris`
    // (the last frame drawn's, left in nanovg) are not counted again.
    void add(uint64_t wall_us, uint64_t cpu_us, int draws, int tris, bool was_drawn = true);
    int  skipped() const { return frames - drawn; }
};

// A frame that came this long after the one before is a stall: the screen
// froze for the user, and the file gets a line of its own for it.
constexpr uint64_t STALL_US = 100000;

// One line (ending in "\n") for a stall: "<stamp>  <mode> <size>  <screen>  stall
// frame <ms> ms  cpu <ms> ms  scopes <ms> ms [<what ran>]  other <ms> ms":
// `scopes` is what the timers (perf::Timed) of the frame covered, `other` the
// rest of the frame, drawing, the system and waits; a cpu well under the frame
// says the thread waited (the SD card, the network) rather than worked.
std::string stall_line(const std::string& stamp, const std::string& mode, const std::string& size,
                       const std::string& screen, uint64_t wall_us, uint64_t cpu_us, double scopes_ms,
                       const std::string& scopes);

// Where one turn of the main loop went, as Aurore's Profiler measures it.
struct Phases
{
    uint64_t events_us = 0, input_us = 0, update_us = 0, layout_us = 0, draw_us = 0, flush_us = 0, swap_us = 0;
    unsigned layouts = 0, views = 0;   // layout passes, and the views they gave a new layout
};

// What a frozen turn of the main loop did (for the log, no "\n"): "turn of
// <ms> ms: worked <ms>, waited <ms>; events <ms> input <ms> update <ms> layout
// <ms> (<n> passes, <n> views) draw <ms> flush <ms> swap <ms>". `cpu_us` is the
// thread's own running time: the rest of the turn it waited (the SD card, a
// lock, another thread on its core), which no timer of the app's work says.
std::string turn_line(uint64_t wall_us, uint64_t cpu_us, const Phases& p);

// The first line of the file: what the columns are.
std::string header();

// One line (ending in "\n"): "<stamp>  <mode> <size>  <screen>  <fps> fps
// cpu <mean> ms (max <max>)  frame <mean> ms (max <max>)  late <n>  drawn <n>
// skipped <n>  draws <n>  tris <n>  on-demand <on|off|->", draws and tris "-" when unknown; "no frame" for a second without
// any (the app in the background).
std::string line(const std::string& stamp, const std::string& mode, const std::string& size,
                 const std::string& screen, const Second& s);

}   // namespace frame_stats
