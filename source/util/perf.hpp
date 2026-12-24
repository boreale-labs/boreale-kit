// perf — a profiler for developer mode: how long the slow work of the screens
// takes on this console, and where a slow frame went. Scopes nest (a tab
// refresh holding a list build holding a games check): each keeps its count,
// average, longest and last time, and its own time (without its children), in
// the diagnostic report's "timings" section. A scope past slow_ms() is also
// kept in a short journal with the stack it ran in and its biggest children,
// and the frame statistics ask for the scopes of each late frame
// (take_frame), so a report from a console says where the time goes and why
// a screen froze (the desktop simulation's figures are a PC's).
// Off (the default) a timer reads one flag: no clock, no lock, no memory.
// Plain C++ so the host tests can run it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <cstddef>
#include <string>

namespace perf
{

// Off until the app turns it on (set_enabled, from developer mode): off, a
// timer reads no clock, takes no lock and records nothing.
inline std::atomic<bool> g_enabled{ false };
inline void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }
inline bool enabled() { return g_enabled.load(std::memory_order_relaxed); }

// Adds one run of `what` (a string literal: kept by its address) that took
// `ms`, all of it its own time.
void record(const char* what, double ms);

// A scope this long (or longer) goes to the journal of slow runs.
void   set_slow_ms(double ms);
double slow_ms();

namespace detail
{
void enter(const char* what);
void leave();
}   // namespace detail

// Times the scope it lives in as one run of `what` (a string literal), under
// the scope of this thread it is in, if any.
class Timed
{
public:
    explicit Timed(const char* what) : on_(enabled())
    {
        if (on_) detail::enter(what);
    }
    ~Timed()
    {
        if (on_) detail::leave();
    }
    Timed(const Timed&) = delete;
    Timed& operator=(const Timed&) = delete;

private:
    bool on_;
};

// The UI thread waits in a system applet the app opened (the PIN screen, the
// keyboard) for as long as it lives: no freeze, whatever the console answers
// about who has the screen. That answer comes late at both ends (the applet
// opening, then closing), hundreds of milliseconds the freeze watch would
// count. Around the call that opens the applet, and nothing else.
class SystemApplet
{
public:
    SystemApplet();
    ~SystemApplet();
    SystemApplet(const SystemApplet&) = delete;
    SystemApplet& operator=(const SystemApplet&) = delete;
};

// What this thread ran since the last call, outermost scopes only: the total
// time of those scopes, and a line, "<name> <ms> (<biggest child> <ms>), …".
// Both empty when nothing ran. Called once a frame by the main loop.
struct FrameScopes
{
    double      covered_ms = 0;
    std::string text;
};
FrameScopes take_frame();

// The freeze watch (developer mode, or a desktop simulator run with
// <APP_ENV>_SIM_FREEZE_WATCH set, for the smoke scenarios; a thread of its own started here and
// stopped by stop_watch): the thread that calls start_watch is the UI's; its
// timers publish their stack, the main loop beats once a frame, and a beat
// missing for freeze_ms is a freeze. Once it is over, the watch tells how long
// it lasted and what the UI was in when it was first seen (the stack of timers,
// or none), in the journal and to the hook (the app writes it to the SD card).
// A freeze still going on after STUCK_MS is told then too, once: it may never
// end, and the app be closed before its length is known.
// The loop sleeps `poll_ms` between looks and reads only atomics.
// The console asleep is no freeze: every thread stops, the clock goes on. The
// watch knows it by its own look coming late, and counts again from the wake,
// so a screen that hangs right after it is still told. Nor is the time without
// the screen: the HOME menu, or a system applet the app opened (the PIN screen,
// the keyboard), whose call holds the UI thread until it closes. Either one in
// the middle of a freeze already seen is taken off its length. A call that opens
// an applet is also marked by the app (SystemApplet), its opening and its
// closing being time with the screen for the console.
using FreezeHook = void (*)(const std::string& line);
// What the watch asks of the console, both on its own thread (perf stays plain C++).
struct WatchHost
{
    // Puts the watch ahead of the UI thread, once as it starts. True when done:
    // a late look can then only be a sleep. Without it, a UI thread busy on
    // the same core holds the watch back too, and only a look
    // LATE_UNSURE_MS late is taken for a sleep.
    bool (*run_ahead)() = nullptr;
    // The app has the screen; asked at each look when no frame came since the
    // one before. The UI thread is then likely held in a call, so this must be
    // the console's answer now, not one that thread keeps up to date. Without
    // it, always.
    bool (*in_focus)() = nullptr;
};
constexpr int LATE_UNSURE_MS = 5000;
constexpr int STUCK_MS       = 2000;
void start_watch(FreezeHook hook, int freeze_ms = 250, int poll_ms = 50, WatchHost host = {});
// The loading scene (the app sets it while the loading screen shows): its
// freezes are still told, but not counted in the report.
void set_loading(bool on);
// Freezes counted since the watch began (the report says them: "freezes: N"),
// so a run is read without opening the journal.
int freeze_count();
// One line a script reads: "freezes: <n> longest_ms: <ms> limit_ms: <ms>"
// (the loading scene apart). The desktop smoke tests fail when n is not 0.
std::string freeze_summary();
void stop_watch();   // from the UI thread
void beat();   // once a frame, from the UI thread

// The report's section: one line per kind of work, in the order first seen
// (with how many runs were left out once MAX_KINDS are known), then the journal
// of slow runs.
constexpr size_t MAX_KINDS = 128;
std::string report();

// Forgets every run, the journal and this thread's pending scopes (the tests).
void reset();

}   // namespace perf
