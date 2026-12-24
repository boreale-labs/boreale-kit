// Host tests for source/util/perf.cpp: the diagnostic report's timings.
#include "check.h"
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

#include "util/perf.hpp"

static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static void test_report()
{
    perf::set_enabled(true);
    perf::reset();
    CHECK(perf::report() == "=== timings (ms) ===\n(none yet)\n");
    perf::record("history list", 180.0);
    perf::record("Overview refresh", 12.5);
    perf::record("history list", 20.0);
    // The same text from another literal is the same kind of work.
    const std::string same = "Overview refresh";
    perf::record(same.c_str(), 7.5);
    const std::string r = perf::report();
    CHECK(r.find("=== timings (ms) ===\n") == 0);
    // In the order first seen; the average, the longest and the last.
    CHECK(r.find("  history list                      2     100.0     180.0      20.0     100.0\n") != std::string::npos);
    CHECK(r.find("  Overview refresh                  2      10.0      12.5       7.5      10.0\n") != std::string::npos);
    CHECK(r.find("history list") < r.find("Overview refresh"));
}

static void test_timed()
{
    perf::reset();
    {
        perf::Timed t("a scope");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const std::string r = perf::report();
    const size_t at = r.find("  a scope ");
    REQUIRE(at != std::string::npos);
    double avg = 0;
    unsigned long runs = 0;
    CHECK(std::sscanf(r.c_str() + at, "  a scope %lu %lf", &runs, &avg) == 2);
    CHECK(runs == 1 && avg >= 19.0 && avg < 1000.0);
}

static std::atomic<int> g_told{ 0 };
static std::string g_text;
static std::mutex g_text_lock;
static void on_freeze(const std::string& line)
{
    std::lock_guard<std::mutex> l(g_text_lock);
    g_text = line;
    g_told++;
}

// The frame that ends a freeze, and the time for the watch to see it.
static void end_freeze()
{
    perf::beat();
    sleep_ms(40);
}

static void test_watch()
{
    perf::reset();
    perf::set_enabled(true);
    perf::set_slow_ms(1e9);
    perf::start_watch(on_freeze, 60, 10);
    // A frame loop that keeps beating is never told off.
    for (int i = 0; i < 10; i++) {
        perf::beat();
        sleep_ms(10);
    }
    CHECK(g_told == 0);
    // A hang inside two timers: counted while it lasts, told once it is over,
    // with the stack it was seen in.
    perf::beat();
    {
        perf::Timed a("tab refresh");
        perf::Timed b("games check");
        sleep_ms(200);
        CHECK(g_told == 0);
        CHECK(perf::freeze_count() == 1);
        CHECK(perf::report().find("tab refresh > games check > FROZEN (UI thread, no frame yet)") != std::string::npos);
    }
    end_freeze();
    CHECK(g_told == 1);
    {
        std::lock_guard<std::mutex> l(g_text_lock);
        CHECK(g_text.find("in: tab refresh > games check") != std::string::npos);
        CHECK(g_text.find("[counted]") != std::string::npos);
    }
    CHECK(perf::report().find("tab refresh > games check > FROZEN (UI thread)") != std::string::npos);
    CHECK(perf::report().find("no frame yet") == std::string::npos);
    CHECK(perf::freeze_count() == 1);
    CHECK(perf::freeze_summary().find("freezes: 1 longest_ms: ") == 0);
    CHECK(perf::report().find("loading scene apart): 1, longest seen") != std::string::npos);
    // A hang in no timer: says so.
    perf::beat();
    sleep_ms(200);
    end_freeze();
    CHECK(g_told == 2);
    CHECK(perf::freeze_count() == 2);
    // A freeze in the loading scene is told, not counted.
    perf::set_loading(true);
    perf::beat();
    sleep_ms(200);
    end_freeze();
    perf::set_loading(false);
    CHECK(g_told == 3);
    CHECK(perf::freeze_count() == 2);
    {
        std::lock_guard<std::mutex> l(g_text_lock);
        CHECK(g_text.find("in: no timed scope") != std::string::npos);
        CHECK(g_text.find("[loading]") != std::string::npos);   // the last one told
    }
    perf::stop_watch();
    perf::stop_watch();   // twice is harmless
    perf::beat();         // and a beat with no watch costs nothing
}

// Runs `app` in a process of its own that the console can put to sleep: when
// it stops itself (sleep_console), every one of its threads stops while the
// clock goes on, and it is woken SLEEP_MS later.
constexpr int SLEEP_MS = 600;
static void on_console(void (*app)())
{
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid == 0) {
        *check_failures_() = 0;   // its own, not those counted before the fork
        app();
        std::fflush(nullptr);
        _exit(*check_failures_() ? 1 : 0);
    }
    REQUIRE(pid > 0);
    int status = 0;
    while (waitpid(pid, &status, WUNTRACED) == pid && WIFSTOPPED(status)) {
        sleep_ms(SLEEP_MS);
        kill(pid, SIGCONT);
    }
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}
static void sleep_console() { kill(getpid(), SIGSTOP); }

static bool run_ahead() { return true; }
static std::atomic<bool> g_in_focus{ true };
static bool in_focus() { return g_in_focus; }

// How long the last freeze told lasted.
static double told_ms()
{
    std::lock_guard<std::mutex> l(g_text_lock);
    double ms = 0;
    CHECK(std::sscanf(g_text.c_str(), "frozen for %lf ms", &ms) == 1);
    return ms;
}

static void begin_watch(perf::WatchHost host)
{
    perf::reset();
    perf::set_enabled(true);
    g_told = 0;
    perf::start_watch(on_freeze, 100, 10, host);
    perf::beat();
    sleep_ms(30);
}

static void test_watch_sleep()
{
    // Asleep between two frames: not a freeze, whichever thread wakes first.
    begin_watch({ .run_ahead = run_ahead });
    perf::beat();
    sleep_console();
    sleep_ms(30);
    perf::beat();
    sleep_ms(30);
    CHECK(g_told == 0);
    CHECK(perf::freeze_count() == 0);
    CHECK(perf::freeze_summary().find("freezes: 0 longest_ms: 0 ") == 0);

    // The frame the console slept in never ends: told, without the sleep.
    perf::beat();
    sleep_console();
    sleep_ms(300);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(perf::freeze_count() == 1);
    CHECK(told_ms() >= 280.0 && told_ms() < 500.0);

    // A frame after the wake, then a hang: told too.
    perf::beat();
    sleep_console();
    perf::beat();
    sleep_ms(300);
    end_freeze();
    CHECK(g_told == 2);
    CHECK(perf::freeze_count() == 2);
    CHECK(told_ms() >= 280.0 && told_ms() < 500.0);

    // Asleep in the middle of a freeze already seen: one freeze, the sleep off it.
    perf::beat();
    sleep_ms(200);
    sleep_console();
    sleep_ms(200);
    end_freeze();
    CHECK(g_told == 3);
    CHECK(perf::freeze_count() == 3);
    CHECK(told_ms() >= 370.0 && told_ms() < 600.0);
    perf::stop_watch();
}

static void test_watch_held_back()
{
    // A watch that may be held back by the UI thread cannot take a short late
    // look for a sleep: it may be the freeze itself.
    begin_watch({});
    perf::beat();
    sleep_console();
    sleep_ms(50);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(told_ms() >= 500.0);
    perf::stop_watch();
}

static void test_watch_background()
{
    begin_watch({ .run_ahead = run_ahead, .in_focus = in_focus });
    // No frame in the background: not a freeze, nor is the return.
    g_in_focus = false;
    sleep_ms(400);
    CHECK(g_told == 0);
    g_in_focus = true;
    sleep_ms(20);
    perf::beat();
    sleep_ms(30);
    CHECK(g_told == 0);
    CHECK(perf::freeze_count() == 0);

    // Back on the screen and no frame comes: told, without the time away.
    g_in_focus = false;
    sleep_ms(400);
    g_in_focus = true;
    sleep_ms(300);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(perf::freeze_count() == 1);
    CHECK(told_ms() >= 280.0 && told_ms() < 390.0);
    perf::stop_watch();
}

static void test_watch_duration()
{
    // What is told is how long the freeze lasted, not when it was first seen;
    // the summary and the report say the same.
    begin_watch({});
    perf::beat();
    sleep_ms(640);
    CHECK(g_told == 0);
    end_freeze();
    CHECK(g_told == 1);
    const double ms = told_ms();
    CHECK(ms >= 640.0 && ms < 800.0);
    char longest[64];
    std::snprintf(longest, sizeof longest, "freezes: 1 longest_ms: %.0f ", ms);
    CHECK(perf::freeze_summary().find(longest) == 0);
    perf::stop_watch();
    CHECK(g_told == 1);   // over already: not told again

    // Frames that follow at once do not lengthen it, even when the watch looks late.
    perf::reset();
    g_told = 0;
    perf::start_watch(on_freeze, 100, 200);
    perf::beat();
    sleep_ms(450);
    for (int i = 0; i < 30; i++) {
        perf::beat();
        sleep_ms(10);
    }
    CHECK(g_told == 1);
    CHECK(told_ms() >= 450.0 && told_ms() < 550.0);
    perf::stop_watch();
}

static void test_watch_system_applet()
{
    // The PIN screen, the keyboard: the UI thread waits in the call that opened
    // it, and the console says another applet has the screen.
    begin_watch({ .run_ahead = run_ahead, .in_focus = in_focus });
    perf::beat();
    sleep_ms(40);
    g_in_focus = false;
    sleep_ms(500);
    g_in_focus = true;
    sleep_ms(40);
    end_freeze();
    CHECK(g_told == 0);
    CHECK(perf::freeze_count() == 0);

    // Slow to open it: the freeze before it is told, without the wait.
    perf::beat();
    sleep_ms(200);
    g_in_focus = false;
    sleep_ms(500);
    g_in_focus = true;
    sleep_ms(20);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(perf::freeze_count() == 1);
    CHECK(told_ms() >= 180.0 && told_ms() < 400.0);
    perf::stop_watch();
}

static std::atomic<int> g_asked{ 0 };
static void test_watch_slow_answer()
{
    // The console slow to say who has the screen: not taken for a sleep.
    begin_watch({ .run_ahead = run_ahead, .in_focus = [] {
                     if (g_asked++ == 0) sleep_ms(200);
                     return true;
                 } });
    g_asked = 0;
    perf::beat();
    sleep_ms(400);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(told_ms() >= 380.0 && told_ms() < 550.0);
    // Frames coming: nothing to ask.
    g_asked = 1;
    for (int i = 0; i < 100; i++) {
        perf::beat();
        sleep_ms(2);
    }
    CHECK(g_asked < 10);
    perf::stop_watch();
}

static void test_watch_stuck()
{
    // A hang that may never end leaves its line while it lasts, once.
    begin_watch({});
    perf::beat();
    {
        perf::Timed a("stuck here");
        sleep_ms(perf::STUCK_MS + 500);
    }
    CHECK(g_told == 1);
    double ms = 0;
    {
        std::lock_guard<std::mutex> l(g_text_lock);
        CHECK(std::sscanf(g_text.c_str(), "still frozen after %lf ms, no frame yet", &ms) == 1);
        CHECK(g_text.find("[counted], in: stuck here") != std::string::npos);
    }
    CHECK(ms >= perf::STUCK_MS && ms < perf::STUCK_MS + 300);
    CHECK(perf::freeze_count() == 1);
    // It ends after all: its length follows, and it stays one freeze.
    end_freeze();
    CHECK(g_told == 2);
    CHECK(told_ms() >= perf::STUCK_MS + 500);
    CHECK(perf::freeze_count() == 1);

    // The app leaves without another frame: told as the watch stops.
    perf::beat();
    sleep_ms(300);
    perf::stop_watch();
    CHECK(g_told == 3);
    CHECK(told_ms() >= 300.0 && told_ms() < 450.0);
}

static void test_watch_marked_applet()
{
    // The console says the app has the screen while the applet opens and closes:
    // the app's mark covers both.
    begin_watch({ .run_ahead = run_ahead, .in_focus = in_focus });
    perf::beat();
    {
        perf::SystemApplet applet;
        sleep_ms(300);
        g_in_focus = false;
        sleep_ms(200);
        g_in_focus = true;
        sleep_ms(300);
    }
    sleep_ms(20);
    end_freeze();
    CHECK(g_told == 0);
    CHECK(perf::freeze_count() == 0);

    // A hang once it is closed is one.
    perf::beat();
    {
        perf::SystemApplet applet;
        sleep_ms(300);
    }
    sleep_ms(250);
    end_freeze();
    CHECK(g_told == 1);
    CHECK(told_ms() >= 230.0 && told_ms() < 400.0);
    perf::stop_watch();
}

static void test_bounded()
{
    perf::reset();
    std::vector<std::string> names;   // kept: a kind is held by its address
    for (size_t i = 0; i < perf::MAX_KINDS + 3; i++) names.push_back("w" + std::to_string(i));
    for (size_t i = 0; i < perf::MAX_KINDS; i++) perf::record(names[i].c_str(), 1.0);
    CHECK(perf::report().find("not listed") == std::string::npos);
    for (size_t i = perf::MAX_KINDS; i < names.size(); i++) perf::record(names[i].c_str(), 1.0);
    perf::record(names.back().c_str(), 1.0);
    perf::record("w0", 1.0);   // a known kind still counts
    const std::string r = perf::report();
    CHECK(r.find("  w127 ") != std::string::npos && r.find("  w128 ") == std::string::npos);
    CHECK(r.find("  (4 run(s) of other work not listed: only the first 128 kinds are)\n") != std::string::npos);
    perf::reset();
    CHECK(perf::report().find("not listed") == std::string::npos);
}

static void test_off()
{
    perf::reset();
    perf::set_enabled(false);
    CHECK(!perf::enabled());
    perf::record("off", 5.0);
    {
        perf::Timed t("off scope");
    }
    CHECK(perf::report() == "=== timings (ms) ===\n(off: developer mode only)\n");
    CHECK(perf::take_frame().text.empty());   // nothing was kept for the frame either
    perf::set_enabled(true);
}


// Both numbers of a report line: "  <name> <runs> <average> <longest> <last> <own avg>".
static bool line_of(const std::string& r, const char* name, double* avg, double* own)
{
    const size_t at = r.find(std::string("  ") + name + " ");
    if (at == std::string::npos) return false;
    unsigned long runs = 0;
    double longest = 0, last = 0;
    char fmt[64];
    std::snprintf(fmt, sizeof fmt, "  %s %%lu %%lf %%lf %%lf %%lf", name);
    return std::sscanf(r.c_str() + at, fmt, &runs, avg, &longest, &last, own) == 5;
}

static void test_nested()
{
    perf::set_enabled(true);
    perf::reset();
    perf::set_slow_ms(1e9);
    {
        perf::Timed outer("outer");
        sleep_ms(10);
        {
            perf::Timed inner("inner");
            sleep_ms(30);
        }
    }
    const std::string r = perf::report();
    double o_avg = 0, o_own = 0, i_avg = 0, i_own = 0;
    REQUIRE(line_of(r, "outer", &o_avg, &o_own));
    REQUIRE(line_of(r, "inner", &i_avg, &i_own));
    CHECK(i_avg >= 29.0 && i_own >= 29.0 && i_avg == i_own);        // a leaf: all its own time
    CHECK(o_avg >= i_avg + 9.0);                                    // the outer holds the inner
    CHECK(o_own >= 9.0 && o_own < o_avg - 25.0);                    // and its own is what is left
    CHECK(r.find("slow runs") == std::string::npos);
}

static void test_frame()
{
    perf::reset();
    perf::set_slow_ms(1e9);
    CHECK(perf::take_frame().text.empty());
    {
        perf::Timed a("tab refresh");
        {
            perf::Timed b("history list");
            sleep_ms(15);
        }
        {
            perf::Timed c("small");
        }
    }
    {
        perf::Timed d("games check");
        sleep_ms(5);
    }
    const perf::FrameScopes f = perf::take_frame();
    CHECK(f.covered_ms >= 19.0);
    // The outermost scopes in the order they ended, each with its biggest child.
    CHECK(f.text.rfind("tab refresh ", 0) == 0);
    CHECK(f.text.find("(history list ") != std::string::npos);
    CHECK(f.text.find(", games check ") != std::string::npos);
    CHECK(f.text.find("small") == std::string::npos);   // not the biggest child
    // Taken: the next frame starts empty.
    CHECK(perf::take_frame().text.empty() && perf::take_frame().covered_ms == 0);
}

static void test_slow_journal()
{
    perf::reset();
    perf::set_slow_ms(10.0);
    CHECK(perf::slow_ms() == 10.0);
    {
        perf::Timed fast("fast");   // under the threshold: no entry
    }
    {
        perf::Timed a("Overview refresh");
        {
            perf::Timed b("history list");
            sleep_ms(15);
            {
                perf::Timed c("rows");
                sleep_ms(12);
            }
        }
    }
    std::string r = perf::report();
    const size_t at = r.find("=== slow runs (>= 10 ms");
    REQUIRE(at != std::string::npos);
    r = r.substr(at);
    // The stack it ran in, and the biggest children.
    CHECK(r.find("Overview refresh > history list > rows ") != std::string::npos);
    CHECK(r.find("Overview refresh > history list ") != std::string::npos);
    CHECK(r.find("[rows ") != std::string::npos);
    CHECK(r.find("fast") == std::string::npos);

    // Bounded: only the last 20, the oldest first.
    perf::reset();
    perf::set_slow_ms(0.0);
    static const char* const names[] = { "n00", "n01", "n02", "n03", "n04", "n05", "n06", "n07", "n08", "n09", "n10",
                                         "n11", "n12", "n13", "n14", "n15", "n16", "n17", "n18", "n19", "n20", "n21",
                                         "n22" };
    for (const char* n : names) {
        perf::Timed t(n);
    }
    r = perf::report();
    r = r.substr(r.find("=== slow runs"));
    CHECK(r.find("n00") == std::string::npos && r.find("n02") == std::string::npos);
    CHECK(r.find("n03") != std::string::npos && r.find("n22") != std::string::npos);
    CHECK(r.find("n03") < r.find("n22"));
}

static void test_threads()
{
    perf::reset();
    perf::set_slow_ms(1e9);
    // A thread of its own has its own stack: its scopes do not become this one's children.
    perf::Timed mine("main scope");
    std::thread th([] {
        {
            perf::Timed t("background");
            sleep_ms(5);
        }
        CHECK(perf::take_frame().text.rfind("background ", 0) == 0);
    });
    th.join();
    CHECK(perf::take_frame().text.empty());   // this thread's list is its own
}

static void test_deep()
{
    perf::reset();
    perf::set_slow_ms(1e9);
    // Deeper than the stack kept: counted, never overrun (the sanitizers watch).
    struct R
    {
        static void go(int n)
        {
            perf::Timed t("deep");
            if (n > 0) go(n - 1);
        }
    };
    R::go(40);
    const std::string r = perf::report();
    double avg = 0, own = 0;
    CHECK(line_of(r, "deep", &avg, &own));
    CHECK(perf::take_frame().text.rfind("deep ", 0) == 0);
}

int main()
{
    test_nested();
    test_frame();
    test_slow_journal();
    test_threads();
    test_deep();
    test_watch();
    on_console(test_watch_sleep);
    on_console(test_watch_held_back);
    test_watch_background();
    test_watch_duration();
    test_watch_system_applet();
    test_watch_marked_applet();
    test_watch_slow_answer();
    test_watch_stuck();
    test_report();
    test_timed();
    test_bounded();
    test_off();
    return CHECK_DONE("timings: averages, longest, last, scopes and the bound passed");
}
