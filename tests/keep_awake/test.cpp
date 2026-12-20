// Host tests for source/util/keep_awake.cpp: the console is asked only when the
// state changes (first hold, last release), two jobs do not undo each other,
// the option counts as one hold, a refusal does not stop the jobs and is said
// once, and every level of the journal is used.
#include "check.h"

#include <ctime>
#include <string>
#include <vector>

#include "core/platform.h"
#include "util/keep_awake.hpp"
#include "util/klog.hpp"

static std::vector<bool> g_calls;
static bool g_refuse = false;

bool platform_set_auto_sleep_disabled(bool disabled)
{
    g_calls.push_back(disabled);
    return !g_refuse;
}

static std::string g_lines;
static void capture(char level, const char* module, const std::string& text, std::time_t, int)
{
    g_lines += std::string(1, level) + " " + module + " " + text + "\n";
}

static bool said(const char* part) { return g_lines.find(part) != std::string::npos; }

static void test_jobs()
{
    CHECK(!keep_awake::active() && keep_awake::holds() == 0);
    {
        keep_awake::Guard a("install");
        CHECK(keep_awake::active() && keep_awake::holds() == 1);
        CHECK(g_calls.size() == 1 && g_calls[0]);
        {
            keep_awake::Guard b("download");
            CHECK(keep_awake::holds() == 2);
            CHECK(g_calls.size() == 1);   // not asked again
        }
        CHECK(keep_awake::active() && g_calls.size() == 1);   // b leaving does not undo a
    }
    CHECK(!keep_awake::active() && keep_awake::holds() == 0);
    CHECK(g_calls.size() == 2 && !g_calls[1]);
}

static void test_option()
{
    g_calls.clear();
    keep_awake::set_always(true);
    keep_awake::set_always(true);   // same value: nothing
    CHECK(keep_awake::active() && keep_awake::holds() == 1 && g_calls.size() == 1);
    {
        keep_awake::Guard a("restore");
        CHECK(keep_awake::holds() == 2 && g_calls.size() == 1);
    }
    CHECK(keep_awake::active() && g_calls.size() == 1);   // the option still holds
    keep_awake::set_always(false);
    CHECK(!keep_awake::active() && g_calls.size() == 2 && !g_calls[1]);
}

static void test_refused()
{
    g_calls.clear();
    g_lines.clear();
    g_refuse = true;
    {
        keep_awake::Guard a("install");   // the job goes on
        CHECK(keep_awake::holds() == 1);
    }
    {
        keep_awake::Guard a("install");
    }
    g_refuse = false;
    std::size_t warns = 0;
    for (std::size_t p = g_lines.find("W awake"); p != std::string::npos; p = g_lines.find("W awake", p + 1)) ++warns;
    CHECK(warns == 1);   // said once
    CHECK(said("refused again"));
}

static void test_levels()
{
    g_lines.clear();
    {
        keep_awake::Guard a("install");
    }
    keep_awake::set_always(false);   // already off
    CHECK(said("I awake install: auto sleep off"));
    CHECK(said("I awake install: auto sleep on"));
    CHECK(said("D awake hold: install"));
    CHECK(said("D awake release: install"));
    CHECK(said("V awake option already off"));
}

int main()
{
    klog::install(capture, session_log::VERBOSE);
    test_jobs();
    test_option();
    test_refused();
    test_levels();
    klog::install(nullptr, session_log::VERBOSE);
    return CHECK_DONE("keep_awake assertions passed");
}
