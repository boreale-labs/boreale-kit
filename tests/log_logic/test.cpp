// Host tests for source/action/log_logic.cpp and source/util/log_tail.cpp: a
// journal line split into its time, level, module and text (both formats), a
// file's text as lines, the end of a rotating file, and the screen's filters.
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "check.h"

#include "action/log_logic.hpp"
#include "util/log_tail.hpp"

using namespace log_logic;

static void test_parse()
{
    const Line d = parse("12:00:05.042 D net took 12 ms");
    CHECK(d.time == "12:00:05.042" && d.level == DEBUG && d.module == "net" && d.text == "took 12 ms");
    CHECK(!d.alert);
    CHECK(parse("12:00:05.042 V ipc GetLog -> 150 lines").level == VERBOSE);
    CHECK(parse("12:00:05.042 W clock offset 3 s").level == WARN);
    const Line e = parse("12:00:05.042 E omm read failed (0x2A2)");
    CHECK(e.level == ERROR && e.alert);

    // An older line: an Info line with no module, its seconds only.
    const Line old = parse("23:38:10 PlayGuard opened (1.4.0)");
    CHECK(old.time == "23:38:10" && old.level == INFO && old.module.empty() && old.text == "PlayGuard opened (1.4.0)");
    // PlayGuard's own older lines carry two spaces after the time.
    CHECK(parse("22:28:09  PlayGuard opened").text == "PlayGuard opened");
    // The agent's loop stopping is flagged, whatever its level.
    CHECK(parse("23:36:38 the loop has not turned for 61 s, stopped in the console's readings").alert);
    // The placeholder time and module.
    const Line unknown = parse("--:--:--.--- I - starting");
    CHECK(unknown.time == "--:--:--.---" && unknown.module.empty() && unknown.text == "starting");
}

static void test_odd_lines()
{
    const Line bare = parse("something new");
    CHECK(bare.time.empty() && bare.text == "something new" && bare.level == INFO);
    CHECK(parse("ab:cd:ef text").time.empty());
    CHECK(parse("").text.empty());
    CHECK(parse("23:38:10").time.empty());
}

static void test_text()
{
    const std::string text =
        "=== PlayGuard session ===\n"
        "\n"
        "12:00:01.000 I start-up first screen ready after 2913 ms\r\n"
        "12:00:02.500 W net link lost\n"
        "    retrying in 5 s\n"
        "12:00:03.000 D net took 12 ms\n";
    const std::vector<Line> lines = parse_text(text);
    CHECK(lines.size() == 4);   // the header, then three records
    CHECK(lines[0].time.empty() && lines[0].text == "=== PlayGuard session ===");
    CHECK(lines[1].module == "start-up");
    CHECK(lines[2].level == WARN && lines[2].text == "link lost | retrying in 5 s");
    CHECK(lines[3].level == DEBUG);
    CHECK(render(lines[3]) == "12:00:03.000 D net took 12 ms");
    CHECK(render(parse("12:00:03 hello")) == "12:00:03 I - hello");
    CHECK(parse_text("").empty());
}

static void test_last_lines()
{
    CHECK(last_lines("a\nb\nc\n", 2) == "b\nc\n");
    CHECK(last_lines("a\nb\nc", 2) == "b\nc");
    CHECK(last_lines("a\nb\nc\n", 5) == "a\nb\nc\n");
    CHECK(last_lines("a\nb\nc\n", 3) == "a\nb\nc\n");
    CHECK(last_lines("a\nb\nc\n", 1) == "c\n");
    CHECK(last_lines("a\nb\nc\n", 0).empty());
    CHECK(last_lines("", 3).empty());
}

static void test_filter()
{
    const std::vector<Line> lines = parse_text("12:00:01.000 I net up\n12:00:02.000 D net took 4 ms\n"
                                               "12:00:03.000 E omm failed\n12:00:04.000 V ipc Get\n");
    Filter f;
    f.max_level = INFO;
    int n = 0;
    for (const Line& l : lines) n += matches(l, f);
    CHECK(n == 2);   // Info and Error: Debug and Verbose are past the threshold
    f.max_level = VERBOSE;
    n = 0;
    for (const Line& l : lines) n += matches(l, f);
    CHECK(n == 4);
    f.module = "net";
    n = 0;
    for (const Line& l : lines) n += matches(l, f);
    CHECK(n == 2);
    f.search = "TOOK";
    n = 0;
    for (const Line& l : lines) n += matches(l, f);
    CHECK(n == 1);
    const std::vector<std::string> modules = log_logic::modules(lines);
    CHECK(modules.size() == 3 && modules[0] == "ipc" && modules[1] == "net" && modules[2] == "omm");
    CHECK(level_char(DEBUG) == 'D' && std::string(level_name(VERBOSE)) == "verbose");
}

static const Prefix TEST_PREFIXES[] = {
    { "session pause: ", "pause" }, { "NTP ", "ntp" }, { "pctl_", "pctl" },
};

static void test_route()
{
    CHECK(route('I', "session pause: x").module.empty());   // no table yet
    set_prefixes(TEST_PREFIXES, sizeof(TEST_PREFIXES) / sizeof(TEST_PREFIXES[0]));
    Routed r = route('I', "focus: Level recorded");
    CHECK(r.level == 'V' && r.module == "focus" && r.text == "Level recorded");
    r = route('E', "session pause: the unlock failed (0x1)");
    CHECK(r.level == 'E' && r.module == "pause" && r.text == "the unlock failed (0x1)");
    r = route('I', "NTP pool.ntp.org: timeout");
    CHECK(r.module == "ntp" && r.text == "NTP pool.ntp.org: timeout");   // the sentence stays whole
    r = route('I', "pctl_get_pin returned 0x00000000");
    CHECK(r.module == "pctl" && r.text == "pctl_get_pin returned 0x00000000");
    r = route('W', "start-up: first screen ready");
    CHECK(r.module.empty() && r.level == 'W' && r.text == "start-up: first screen ready");
    CHECK(route('I', "").module.empty());
}

static void test_from_sink()
{
    // The table is the one set by test_route: a multi-word prefix has no module
    // from the sink, so the app's table gives it one.
    Routed r = from_sink('I', "", "session pause: unlocked");
    CHECK(r.level == 'I' && r.module == "pause" && r.text == "unlocked");
    r = from_sink('D', "", "focus: Level recorded");
    CHECK(r.level == 'V' && r.module == "focus" && r.text == "Level recorded");
    // A module Aurore found: kept, and the line loses its "module: ".
    r = from_sink('W', "net", "net: took 12 ms");
    CHECK(r.level == 'W' && r.module == "net" && r.text == "took 12 ms");
    r = from_sink('W', "net", "took 12 ms");   // a line that does not carry it: as is
    CHECK(r.module == "net" && r.text == "took 12 ms");
    // Nothing known: no module, the line as it is.
    r = from_sink('I', "", "plain sentence");
    CHECK(r.module.empty() && r.text == "plain sentence");
}

static void write(const std::string& path, const std::string& text)
{
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    FILE* f = fd < 0 ? nullptr : ::fdopen(fd, "wb");
    CHECK(f != nullptr);
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
}

static void test_tail()
{
    char dir[] = "/tmp/log_tail_XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    const std::string base = std::string(dir) + "/agent.log";
    std::string out;
    CHECK(log_tail::read(base, 10).empty());   // nothing yet
    write(base + ".1", "12:00:01.000 I a one\n12:00:02.000 I a two\n");
    write(base, "12:00:03.000 I a three\n12:00:04.000 I a four\n");
    // The current file, then the older one for what is missing.
    CHECK(log_tail::read(base, 2) == "12:00:03.000 I a three\n12:00:04.000 I a four\n");
    CHECK(log_tail::read(base, 3) == "12:00:02.000 I a two\n12:00:03.000 I a three\n12:00:04.000 I a four\n");
    CHECK(log_tail::read(base, 10).find("one") != std::string::npos);
    // A file longer than the bytes read starts at a whole line.
    std::string big;
    for (int i = 0; i < 200; i++) big += "12:00:00.000 I a line " + std::to_string(i) + "\n";
    write(base, big);
    bool cut = false;
    CHECK(log_tail::read_end(base, 500, &out, &cut) && cut && out.size() <= 500 && out.rfind("12:00:00.000", 0) == 0);
    CHECK(out.find("line 199\n") != std::string::npos);
    CHECK(!log_tail::read_end(base + ".nope", 500, &out));
    // The whole file: the rotated part, then the current one, oldest first.
    write(base, "12:00:03.000 I a three\n12:00:04.000 I a four\n");
    bool partial = true;
    CHECK(log_tail::read_all(base, 1 << 20, 10, &partial) ==
          "12:00:01.000 I a one\n12:00:02.000 I a two\n12:00:03.000 I a three\n12:00:04.000 I a four\n");
    CHECK(!partial);
    // Too little room: the newest lines, from a whole line, and it says so.
    const std::string newest = log_tail::read_all(base, 30, 10, &partial);
    CHECK(partial && newest == "12:00:04.000 I a four\n");
    // A missing rotated part ends the walk; no file at all reads empty.
    CHECK(log_tail::read_all(base + ".nope", 1000, 10).empty());
    std::remove(base.c_str());
    std::remove((base + ".1").c_str());
    rmdir(dir);
}

static void test_render_lines()
{
    using namespace log_logic;
    const std::vector<Line> lines = parse_text("12:00:01.000 E net down\n12:00:02.000 I app up\n"
                                               "12:00:03.000 V net poll\n12:00:04.000 D app tick\n");
    Filter all;
    all.max_level = VERBOSE;
    size_t kept = 0;
    CHECK(render_lines(lines, all, &kept) ==
          "12:00:01.000 E net down\n12:00:02.000 I app up\n12:00:03.000 V net poll\n12:00:04.000 D app tick\n");
    CHECK(kept == 4);
    Filter info;   // the screen's default: up to Info
    CHECK(render_lines(lines, info, &kept) == "12:00:01.000 E net down\n12:00:02.000 I app up\n" && kept == 2);
    Filter net;
    net.max_level = VERBOSE;
    net.module = "net";
    CHECK(render_lines(lines, net, &kept) == "12:00:01.000 E net down\n12:00:03.000 V net poll\n" && kept == 2);
    net.search = "nothing";
    CHECK(render_lines(lines, net, &kept).empty() && kept == 0);
}

static void test_merge()
{
    using namespace log_logic;
    auto a = parse_text("12:00:01.000 I net a1\n12:00:03.000 I net a3\n");
    auto b = parse_text("12:00:02.000 I sync b2\n12:00:03.000 W sync b3\n12:00:04.000 I session app started\n");
    auto m = merge(a, 'A', b, 'P');
    CHECK(m.size() == 5);
    CHECK(m[0].text == "a1" && m[0].origin == 'A');
    CHECK(m[1].text == "b2" && m[1].origin == 'P');
    CHECK(m[2].text == "a3" && m[3].text == "b3");   // equal times: the first source first
    CHECK(is_marker(m[4]) && !is_marker(m[0]));
    CHECK(merge({}, 'A', {}, 'P').empty());
}

static void test_default_view_level()
{
    using namespace log_logic;
    // Debug and Verbose lines written while the level was raised stay in the file and in the export.
    CHECK(default_view_level(true) == VERBOSE);
    CHECK(default_view_level(false) == INFO);
    Filter f;
    f.max_level = default_view_level(true);
    auto lines = parse_text("12:00:01.000 I net up\n12:00:02.000 D net detail\n12:00:03.000 V net trace\n");
    int n = 0;
    for (const Line& l : lines) n += matches(l, f);
    CHECK(n == 3);
}

int main()
{
    test_parse();
    test_odd_lines();
    test_text();
    test_last_lines();
    test_filter();
    test_route();
    test_from_sink();
    test_tail();
    test_render_lines();
    test_merge();
    test_default_view_level();
    // The lines of an export, their texts changed since they were rendered.
    {
        std::vector<Line> lines = { parse("10:00:00.000 W link lost relay.example.org"), parse("a header"), parse("10:00:01 old form") };
        lines[0].origin = 'A';
        std::string text = "10:00:00.000 W link lost <broker>\n";
        text += render(lines[1]) + "\n" + render(lines[2]) + "\n";
        const std::vector<Line> out = with_texts(lines, text);
        REQUIRE(out.size() == 3);
        CHECK(out[0].text == "lost <broker>" && out[0].module == "link" && out[0].level == WARN && out[0].origin == 'A');
        CHECK(out[1].text == lines[1].text && out[1].time.empty() && out[2].text == "old form" && out[2].time == "10:00:01");
        CHECK(with_texts(lines, "").at(0).text.empty());   // never the text as it was
    }

    return CHECK_DONE("log_logic parse, text, filter and tail assertions passed");
}
