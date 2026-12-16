// Host tests for source/util/perf.cpp: the diagnostic report's timings.
#include "check.h"
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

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
    // A hang inside two timers: told once, with the stack, while it lasts.
    perf::beat();
    {
        perf::Timed a("tab refresh");
        perf::Timed b("games check");
        sleep_ms(200);
    }
    CHECK(g_told == 1);
    {
        std::lock_guard<std::mutex> l(g_text_lock);
        CHECK(g_text.find("in: tab refresh > games check") != std::string::npos);
        CHECK(g_text.find("[counted]") != std::string::npos);
    }
    CHECK(perf::report().find("FROZEN") != std::string::npos);
    CHECK(perf::freeze_count() == 1);
    CHECK(perf::freeze_summary().find("freezes: 1 longest_ms: ") == 0);
    CHECK(perf::report().find("loading scene apart): 1, longest seen") != std::string::npos);
    // A hang in no timer: says so.
    perf::beat();
    sleep_ms(200);
    CHECK(g_told == 2);
    CHECK(perf::freeze_count() == 2);
    // A freeze in the loading scene is told, not counted.
    perf::set_loading(true);
    perf::beat();
    sleep_ms(200);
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

static void test_bounded()
{
    perf::reset();
    static const char* const names[40] = {
        "w0", "w1", "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13",
        "w14", "w15", "w16", "w17", "w18", "w19", "w20", "w21", "w22", "w23", "w24", "w25", "w26", "w27",
        "w28", "w29", "w30", "w31", "w32", "w33", "w34", "w35", "w36", "w37", "w38", "w39" };
    for (const char* n : names) perf::record(n, 1.0);
    const std::string r = perf::report();
    CHECK(r.find("  w31 ") != std::string::npos && r.find("  w32 ") == std::string::npos);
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
    test_report();
    test_timed();
    test_bounded();
    test_off();
    return CHECK_DONE("timings: averages, longest, last, scopes and the bound passed");
}
