// Host tests for source/util/feasts.cpp: the same feast as the websites' calendar, every day of
// the years of days.txt (tools/feast_days.js writes it), in every language of the console.
#include "check.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "util/feasts.hpp"

// As tools/feast_days.js writes it.
static std::string written(const feasts::Feast& of)
{
    std::vector<std::string> all;
    const auto flag = [&](const char* name, bool on) { if (on) all.push_back(std::string(name) + "=true"); };
    const auto word = [&](const char* name, const std::string& value) { if (!value.empty()) all.push_back(std::string(name) + "=" + value); };
    flag("trees", of.trees), flag("great", of.great), flag("gifts", of.gifts), flag("town", of.town), flag("guide", of.guide);
    flag("fireworks", of.fireworks), flag("lanterns", of.lanterns), flag("bamboo", of.bamboo), flag("dragon", of.dragon);
    flag("rise", of.rise), flag("bow", of.bow), flag("fire", of.fire), flag("flies", of.flies), flag("bats", of.bats);
    flag("mist", of.mist), flag("wings", of.wings);
    word("moon", of.moon), word("sky", of.sky), word("boat", of.boat), word("shore", of.shore), word("fall", of.fall), word("stars", of.stars);
    if (of.snow) all.push_back("snow=" + std::to_string(of.snow));
    std::ranges::sort(all);
    std::string text;
    for (const std::string& one : all) text += (text.empty() ? "" : " ") + one;
    return text.empty() ? "none" : text;
}

static bool leap(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static void test_calendar(const char* file)
{
    std::map<std::pair<std::string, int>, std::map<int, std::string>> changes;   // a language and a year: from which day, what
    std::ifstream in(file);
    std::string   line;
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string        language, pieces;
        int                year = 0, month = 0, day = 0;
        words >> language >> year >> month >> day;
        std::getline(words >> std::ws, pieces);
        changes[{ language, year }][month * 100 + day] = pieces;
    }
    CHECK(changes.size() >= 16 * 3);
    int wrong = 0;
    for (const auto& [of, days] : changes) {
        static const int LONG[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        std::string expected;
        for (int month = 1; month <= 12; month++)
            for (int day = 1; day <= LONG[month - 1] + (month == 2 && leap(of.second)); day++) {
                if (const auto change = days.find(month * 100 + day); change != days.end()) expected = change->second;
                const std::string found = written(feasts::feast(of.second, month, day, of.first));
                if (found != expected && wrong++ < 5)
                    std::printf("%s %d-%d-%d: %s\n  and not %s\n", of.first.c_str(), of.second, month, day, found.c_str(), expected.c_str());
            }
    }
    CHECK(wrong == 0);
}

static void test_easter()
{
    CHECK(feasts::easter(2027, false) == 328 && feasts::easter(2028, false) == 416 && feasts::easter(2030, false) == 421);
    CHECK(feasts::easter(2027, true) == 502 && feasts::easter(2028, true) == 416 && feasts::easter(2030, true) == 428);
}

static void test_outside()
{
    // A year out of the table of the moons still has its fixed feasts, and an unknown language Christmas
    CHECK(feasts::feast(2040, 10, 31, "zh-Hans").boat == "jack");
    CHECK(feasts::feast(2026, 12, 24, "").great);
    CHECK(!feasts::feast(2027, 8, 20, "fr").any());
}

int main(int argc, char** argv)
{
    test_calendar(argc > 1 ? argv[1] : "tests/feasts/days.txt");
    test_easter();
    test_outside();
    return CHECK_DONE("the feasts of every day, language by language, Easter and the years out of the table");
}
