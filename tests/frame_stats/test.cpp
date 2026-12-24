// Host tests for source/util/frame_stats.cpp: one second of frames summed
// (mean and maximum, the late ones counted, the frames drawn against skipped by
// redraw on demand, the last frame drawn's draw counts),
// its line (milliseconds to one decimal, "-" for counts the build lacks) and
// the line of a second without a frame.
#include "check.h"
#include <string>

#include "util/frame_stats.hpp"

int main()
{
    frame_stats::Second s;
    CHECK(s.frames == 0 && s.draws == -1 && s.tris == -1);
    s.add(16667, 3200, 93, 2300);
    s.add(16666, 5100, 93, 2300);
    s.add(33333, 2800, 174, 6600);   // a skipped vsync
    CHECK(s.frames == 3 && s.drawn == 3 && s.skipped() == 0 && s.on_demand == -1);
    CHECK(s.wall_sum_us == 66666 && s.wall_max_us == 33333);
    CHECK(s.cpu_sum_us == 11100 && s.cpu_max_us == 5100);
    CHECK(s.late == 1);
    CHECK(s.draws == 174 && s.tris == 6600);

    const std::string l = frame_stats::line("2026-10-11 14:03:12", "docked", "1920x1080", "tab/cadran", s);
    CHECK(l == "2026-10-11 14:03:12  docked 1920x1080  tab/cadran  3 fps  cpu 3.7 ms (max 5.1)  "
               "frame 22.2 ms (max 33.3)  late 1  drawn 3 skipped 0  draws 174  tris 6600  on-demand -\n");

    // Redraw on demand: the turns that drew nothing are skipped, not drawn; their
    // draw counts (the last frame drawn's, left in nanovg) are not taken again.
    frame_stats::Second d;
    d.on_demand = 1;
    d.add(16667, 4000, 1700, 30000);          // drawn
    for (int i = 0; i < 58; i++) d.add(16667, 300, 1700, 30000, false);
    d.add(16667, 4100, 220, 5000);            // drawn
    CHECK(d.frames == 60 && d.drawn == 2 && d.skipped() == 58);
    CHECK(d.draws == 220 && d.tris == 5000);
    CHECK(frame_stats::line("2026-10-11 14:03:11", "docked", "1920x1080", "tab/today", d)
          == "2026-10-11 14:03:11  docked 1920x1080  tab/today  60 fps  cpu 0.4 ms (max 4.1)  "
             "frame 16.6 ms (max 16.6)  late 0  drawn 2 skipped 58  draws 220  tris 5000  on-demand on\n");
    // Nothing drawn in the second: no counts of its own, never the stale ones.
    frame_stats::Second z;
    z.on_demand = 1;
    for (int i = 0; i < 60; i++) z.add(16667, 200, 1700, 30000, false);
    CHECK(z.drawn == 0 && z.skipped() == 60 && z.draws == -1 && z.tris == -1);

    // The build without nanovg's counters: "-", never a figure of its own.
    frame_stats::Second u;
    for (int i = 0; i < 60; i++) u.add(16667, 900, -1, -1);
    const std::string m = frame_stats::line("2026-10-11 14:03:13", "handheld", "1280x720", "tab/dashboard", u);
    CHECK(m == "2026-10-11 14:03:13  handheld 1280x720  tab/dashboard  60 fps  cpu 0.9 ms (max 0.9)  "
               "frame 16.6 ms (max 16.6)  late 0  drawn 60 skipped 0  draws -  tris -  on-demand -\n");

    // No frame in the second (the app was in the background).
    CHECK(frame_stats::line("2026-10-11 14:03:14", "desktop", "1280x720", "tab/dashboard", frame_stats::Second())
          == "2026-10-11 14:03:14  desktop 1280x720  tab/dashboard  no frame\n");

    // A stall: the frame, the thread's own time, what the timers covered, the rest.
    CHECK(frame_stats::stall_line("2026-10-11 14:03:15", "docked", "1920x1080", "tab/history", 180000, 12000, 150.0,
                                  "history list 150.0 (rows 120.0)")
          == "2026-10-11 14:03:15  docked 1920x1080  tab/history  stall frame 180.0 ms  cpu 12.0 ms  scopes 150.0 ms "
             "[history list 150.0 (rows 120.0)]  other 30.0 ms\n");
    // Nothing timed: no brackets, the whole frame is "other".
    CHECK(frame_stats::stall_line("2026-10-11 14:03:16", "docked", "1920x1080", "tab/history", 250000, 240000, 0.0, "")
          == "2026-10-11 14:03:16  docked 1920x1080  tab/history  stall frame 250.0 ms  cpu 240.0 ms  scopes 0.0 ms  "
             "other 250.0 ms\n");
    CHECK(frame_stats::STALL_US > frame_stats::LATE_US);

    // A frozen turn of the loop: worked or waited, and in which phase.
    const frame_stats::Phases p{ .events_us = 100, .input_us = 2000, .update_us = 250000, .layout_us = 12000, .draw_us = 30000,
                                 .flush_us = 4000, .swap_us = 1000, .layouts = 3, .views = 420 };
    CHECK(frame_stats::turn_line(299100, 119100, p)
          == "turn of 299.1 ms: worked 119.1, waited 180.0; events 0.1 input 2.0 update 250.0 layout 12.0 (3 passes, 420 views) "
             "draw 30.0 flush 4.0 swap 1.0");
    CHECK(frame_stats::turn_line(300000, 300100, {}).starts_with("turn of 300.0 ms: worked 300.1, waited 0.0;"));

    CHECK(frame_stats::header().rfind("# KitTest frame statistics", 0) == 0);
    CHECK(frame_stats::header().find("on-demand") != std::string::npos);
    CHECK(frame_stats::path().size() > std::string("/frame_stats.txt").size());
    return CHECK_DONE("frame statistics assertions passed");
}
