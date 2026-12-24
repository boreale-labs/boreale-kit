// Host tests for source/util/report_parts.cpp: the app's sections of the
// diagnostic report, on the UI thread or off it.
#include "check.h"
#include <stdexcept>
#include <string>
#include <thread>

#include "util/perf.hpp"
#include "util/report_parts.hpp"

using namespace diagnostic;

int main()
{
    perf::set_enabled(true);
    std::thread::id first, second, third;
    const std::vector<Section> sections = {
        { [&] { first = std::this_thread::get_id(); return std::string("one\n"); }, On::AnyThread, "report: one" },
        { [&] { second = std::this_thread::get_id(); return std::string("two\n"); } },
        { [&] { third = std::this_thread::get_id(); return std::string("three\n"); }, On::AnyThread, "report: three" },
        { []() -> std::string { throw std::runtime_error("no card"); }, On::AnyThread, "report: four" },
    };

    // The UI thread makes only what needs it.
    const std::vector<Part> parts = take(sections);
    REQUIRE(parts.size() == 4);
    CHECK(second == std::this_thread::get_id());
    CHECK(first == std::thread::id() && third == std::thread::id());
    CHECK(perf::report().find("report: a section of the app") != std::string::npos);
    CHECK(perf::report().find("report: one") == std::string::npos);

    // The rest elsewhere, in the order added; one that throws does not lose the others.
    std::string text;
    std::thread::id worker;
    std::thread([&] {
        worker = std::this_thread::get_id();
        text = finish(parts);
    }).join();
    CHECK(text == "one\ntwo\nthree\n(report: four failed: no card)\n\n");
    CHECK(first == worker && third == worker && second == std::this_thread::get_id());
    CHECK(perf::report().find("report: one ") != std::string::npos);
    CHECK(perf::report().find("report: three ") != std::string::npos);

    CHECK(finish(take({})).empty());
    return CHECK_DONE("report_parts tests passed");
}
