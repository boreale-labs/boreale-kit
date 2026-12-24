// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/perf.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstring>
#include <format>
#include <mutex>
#include <optional>
#include <vector>

namespace perf
{

namespace
{
using Clock = std::chrono::steady_clock;

struct Entry
{
    const char* what;
    unsigned long count;
    double total_ms;
    double self_ms;
    double max_ms;
    double last_ms;
};

struct Kid
{
    const char* what = nullptr;
    double      ms   = 0;
};
constexpr int KIDS = 3;   // the biggest children kept per scope

// A run in progress on this thread.
struct Open
{
    const char*       what;
    Clock::time_point start;
    double            kids_ms;   // the time of its children, taken off its own
    Kid               kid[KIDS];
};
constexpr int MAX_DEPTH = 16;

struct Stack
{
    Open open[MAX_DEPTH];
    int  depth = 0;   // may pass MAX_DEPTH: the scopes beyond are counted, not kept
};

// A finished outermost scope of this thread, for the frame's line.
struct Done
{
    const char* what;
    double      ms;
    Kid         kid;
};
constexpr size_t MAX_DONE = 32;

thread_local Stack            t_stack;
thread_local std::vector<Done> t_done;
thread_local bool             t_ui     = false;   // the thread that started the watch
thread_local int              t_thread = -1;   // numbered in the order threads first log a slow run

struct Slow
{
    double      at_ms;   // since the first record
    int         thread;
    double      total_ms, self_ms;
    std::string stack;   // "a > b" the scopes it ran in, outermost first
    std::string kids;    // "x 12.3, y 4.5"
    const char* what;
};
constexpr size_t MAX_SLOW = 20;

// Recorded from the UI thread and the background ones (the games check).
std::mutex         s_lock;
std::vector<Entry> s_entries;
std::vector<Slow>  s_slow;   // a ring once full: s_slow_next is the oldest
size_t             s_slow_next = 0;
int                s_threads   = 0;
std::atomic<double> s_slow_ms{ 50.0 };
Clock::time_point  s_origin;
bool               s_origin_set = false;
unsigned long      s_left_out   = 0;   // runs of a kind that came once MAX_KINDS were known

// The UI thread's stack for the watch, written by it alone (only while the
// watch runs), read by the watch thread: pointers to string literals.
std::atomic<const char*> g_ui_what[MAX_DEPTH];
std::atomic<int>         g_ui_depth{ 0 };
std::atomic<long long>   g_beat_ns{ 0 };   // steady clock, 0 before the first beat
std::atomic<long long>   g_resumed_ns{ 0 };   // the last beat that came freeze_ms or more after the one before
std::atomic<int>         g_freeze_ms{ 0 };
std::atomic<bool>        g_watching{ false };
std::atomic<int>         g_applets{ 0 };      // SystemApplet scopes open
std::atomic<bool>        g_loading{ false };   // the loading scene: its freezes are told, not counted
std::thread              s_watch;
int                      s_freezes = 0, s_freeze_limit_ms = 0;   // under s_lock
double                   s_freeze_max_ms = 0;
// The freeze going on, as the watch last saw it.
struct Frozen
{
    double      ms;
    bool        loading;
    std::string stack;   // the timers the UI thread was in when it was first seen
};
std::optional<Frozen> s_frozen;   // under s_lock

long long now_ns() { return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count(); }

double ms_of(long long ns) { return (double)ns / 1e6; }

void add_slow_locked(Slow&& ev)
{
    if (s_slow.size() < MAX_SLOW) s_slow.push_back(std::move(ev));
    else {
        s_slow[s_slow_next] = std::move(ev);
        s_slow_next         = (s_slow_next + 1) % MAX_SLOW;
    }
}

Slow slow_of(const Frozen& f, const char* what)
{
    const double at = s_origin_set ? std::chrono::duration<double, std::milli>(Clock::now() - s_origin).count() : 0.0;
    return { at, 0, f.ms, f.ms, f.stack, "", what };
}

// "[counted]" or "[loading]": the desktop smoke tests fail on the first and
// read nothing in the second.
std::string where_of(const Frozen& f) { return std::format("[{}], in: {}", f.loading ? "loading" : "counted", f.stack); }

// The four steps of a freeze, on the watch's thread. It counts from the first
// look that sees it, so freeze_summary() is right even while it lasts.
void freeze_seen(double ms)
{
    const int   depth = std::min(g_ui_depth.load(std::memory_order_acquire), MAX_DEPTH);
    std::string stack;
    for (int i = 0; i < depth; i++) {
        const char* w = g_ui_what[i].load(std::memory_order_relaxed);
        stack += std::format("{}{}", i ? " > " : "", w ? w : "?");
    }
    if (stack.empty()) stack = "no timed scope";
    std::lock_guard<std::mutex> lock(s_lock);
    s_frozen = Frozen{ ms, g_loading.load(std::memory_order_relaxed), std::move(stack) };
    if (s_frozen->loading) return;
    s_freezes++;
    s_freeze_max_ms = std::max(s_freeze_max_ms, ms);
}

void freeze_lasts(double ms)
{
    std::lock_guard<std::mutex> lock(s_lock);
    if (!s_frozen) return;   // reset() in the middle of a freeze
    s_frozen->ms = ms;
    if (!s_frozen->loading) s_freeze_max_ms = std::max(s_freeze_max_ms, ms);
}

std::string freeze_stuck()
{
    std::lock_guard<std::mutex> lock(s_lock);
    if (!s_frozen) return {};
    return std::format("still frozen after {:.0f} ms, no frame yet {}", s_frozen->ms, where_of(*s_frozen));
}

std::string freeze_over()
{
    std::lock_guard<std::mutex> lock(s_lock);
    if (!s_frozen) return {};
    if (s_threads == 0) s_threads = 1;
    add_slow_locked(slow_of(*s_frozen, "FROZEN (UI thread)"));
    const std::string text = std::format("frozen for {:.0f} ms {}", s_frozen->ms, where_of(*s_frozen));
    s_frozen.reset();
    return text;
}

void add_locked(const char* what, double total_ms, double self_ms)
{
    for (Entry& e : s_entries)
        if (e.what == what || std::strcmp(e.what, what) == 0) {
            e.count++;
            e.total_ms += total_ms;
            e.self_ms += self_ms;
            if (total_ms > e.max_ms) e.max_ms = total_ms;
            e.last_ms = total_ms;
            return;
        }
    if (s_entries.size() < MAX_KINDS) s_entries.push_back({ what, 1, total_ms, self_ms, total_ms, total_ms });
    else s_left_out++;
}

void note_kid(Kid* kids, const char* what, double ms)
{
    // Keeps the biggest KIDS, biggest first; a repeat of one kind adds up.
    for (int i = 0; i < KIDS; i++)
        if (kids[i].what && (kids[i].what == what || std::strcmp(kids[i].what, what) == 0)) {
            kids[i].ms += ms;
            what = kids[i].what;
            ms   = kids[i].ms;
            for (int j = i; j > 0 && kids[j].ms > kids[j - 1].ms; j--) std::swap(kids[j], kids[j - 1]);
            return;
        }
    int at = KIDS - 1;
    if (kids[at].what && kids[at].ms >= ms) return;
    kids[at] = { what, ms };
    for (int j = at; j > 0 && kids[j].ms > kids[j - 1].ms; j--) std::swap(kids[j], kids[j - 1]);
}

std::string kids_text(const Kid* kids)
{
    std::string out;
    for (int i = 0; i < KIDS && kids[i].what; i++) out += std::format("{}{} {:.1f}", i ? ", " : "", kids[i].what, kids[i].ms);
    return out;
}
}   // namespace

void record(const char* what, double ms)
{
    if (!enabled()) return;
    std::lock_guard<std::mutex> lock(s_lock);
    add_locked(what, ms, ms);
}

void set_slow_ms(double ms) { s_slow_ms.store(ms, std::memory_order_relaxed); }
double slow_ms() { return s_slow_ms.load(std::memory_order_relaxed); }

namespace detail
{
void enter(const char* what)
{
    Stack& s = t_stack;
    if (s.depth < MAX_DEPTH) s.open[s.depth] = { what, Clock::now(), 0.0, {} };
    if (t_ui && s.depth < MAX_DEPTH) g_ui_what[s.depth].store(what, std::memory_order_relaxed);
    s.depth++;
    if (t_ui) g_ui_depth.store(s.depth, std::memory_order_release);
}

void leave()
{
    const auto now = Clock::now();
    Stack&     s   = t_stack;
    if (s.depth <= 0) return;   // reset() in the middle of a scope
    const int  at = --s.depth;
    if (t_ui) g_ui_depth.store(s.depth, std::memory_order_release);
    if (at >= MAX_DEPTH) return;   // too deep to have been kept
    const Open o     = s.open[at];
    const double total = std::chrono::duration<double, std::milli>(now - o.start).count();
    const double self  = std::max(0.0, total - o.kids_ms);

    Open* parent = at > 0 ? &s.open[at - 1] : nullptr;
    if (parent) {
        parent->kids_ms += total;
        note_kid(parent->kid, o.what, total);
    } else {
        if (t_done.size() < MAX_DONE) t_done.push_back({ o.what, total, o.kid[0] });
    }

    if (!enabled()) return;
    const bool slow = total >= slow_ms();
    std::string stack;
    if (slow)
        for (int i = 0; i < at; i++) stack += std::format("{}{}", i ? " > " : "", s.open[i].what);
    std::lock_guard<std::mutex> lock(s_lock);
    add_locked(o.what, total, self);
    if (!slow) return;
    if (!s_origin_set) {
        s_origin     = o.start;
        s_origin_set = true;
    }
    if (t_thread < 0) t_thread = s_threads++;
    Slow ev{ std::chrono::duration<double, std::milli>(now - s_origin).count(), t_thread, total, self, std::move(stack),
             kids_text(o.kid), o.what };
    add_slow_locked(std::move(ev));
}
}   // namespace detail

SystemApplet::SystemApplet() { g_applets.fetch_add(1, std::memory_order_release); }
SystemApplet::~SystemApplet() { g_applets.fetch_sub(1, std::memory_order_release); }

void beat()
{
    if (!g_watching.load(std::memory_order_relaxed)) return;
    const long long now = now_ns(), before = g_beat_ns.load(std::memory_order_relaxed);
    // Kept for the watch, whose next look comes after more beats.
    if (before != 0 && ms_of(now - before) >= g_freeze_ms.load(std::memory_order_relaxed))
        g_resumed_ns.store(now, std::memory_order_relaxed);
    g_beat_ns.store(now, std::memory_order_release);
}

void set_loading(bool on) { g_loading.store(on, std::memory_order_relaxed); }

int freeze_count()
{
    std::lock_guard<std::mutex> lock(s_lock);
    return s_freezes;
}

std::string freeze_summary()
{
    std::lock_guard<std::mutex> lock(s_lock);
    return std::format("freezes: {} longest_ms: {:.0f} limit_ms: {}", s_freezes, s_freeze_max_ms, s_freeze_limit_ms);
}

void start_watch(FreezeHook hook, int freeze_ms, int poll_ms, WatchHost host)
{
    if (g_watching.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(s_lock);
        s_freeze_limit_ms = freeze_ms;
    }
    t_ui = true;
    g_ui_depth.store(t_stack.depth, std::memory_order_release);
    g_beat_ns.store(0);
    g_resumed_ns.store(0);
    g_freeze_ms.store(freeze_ms);
    s_watch = std::thread([hook, freeze_ms, poll_ms, host] {
        const bool   ahead   = host.run_ahead && host.run_ahead();
        const double late_ms = ahead ? freeze_ms : std::max(freeze_ms, LATE_UNSURE_MS);
        long long look   = now_ns();   // the last look
        long long rested = look;       // and its end: the console may be slow to answer in_focus
        long long since  = 0;          // nothing before this counts: the last look asleep or in the background
        long long last_beat = 0;
        long long frozen    = 0;       // the beat of the freeze going on, 0 without one
        double    lasted    = 0;       // its length, the time asleep and in the background off it
        bool      stuck     = false;   // told as lasting
        // The hook is called off the lock: it writes to the SD card.
        const auto tell = [hook](const std::string& text) {
            if (hook && !text.empty()) hook(text);
        };
        // One look more once stopped: stop_watch's beat ends the freeze going on.
        for (bool last = false; !last;) {
            last = !g_watching.load(std::memory_order_acquire);
            if (!last) std::this_thread::sleep_for(std::chrono::milliseconds(poll_ms));
            // The beat before the clock: a sleep between the two makes this look late.
            const long long beat = g_beat_ns.load(std::memory_order_acquire);
            const long long now  = now_ns();
            bool away = ms_of(now - rested) - poll_ms >= late_ms;
            // Asked only when no frame came since the last look.
            if (!away) away = g_applets.load(std::memory_order_acquire) > 0;
            if (!away && beat != 0 && beat == last_beat && host.in_focus) away = !host.in_focus();
            if (away) since = now;
            if (frozen != 0 && beat != frozen) {
                const long long resumed = g_resumed_ns.load(std::memory_order_relaxed);
                if (!away) lasted += ms_of((resumed > frozen ? resumed : beat) - look);
                frozen = 0;
                freeze_lasts(lasted);
                tell(freeze_over());
            } else if (frozen != 0) {
                if (!away) lasted += ms_of(now - look);
                freeze_lasts(lasted);
                if (!stuck && lasted >= STUCK_MS) {
                    stuck = true;
                    tell(freeze_stuck());
                }
            } else if (beat != 0 && ms_of(now - std::max(beat, since)) >= freeze_ms) {
                frozen = beat;
                lasted = ms_of(now - std::max(beat, since));
                stuck  = false;
                freeze_seen(lasted);
            }
            last_beat = beat;
            look      = now;
            rested    = now_ns();
        }
    });
}

void stop_watch()
{
    beat();   // the UI thread is back: a freeze going on is told with its length
    if (!g_watching.exchange(false)) return;
    if (s_watch.joinable()) s_watch.join();
    g_beat_ns.store(0);
}

FrameScopes take_frame()
{
    FrameScopes out;
    for (const Done& d : t_done) {
        out.covered_ms += d.ms;
        out.text += std::format("{}{} {:.1f}", out.text.empty() ? "" : ", ", d.what, d.ms);
        if (d.kid.what) out.text += std::format(" ({} {:.1f})", d.kid.what, d.kid.ms);
    }
    t_done.clear();
    return out;
}

std::string report()
{
    std::lock_guard<std::mutex> lock(s_lock);
    std::string out = "=== timings (ms) ===\n";
    if (s_freeze_limit_ms > 0)
        out += std::format("  freezes (UI thread, >= {} ms, loading scene apart): {}{}\n", s_freeze_limit_ms, s_freezes,
                           s_freezes ? std::format(", longest seen {:.0f} ms", s_freeze_max_ms) : std::string());
    if (s_entries.empty() && s_slow.empty() && !s_frozen) return out + (enabled() ? "(none yet)\n" : "(off: developer mode only)\n");
    out += std::format("  {:<28} {:>6} {:>9} {:>9} {:>9} {:>9}\n", "", "runs", "average", "longest", "last", "own avg");
    for (const Entry& e : s_entries) {
        const double n = (double)e.count;
        out += std::format("  {:<28} {:>6} {:9.1f} {:9.1f} {:9.1f} {:9.1f}\n", e.what, e.count, e.total_ms / n, e.max_ms,
                           e.last_ms, e.self_ms / n);
    }
    if (s_left_out > 0)
        out += std::format("  ({} run(s) of other work not listed: only the first {} kinds are)\n", s_left_out, MAX_KINDS);
    if (!s_slow.empty() || s_frozen) {
        out += std::format("=== slow runs (>= {:.0f} ms, last {}, oldest first) ===\n", slow_ms(), MAX_SLOW);
        // The ring's oldest first: from s_slow_next once it is full.
        const auto add = [&out](const Slow& e) {
            out += std::format("  +{:.0f} ms  t{}  {}{}{}  {:.1f} (own {:.1f})", e.at_ms, e.thread, e.stack,
                               e.stack.empty() ? "" : " > ", e.what, e.total_ms, e.self_ms);
            if (!e.kids.empty()) out += "  [" + e.kids + "]";
            out += "\n";
        };
        for (size_t i = 0; i < s_slow.size(); i++) add(s_slow[(s_slow_next + i) % s_slow.size()]);
        if (s_frozen) add(slow_of(*s_frozen, "FROZEN (UI thread, no frame yet)"));
    }
    return out;
}

void reset()
{
    std::lock_guard<std::mutex> lock(s_lock);
    s_entries.clear();
    s_left_out = 0;
    s_slow.clear();
    s_slow_next  = 0;
    s_threads    = 0;
    s_freezes    = 0;
    s_freeze_limit_ms = 0;
    s_freeze_max_ms = 0;
    s_frozen.reset();
    s_origin_set = false;
    t_stack.depth = 0;
    t_done.clear();
    t_thread = -1;
}

}   // namespace perf
