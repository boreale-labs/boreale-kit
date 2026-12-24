// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/frame_stats_flow.hpp"

#include "action/caches_flow.hpp"

#include <atomic>
#include <format>
#include <aurore.hpp>
#include <aurore/core/profiler.hpp>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

#ifdef __SWITCH__
#include <switch.h>
#else
#include <ctime>
#endif

#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/effects.hpp>

#include "kit_app.hpp"
#include "kit_text.hpp"
#include "core/local_time.h"
#include "core/platform.h"
#include "core/sim_env.h"
#include "ui/ui.hpp"
#include "kit_settings.hpp"
#include "util/perf.hpp"
#include "util/frame_stats.hpp"
#include "util/paths.hpp"

namespace frame_stats_flow
{

namespace
{
// A frame this long after the one before is not a frame but a pause (the
// app in the background, a dialog of the system): the second starts over.
constexpr uint64_t PAUSE_US = 2000000;
// The UI thread held this long is a freeze (perf::start_watch).
constexpr int FREEZE_MS = 250;

bool                s_running = false;
std::atomic<bool>   s_warned{ false };   // one log line when the SD card refuses, not one a second
uint64_t            s_last_wall_us = 0, s_last_cpu_us = 0, s_second_start_us = 0;
uint64_t            s_last_drawn = 0;   // aurore's count of frames drawn at the last sample
frame_stats::Second s_second;
std::string         s_screen = "?";
std::string         s_last;

uint64_t wall_us()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// This thread's own running time, in microseconds.
uint64_t cpu_us()
{
#ifdef __SWITCH__
    // The kernel's count of the ticks spent on this thread, on every core:
    // InfoType_ThreadTickCount (25) on 13.0.0+, its deprecated id before.
    static u32 s_id = 25;
    u64 ticks = 0;
    if (R_FAILED(svcGetInfo(&ticks, s_id, CUR_THREAD_HANDLE, (u64)-1))) {
        if (s_id != 0xF0000002) {
            s_id = 0xF0000002;
            if (R_SUCCEEDED(svcGetInfo(&ticks, s_id, CUR_THREAD_HANDLE, (u64)-1))) return armTicksToNs(ticks) / 1000;
        }
        return 0;
    }
    return armTicksToNs(ticks) / 1000;
#elif defined(CLOCK_THREAD_CPUTIME_ID)
    struct timespec ts {};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
#else
    return 0;
#endif
}

std::string mode()
{
#ifdef __SWITCH__
    std::string m = appletGetOperationMode() == AppletOperationMode_Handheld ? "handheld" : "docked";
#else
    std::string m = "desktop";
#endif
    // The glow turned off (Developer): its cost is the difference; the
    // lighter effects off the dock (ui/effects) leave it out too, and
    // Reduced motion keeps it still.
    if (!kit_settings::get().look.glow) m += "-noglow";
    else if (effects::light()) m += "-light";
    else if (effects::reduced()) m += "-reduced";
    return m;
}

std::string stamp()
{
    u64 posix = 0;
    LocalTime l {};
    if (!time_local_now(&posix, &l)) return "?";
    return std::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}", (int)l.year, (int)l.month, (int)l.day,
                       (int)l.hour, (int)l.minute, (int)l.second);
}

void begin_second(uint64_t now)
{
    s_second          = frame_stats::Second();
    s_second_start_us = now;
}

// Appends `text` to the file (created 0644, as util/pt_log.cpp), `fresh`
// starting it over. Off the UI thread (ui::write_later): a slow SD card must
// not hold the frames being measured.
void write(const std::string& text, bool fresh)
{
    ui::write_later("frame_stats", [text, fresh]() {
        paths::ensure_dir(paths::logs_dir());
        const int fd = ::open(frame_stats::path().c_str(), O_WRONLY | O_CREAT | (fresh ? O_TRUNC : O_APPEND), 0644);
        FILE* f = fd < 0 ? nullptr : ::fdopen(fd, fresh ? "w" : "a");
        if (!f) {
            if (fd >= 0) ::close(fd);
            if (!s_warned.exchange(true)) aurore::Logger::warning("frame_stats: cannot write {}", frame_stats::path());
            return;
        }
        std::fputs(text.c_str(), f);
        std::fclose(f);
        s_warned = false;
    });
}

// The freeze watch (perf::start_watch) tells from its own thread: the line goes
// straight to the file (a few a minute at most), the write queue being the UI's.
void on_freeze(const std::string& text)
{
    aurore::Logger::warning("perf: {}", text);
    if (!s_running) return;
    const int fd = ::open(frame_stats::path().c_str(), O_WRONLY | O_APPEND, 0644);
    if (fd < 0) return;
    const std::string l = stamp() + "  FROZEN " + text + "\n";
    if (::write(fd, l.data(), l.size()) < 0) { /* the log line above is the record */ }
    ::close(fd);
}

// The same freeze, from the loop's side: whether that turn worked or waited, and
// in which phase, which the watch cannot know. The turn is Aurore's, so one held
// by a system applet (the keyboard, the HOME menu) is told too: it only waited.
void on_turn()
{
    static uint64_t               before = 0;
    const uint64_t                cpu = cpu_us(), worked = before == 0 || cpu < before ? 0 : cpu - before;
    const aurore::FrameProfile&   f = aurore::Profiler::getLastFrame();
    before = cpu;
    if (f.total < FREEZE_MS * 1000) return;
    aurore::Logger::info("perf: {} [{}]", frame_stats::turn_line((uint64_t)f.total, worked,
                                                                  { .events_us = (uint64_t)f.events, .input_us = (uint64_t)f.input,
                                                                    .update_us = (uint64_t)f.update, .layout_us = (uint64_t)f.layout,
                                                                    .draw_us = (uint64_t)f.draw, .flush_us = (uint64_t)f.flush,
                                                                    .swap_us = (uint64_t)f.swap, .layouts = f.layouts, .views = f.viewsLaidOut }),
                         s_screen);
}

// Aurore's profiler, on with the watch (a few clock reads a turn).
void measure_turns(bool on)
{
    static bool s_measuring = false;
    static aurore::Event<>::Subscription s_turns;
    if (on == s_measuring) return;
    s_measuring = on;
    aurore::Profiler::setEnabled(on);
    if (on) s_turns = aurore::Profiler::getFrameEvent()->subscribe(on_turn);
    else aurore::Profiler::getFrameEvent()->unsubscribe(s_turns);
}

void flush()
{
    const std::string size = std::format("{}x{}", aurore::Application::windowWidth, aurore::Application::windowHeight);
    s_second.on_demand     = aurore::Application::isRedrawOnDemand() ? 1 : 0;
    const std::string l    = frame_stats::line(stamp(), mode(), size, s_screen, s_second);
    s_last = l.substr(0, l.size() - 1);
    aurore::Logger::verbose("frame_stats: {}", s_last);
    write(l, false);
}

void start()
{
    if (s_running) return;
    // Begun afresh: the file holds this run alone.
    write(frame_stats::header() + std::format("# {} {}  redraw on demand {}\n", APP_NAME, app::version(),
                                              aurore::Application::isRedrawOnDemand() ? "on" : "off"),
          true);
    aurore::Logger::info("frame_stats: recording to {} (redraw on demand {}, left as it is)", frame_stats::path(),
                         aurore::Application::isRedrawOnDemand() ? "on" : "off");
    s_running      = true;
    s_last_wall_us = 0;
    s_last.clear();
}
}   // namespace

void apply()
{
    caches_flow::apply();   // the caches counted for the report, in developer mode
    // The freeze watch and the timings: developer mode, or a desktop simulator
    // run that asks for them (<APP_ENV>_SIM_FREEZE_WATCH, read by the smoke
    // scenarios, which then fail on perf::freeze_summary()). Unset, and always
    // on the console (sim_env_flag is false there), nothing changes.
    const bool watch = app::dev_mode() || sim_env_flag(APP_ENV "_SIM_FREEZE_WATCH");
    perf::set_enabled(watch);   // the timings of the diagnostic report
    if (watch)   // from the UI thread: it is the one watched
        perf::start_watch(on_freeze, FREEZE_MS, 50, { .run_ahead = platform_run_ahead_of_main, .in_focus = platform_in_focus_now });
    else perf::stop_watch();
    measure_turns(watch);
    if (app::dev_mode() && kit_settings::get().frame_stats) start();
    else stop();
}

void stop()
{
    if (s_running) aurore::Logger::info("frame_stats: stopped");
    s_running = false;
}

bool running() { return s_running; }

void sample()
{
    perf::beat();
    if (!s_running) return;
    const uint64_t now = wall_us(), cpu = cpu_us();
    if (s_last_wall_us == 0 || now - s_last_wall_us > PAUSE_US) {
        // The first frame, or the one after a pause: nothing to measure yet.
        s_last_wall_us = now;
        s_last_cpu_us  = cpu;
        s_last_drawn   = aurore::Application::getDrawnFrameCount();
        aurore::Logger::debug("frame_stats: second started afresh (first frame, a pause or a new screen: {})", s_screen);
        perf::take_frame();   // what ran before is not this screen's
        begin_second(now);
        return;
    }
    // nanovg's own counters for the frame (Aurore's nvgDebugGetStats).
    int draws = 0, fill = 0, stroke = 0, text = 0;
    nvgDebugGetStats(aurore::Application::getNVGContext(), &draws, &fill, &stroke, &text);
    const uint64_t wall = now - s_last_wall_us;
    // Aurore counts the frames it drew: a turn of the loop that drew nothing
    // (redraw on demand) is a frame skipped, and nanovg's counters are the
    // last frame drawn's.
    const uint64_t drawn_total = aurore::Application::getDrawnFrameCount();
    const bool     was_drawn   = drawn_total != s_last_drawn;
    s_last_drawn               = drawn_total;
    s_second.add(wall, cpu - s_last_cpu_us, draws, fill + stroke + text, was_drawn);
    // A stall gets a line of its own with what the timers saw in the frame,
    // so the file says what the screen froze on.
    const perf::FrameScopes scopes = perf::take_frame();
    if (wall >= frame_stats::STALL_US) {
        const std::string size = std::format("{}x{}", aurore::Application::windowWidth, aurore::Application::windowHeight);
        write(frame_stats::stall_line(stamp(), mode(), size, s_screen, wall, cpu - s_last_cpu_us, scopes.covered_ms,
                                      scopes.text),
              false);
    }
    s_last_wall_us = now;
    s_last_cpu_us  = cpu;
    if (now - s_second_start_us >= 1000000) {
        flush();
        begin_second(now);
    }
}

void set_screen(const std::string& name)
{
    if (name == s_screen) return;
    s_screen = name;
    if (s_running) s_last_wall_us = 0;   // the next frame starts the first second of this screen
}

std::string last() { return s_last; }

std::string screen() { return s_screen; }

}   // namespace frame_stats_flow
