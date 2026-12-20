// Host tests for source/util/critical_section.cpp: the first section blocks
// HOME and tells the listener, the last one lets go, nested and overlapping
// sections are counted, a release on every way out (scope, exception), a
// refusal does not stop the job and is said once, a listener set late is told
// at once, and every level of the journal is used.
#include "check.h"

#include <ctime>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/platform.h"
#include "util/critical_section.hpp"
#include "util/klog.hpp"

static std::vector<bool> g_calls;
static bool g_refuse = false;

bool platform_set_home_blocked(bool blocked)
{
    g_calls.push_back(blocked);
    return !g_refuse;
}

static std::vector<bool> g_told;
static void listener(bool critical) { g_told.push_back(critical); }

static std::string g_lines;
static void capture(char level, const char* module, const std::string& text, std::time_t, int)
{
    g_lines += std::string(1, level) + " " + module + " " + text + "\n";
}
static bool said(const char* part) { return g_lines.find(part) != std::string::npos; }

static void test_nesting()
{
    critical_section::set_listener(listener);
    CHECK(!critical_section::active() && critical_section::depth() == 0);
    {
        critical_section::Guard a("restore");
        CHECK(critical_section::active() && critical_section::home_blocked());
        CHECK(g_calls.size() == 1 && g_calls[0] && g_told.size() == 1 && g_told[0]);
        {
            critical_section::Guard b("swap");
            CHECK(critical_section::depth() == 2);
            CHECK(g_calls.size() == 1 && g_told.size() == 1);   // not told again
        }
        CHECK(critical_section::active() && g_calls.size() == 1 && g_told.size() == 1);
    }
    CHECK(!critical_section::active() && !critical_section::home_blocked());
    CHECK(g_calls.size() == 2 && !g_calls[1]);
    CHECK(g_told.size() == 2 && !g_told[1]);
}

static void test_exception()
{
    try {
        critical_section::Guard a("restore");
        throw std::runtime_error("write failed");
    } catch (const std::exception&) {}
    CHECK(!critical_section::active() && critical_section::depth() == 0);
    CHECK(!g_calls.empty() && !g_calls.back());   // HOME let go
}

static void test_refused()
{
    g_calls.clear();
    g_lines.clear();
    g_told.clear();
    g_refuse = true;
    {
        critical_section::Guard a("swap");   // the job goes on, the exit is held back anyway
        CHECK(critical_section::active() && !critical_section::home_blocked());
        CHECK(g_told.size() == 1 && g_told[0]);
    }
    {
        critical_section::Guard a("swap");
    }
    g_refuse = false;
    std::size_t warns = 0;
    for (std::size_t p = g_lines.find("W critical"); p != std::string::npos; p = g_lines.find("W critical", p + 1)) ++warns;
    CHECK(warns == 1);   // said once
    CHECK(said("refused the HOME block again"));
    CHECK(said("V critical swap: HOME already free"));
    CHECK(g_told.size() == 4 && !g_told[3]);   // the listener is told whatever the console says
}

static void test_late_listener()
{
    critical_section::set_listener(nullptr);
    g_told.clear();
    g_lines.clear();
    {
        critical_section::Guard a("swap");
        CHECK(g_told.empty());
        critical_section::set_listener(listener);
        CHECK(g_told.size() == 1 && g_told[0]);   // told at once
        CHECK(said("D critical listener set"));
    }
    CHECK(g_told.size() == 2 && !g_told[1]);
}

static void test_levels()
{
    g_lines.clear();
    {
        critical_section::Guard a("restore");
    }
    CHECK(said("I critical restore: HOME button blocked"));
    CHECK(said("I critical restore: HOME button free again"));
    CHECK(said("D critical enter: restore"));
    CHECK(said("D critical leave: restore"));
    CHECK(said("D critical restore: exit held back"));
    g_lines.clear();
    {
        critical_section::Guard a("one");
        critical_section::Guard b("two");
    }
    // Overlap logs at debug only; the already-in-state line is verbose.
    CHECK(said("D critical enter: two (depth 2)"));
}

int main()
{
    klog::install(capture, session_log::VERBOSE);
    test_nesting();
    test_exception();
    test_refused();
    test_late_listener();
    test_levels();
    klog::install(nullptr, session_log::VERBOSE);
    return CHECK_DONE("critical_section assertions passed");
}
