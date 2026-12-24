// Host tests for source/util/session_log.cpp and source/util/crash_report.cpp:
// a run's log file (its header, the lines logged before it, one line per
// message written in batches, at once for a warning, before the end line and
// a crash's, the end line, its rotation by size, the level threshold), the lines kept in memory for the
// crash files (cut, oldest first, as many as fit), a run that never ended
// found at the next start, and the crash files (their first line, the
// system and session lines, the details, the last lines logged, a free name
// within a second, the session's end line pointing at the file).
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include <bl_log.h>

#include "util/crash_report.hpp"
#include "util/log_files.hpp"
#include "util/paths.hpp"
#include "util/session_log.hpp"

namespace sl = session_log;

namespace
{
// 2026-10-15 12:00:00 UTC (TZ is UTC in main()).
constexpr std::time_t NOW = 1792065600;

using fs::read;

void write(const std::string& path, const std::string& content)
{
    REQUIRE(paths::ensure_dir(path.substr(0, path.find_last_of('/'))));
    REQUIRE(paths::atomic_write(path, content));
}

size_t count(const std::string& text, const std::string& what)
{
    size_t n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) n++;
    return n;
}
}   // namespace

static void test_format()
{
    // The common line: time, level, module, text. A "<word>: " prefix is the module.
    CHECK(sl::format(NOW + 5, 42, 'I', "start-up: first screen") == "12:00:05.042 I start-up first screen\n");
    CHECK(sl::format(NOW + 5, 42, 'D', "net", "took 12 ms") == "12:00:05.042 D net took 12 ms\n");
    CHECK(sl::format(NOW, 1, 'V', "net", "v") == "12:00:00.001 V net v\n");
    CHECK(sl::format(NOW, 1, 'X', "", "x") == "12:00:00.001 I app x\n");
    // Several lines: the next ones indented; a final line break or CR dropped.
    CHECK(sl::format(NOW, 7, 'E', "first\r\nsecond\n") == "12:00:00.007 E app first\n    second\n");
    CHECK(sl::format(NOW, 1234, 'W', "") == "12:00:00.000 W app \n");
    // The module: a short word, then ": "; anything else is the text.
    std::string rest;
    CHECK(sl::module_of("logs: 3 removed", &rest) == "logs" && rest == "3 removed");
    CHECK(sl::module_of("a b: c", &rest) == "app" && rest == "a b: c");
    CHECK(sl::module_of("averyveryverylongword: x", &rest) == "app" && rest == "averyveryverylongword: x");
    CHECK(sl::module_of("done: ", &rest) == "done" && rest.empty());
    CHECK(sl::module_of("-x: y", &rest) == "app");
    CHECK(sl::module_of("x:y", &rest) == "app");
    // boreale-link reads what the kit writes (the agent's journal and the app's are one format).
    BlLogLine parsed;
    CHECK(bl_log_parse("12:00:05.042 D net took 12 ms", &parsed) && parsed.level == BL_LOG_DEBUG &&
          std::string(parsed.module) == "net" && std::string(parsed.text) == "took 12 ms" && parsed.ms == 42);
}

static void test_session()
{
    sl::reset();
    const std::string dir = paths::sessions_dir();
    // Before the file: in memory only.
    sl::add(NOW, 1, 'I', "before the file");
    CHECK(sl::current_name().empty());
    CHECK(sl::recent() == "12:00:00.001 I app before the file\n");

    const std::string name = sl::start(dir, NOW, "=== KitTest session ===\nbuild   : test\n\n");
    CHECK(name == "session_20261015_120000.txt");
    CHECK(sl::current_name() == name);
    // Started again: the same file.
    CHECK(sl::start(dir, NOW + 1, "other\n") == name);
    sl::add(NOW + 2, 500, 'W', "a warning");
    std::string text = read(dir + "/" + name);
    CHECK(text == "=== KitTest session ===\nbuild   : test\n\n12:00:00.001 I app before the file\n"
                  "12:00:02.500 W app a warning\n");
    CHECK(!sl::finished(text));
    CHECK(sl::end_reason(text).empty());

    sl::end("clean exit");
    sl::add(NOW + 3, 0, 'I', "after the end");   // memory only
    sl::end("twice");
    text = read(dir + "/" + name);
    CHECK(sl::finished(text));
    CHECK(sl::end_reason(text) == "clean exit");
    CHECK(text.find("after the end") == std::string::npos && text.find("twice") == std::string::npos);
    CHECK(sl::recent().find("after the end") != std::string::npos);

    // Ended ahead of a restart the console then refused: the run goes on, and
    // stopping there is no clean end.
    sl::reset();
    const std::string restarted = sl::start(dir, NOW + 60, "h\n\n");
    sl::add(NOW, 1, 'I', "restart asked");   // waits in memory
    sl::end("console restart");
    text = read(dir + "/" + restarted);
    CHECK(text.find("I app restart asked\n") != std::string::npos);
    CHECK(sl::end_reason(text) == "console restart");
    sl::Unfinished left;
    CHECK(!sl::unfinished(dir, "", &left));   // no crash file at the next start
    sl::resume();
    sl::add(NOW, 2, 'E', "refused");
    CHECK(!sl::finished(read(dir + "/" + restarted)));
    CHECK(sl::unfinished(dir, "", &left) && left.name == restarted);
    sl::end("clean exit");
    CHECK(sl::end_reason(read(dir + "/" + restarted)) == "clean exit");

    // Another run in the same second: the next free name.
    sl::reset();
    CHECK(sl::start(dir, NOW, "h\n\n") == "session_20261015_120000_1.txt");
    sl::reset();
}

static void test_batches()
{
    sl::reset();
    sl::configure({ sl::DEBUG, 512, 3 });
    const std::string dir = paths::logs_dir() + "/batches";
    const std::string name = sl::start(dir, NOW, "h\n\n");
    REQUIRE(!name.empty());
    const std::string path = dir + "/" + name;
    // An info line waits in memory, the file closed meanwhile ...
    sl::add(NOW, 1, 'I', "one");
    sl::add(NOW, 2, 'D', "two");
    CHECK(read(path) == "h\n\n");
    CHECK(!sl::due());
    CHECK(sl::recent().find("two") != std::string::npos);
    // ... and goes with the next lines once FLUSH_MS have passed.
    usleep((useconds_t)(sl::FLUSH_MS + 50) * 1000);
    CHECK(sl::due());
    sl::add(NOW, 3, 'I', "three");
    CHECK(read(path) == "h\n\n12:00:00.001 I app one\n12:00:00.002 D app two\n12:00:00.003 I app three\n");
    CHECK(!sl::due());
    // flush() writes what waits; a warning or an error goes at once.
    sl::add(NOW, 4, 'I', "four");
    sl::flush();
    CHECK(read(path).find("I app four\n") != std::string::npos);
    sl::flush();   // nothing waits: nothing written twice
    CHECK(count(read(path), "I app four\n") == 1);
    sl::add(NOW, 5, 'I', "five");
    sl::add(NOW, 6, 'E', "six");
    CHECK(read(path).find("I app five\n12:00:00.006 E app six\n") != std::string::npos);
    // More than the buffer holds: written as it fills, nothing lost.
    const std::string line(1000, 'y');
    for (int i = 0; i < 40; i++) sl::add(NOW, 0, 'I', line);
    CHECK(count(read(path), line) >= 32);
    sl::add(NOW, 7, 'I', std::string(sl::PENDING_BYTES + 10, 'z'));   // longer than the buffer
    sl::add(NOW, 8, 'I', "last words");
    // The end line after the lines still waiting.
    sl::end("clean exit");
    std::string text = read(path);
    CHECK(count(text, line) == 40 && count(text, std::string(sl::PENDING_BYTES + 10, 'z')) == 1);
    // At Debug the cost of the journal comes just before the end line.
    CHECK(text.find("I app last words\n") != std::string::npos);
    CHECK(text.find(" D journal cost: ") != std::string::npos);
    CHECK(text.find(" bytes in ") != std::string::npos && text.find(" writes (total ") != std::string::npos);
    CHECK(text.find("=== end: clean exit ===\n") == text.size() - strlen("=== end: clean exit ===\n"));
    sl::reset();

    // A crash: the lines still waiting, then its end line.
    const std::string crashed = sl::start(dir, NOW + 60, "h\n\n");
    REQUIRE(!crashed.empty());
    sl::add(NOW, 9, 'I', "just before");
    sl::end_crash("crash_20261015_120100.txt");
    text = read(dir + "/" + crashed);
    CHECK(text == "h\n\n12:00:00.009 I app just before\n=== end: crash, see logs/crashes/crash_20261015_120100.txt ===\n");
    sl::reset();
}

static void test_memory()
{
    sl::reset();
    // Over RING_LINES: the oldest go; each line cut on a whole character.
    for (size_t i = 0; i < sl::RING_LINES + 5; i++) sl::add(NOW, 0, 'I', "line " + std::to_string(i));
    std::string r = sl::recent();
    CHECK(count(r, "\n") == sl::RING_LINES);
    CHECK(r.find("I app line 4\n") == std::string::npos && r.compare(0, 26, "12:00:00.000 I app line 5\n") == 0);
    CHECK(r.compare(r.size() - std::strlen("I app line 84\n"), std::string::npos, "I app line 84\n") == 0);

    sl::reset();
    std::string longer(500, 'a');
    longer.replace(sl::LINE_BYTES - 16, 3, "\xC3\xA9\xC3");   // é across the cut, then half a character
    sl::add(NOW, 0, 'I', longer);
    r = sl::recent();
    CHECK(r.size() <= sl::LINE_BYTES - 1 && r.back() == '\n');
    // Never half of a UTF-8 sequence.
    CHECK((unsigned char)r[r.size() - 2] < 0x80 || ((unsigned char)r[r.size() - 2] & 0xC0) == 0x80);

    // A small buffer: the last lines that fit, whole.
    sl::reset();
    sl::add(NOW, 0, 'I', "one");
    sl::add(NOW, 0, 'I', "two");
    sl::add(NOW, 0, 'I', "three");
    char out[40];
    CHECK(sl::recent(out, sizeof(out)) == std::strlen(out));
    CHECK(std::string(out) == "12:00:00.000 I app three\n");
    char none[8];
    CHECK(sl::recent(none, sizeof(none)) == 0 && none[0] == '\0');
    sl::reset();
}

// The file rotates at max_kb: <name>.1 … .keep, the oldest dropped, the new
// file says where the lines before it are, and the end line goes in it.
static void test_rotation()
{
    sl::reset();
    sl::configure({ sl::INFO, 256, 2 });
    CHECK(sl::config().max_kb == 256 && sl::config().keep_files == 2);
    const std::string dir = paths::logs_dir() + "/big";
    const std::string name = sl::start(dir, NOW, "h\n\n");
    REQUIRE(!name.empty());
    const std::string path = dir + "/" + name;
    const std::string line(1000, 'x');
    for (int i = 0; i < 300; i++) sl::add(NOW, 0, 'I', line);   // ~300 KB: one rotation
    sl::flush();
    CHECK(fs::exists(path + ".1") && !fs::exists(path + ".2"));
    std::string text = read(path);
    CHECK(text.size() <= 256 * 1024 && text.compare(0, 13, "(continued: t") == 0);
    CHECK(text.find("in " + name + ".1, file 2 of this run") != std::string::npos);
    CHECK(read(path + ".1").compare(0, 3, "h\n\n") == 0);
    for (int i = 0; i < 700; i++) sl::add(NOW, 0, 'I', line);   // more rotations: only 2 parts stay
    sl::flush();
    CHECK(fs::exists(path + ".1") && fs::exists(path + ".2") && !fs::exists(path + ".3"));
    CHECK(read(path + ".1").size() <= 256 * 1024 && read(path + ".2").size() <= 256 * 1024);
    CHECK(text.find("file 2 of") != std::string::npos && read(path).find("file 4 of") != std::string::npos);
    // The end line still goes in the current file, and is what the run ended with.
    sl::end("clean exit");
    CHECK(sl::end_reason(read(path)) == "clean exit");
    // A setting out of range is clamped.
    sl::configure({ 9, 1, 99 });
    CHECK(sl::config().level == sl::VERBOSE && sl::config().max_kb == 256 && sl::config().keep_files == 10);
    sl::configure({});
    sl::reset();
}

// The threshold: the file keeps what it lets through, the memory (the crash
// files) up to Info whatever it says.
static void test_level()
{
    sl::reset();
    sl::configure({});
    CHECK(sl::enabled(sl::ERROR) && sl::enabled(sl::WARN) && sl::enabled(sl::INFO) && !sl::enabled(sl::DEBUG));
    const std::string dir = paths::logs_dir() + "/levels";
    const std::string name = sl::start(dir, NOW, "h\n\n");
    REQUIRE(!name.empty());
    sl::add(NOW, 1, 'D', "net", "debug at info");
    sl::add(NOW, 2, 'I', "net", "info at info");
    sl::flush();
    CHECK(read(dir + "/" + name) == "h\n\n12:00:00.002 I net info at info\n");
    CHECK(sl::recent().find("debug at info") == std::string::npos);

    sl::configure({ sl::DEBUG, 512, 3 });
    CHECK(sl::enabled(sl::DEBUG));
    sl::add(NOW, 3, 'D', "net", "debug at debug");
    sl::flush();
    CHECK(read(dir + "/" + name).find("12:00:00.003 D net debug at debug\n") != std::string::npos);

    // Verbose lets every level through; Warn keeps Error and Warn only.
    sl::configure({ sl::VERBOSE, 512, 3 });
    CHECK(sl::enabled(sl::DEBUG) && sl::enabled(sl::VERBOSE));
    sl::add(NOW, 6, 'V', "ipc", "verbose at verbose");
    sl::flush();
    CHECK(read(dir + "/" + name).find("12:00:00.006 V ipc verbose at verbose\n") != std::string::npos);
    sl::configure({ sl::DEBUG, 512, 3 });
    CHECK(!sl::enabled(sl::VERBOSE));
    sl::add(NOW, 7, 'V', "ipc", "verbose at debug");
    sl::configure({ sl::WARN, 512, 3 });
    CHECK(sl::enabled(sl::ERROR) && sl::enabled(sl::WARN) && !sl::enabled(sl::INFO));
    sl::add(NOW, 8, 'I', "net", "info at warn");
    sl::add(NOW, 9, 'W', "net", "warn at warn");
    sl::flush();
    const std::string warn_text = read(dir + "/" + name);
    CHECK(warn_text.find("verbose at debug") == std::string::npos && warn_text.find("info at warn") == std::string::npos &&
          warn_text.find("warn at warn") != std::string::npos);

    sl::configure({ sl::ERROR, 512, 3 });
    CHECK(sl::enabled(sl::ERROR) && !sl::enabled(sl::WARN) && !sl::enabled(sl::INFO));
    sl::add(NOW, 4, 'I', "net", "info at error");
    sl::add(NOW, 5, 'E', "net", "error at error");
    sl::flush();
    const std::string text = read(dir + "/" + name);
    CHECK(text.find("info at error") == std::string::npos && text.find("error at error") != std::string::npos);
    // ... but a crash report's lines still have the Info context.
    CHECK(sl::recent().find("info at error") != std::string::npos);
    sl::configure({});
    sl::reset();
}

static void test_unfinished()
{
    sl::reset();
    const std::string dir = paths::logs_dir() + "/runs";
    sl::Unfinished u;
    CHECK(!sl::unfinished(dir, "", &u));
    write(dir + "/session_20261013_100000.txt", "h\n\n10:00:00.000 I app old\n");   // never ended, reported before
    write(dir + "/session_20261014_100000.txt", "h\n\n10:00:00.000 I app a\n=== end: clean exit ===\n");
    CHECK(!sl::unfinished(dir, "", &u));
    write(dir + "/session_20261015_090000.txt", "h\n\n09:00:00.000 I app start\n09:00:01.000 E app last words\n");
    CHECK(sl::unfinished(dir, "", &u));
    CHECK(u.name == "session_20261015_090000.txt" && u.text.find("last words") != std::string::npos);
    // This run's own file does not count.
    const std::string name = sl::start(dir, NOW, "h\n\n");
    CHECK(sl::unfinished(dir, name, &u) && u.name == "session_20261015_090000.txt");
    // A long one: only its end is read, from a whole line.
    std::string longer = "h\n\n";
    for (int i = 0; i < 2000; i++) longer += "09:00:00.000 I app line " + std::to_string(i) + "\n";
    write(dir + "/session_20261015_090000.txt", longer + "09:00:01.000 E app last words\n");
    CHECK(sl::unfinished(dir, name, &u));
    CHECK(u.text.size() <= sl::TAIL_BYTES && u.text.compare(0, 13, "09:00:00.000 ") == 0);
    CHECK(sl::last_lines(u.text, 2) == "09:00:00.000 I app line 1999\n09:00:01.000 E app last words\n");
    write(dir + "/session_20261015_090000.txt", longer + "=== end: clean exit ===\n");
    CHECK(!sl::unfinished(dir, name, &u));
    write(dir + "/session_20261015_090000.txt", "h\n\n09:00:00.000 I app start\n09:00:01.000 E app last words\n");
    // Ended by a crash: not unfinished.
    write(dir + "/session_20261015_090000.txt", "h\n\n=== end: crash, see logs/crashes/crash_20261015_090001.txt ===\n");
    CHECK(!sl::unfinished(dir, name, &u));
    CHECK(sl::end_reason(read(dir + "/session_20261015_090000.txt")) == "crash, see logs/crashes/crash_20261015_090001.txt");
    sl::reset();

    CHECK(sl::last_lines("a\nb\nc\nd\n", 2) == "c\nd\n");
    CHECK(sl::last_lines("a\nb", 5) == "a\nb");
    CHECK(sl::last_lines("a\nb\n", 0).empty());
    CHECK(sl::end_reason("").empty() && sl::end_reason("\n\n").empty());
    CHECK(sl::end_reason("x\n=== end: clean exit ===") == "clean exit");
}

static void test_crash_files()
{
    sl::reset();
    const std::string crashes = paths::crashes_dir();
    // Not prepared: nothing written.
    CHECK(std::string(crash_report::write(NOW, "x", nullptr)).empty());

    const std::string session = sl::start(paths::sessions_dir(), NOW, "h\n\n");
    crash_report::prepare(crashes, "KitTest 9.9.9 (abc1234)", "", session);
    crash_report::prepare(crashes, "KitTest 9.9.9 (abc1234)", "firmware 22.5.0, Atmosphère 1.11.1, sysMMC, over a game",
                          session);
    sl::add(NOW, 10, 'I', "opening the activity tab");
    sl::add(NOW, 20, 'E', "something went wrong");

    std::string name = crash_report::write(NOW, "uncaught std::runtime_error: bad", "backtrace:\n  #0 kittest+0x10");
    CHECK(name == "crash_20261015_120000.txt");
    std::string text = read(crashes + "/" + name);
    CHECK(text.find("2026-10-15 12:00:00  KitTest 9.9.9 (abc1234): uncaught std::runtime_error: bad\n") == 0);
    CHECK(text.find("system  : firmware 22.5.0, Atmosphère 1.11.1, sysMMC, over a game\n") != std::string::npos);
    CHECK(text.find("session : logs/sessions/" + session + ", 0 s after the start\n") != std::string::npos);
    CHECK(text.find("\nbacktrace:\n  #0 kittest+0x10\n") != std::string::npos);
    CHECK(text.find("last lines logged (oldest first):\n12:00:00.010 I app opening the activity tab\n"
                    "12:00:00.020 E app something went wrong\n") != std::string::npos);
    // The first line keeps the date log_files reads.
    std::string st;
    CHECK(log_files::parse(name, log_files::CRASH, &st) && st == "20261015_120000");

    // Another in the same second, without the last lines.
    name = crash_report::write(NOW, "the run did not end", "last lines of x", false);
    CHECK(name == "crash_20261015_120000_1.txt");
    text = read(crashes + "/" + name);
    CHECK(text.find("last lines logged") == std::string::npos && text.find("last lines of x\n") != std::string::npos);

    // A CPU exception: the dump as the details, then the session ends on it.
    CrashDump d;
    std::memset(&d, 0, sizeof(d));
    d.desc = 0x101;
    d.esr = 0x92000006;
    d.far = 0x10;
    d.module_base = 0x8000000000ULL;
    d.module_size = 0x100000;
    d.pc = d.module_base + 0x4242;
    crash_report_cpu(&d);
    const auto crash_list = log_files::list(crashes, log_files::CRASH);
    REQUIRE(!crash_list.empty());
    text = read(crashes + "/" + crash_list[0]);
    CHECK(text.find("KitTest 9.9.9 (abc1234): cpu exception: data abort reading 0x0000000000000010 (a null pointer) "
                    "at kittest+0x4242\n") != std::string::npos);
    CHECK(text.find("\nregisters:\n") != std::string::npos);
    const std::string run = read(paths::sessions_dir() + "/" + session);
    CHECK(sl::end_reason(run) == "crash, see logs/crashes/" + crash_list[0]);
    // A clean end after it changes nothing.
    sl::end("clean exit");
    CHECK(sl::end_reason(read(paths::sessions_dir() + "/" + session)) == "crash, see logs/crashes/" + crash_list[0]);
    sl::reset();
}

// What the journal says it cost: lines by level, the ones kept in memory only,
// bytes, writes, the time of both; none of it counted for a refused line.
static void test_stats()
{
    sl::reset();
    CHECK(sl::stats().writes == 0 && sl::stats().bytes == 0 && sl::stats().add_ns == 0);
    sl::configure({ sl::INFO, 512, 3 });
    const std::string dir = paths::logs_dir() + "/stats";
    const std::string name = sl::start(dir, NOW, "h\n\n");
    REQUIRE(!name.empty());
    CHECK(sl::stats().writes == 1);   // the header and the lines before the file
    sl::add(NOW, 1, 'I', "one");
    sl::add(NOW, 2, 'D', "two");      // under the threshold, not kept in memory either
    sl::add(NOW, 3, 'V', "three");
    sl::add(NOW, 4, 'W', "four");     // at once: a write of its own
    const sl::Stats s = sl::stats();
    CHECK(s.lines[sl::INFO] == 1 && s.lines[sl::WARN] == 1 && s.lines[sl::DEBUG] == 0 && s.lines[sl::VERBOSE] == 0);
    CHECK(s.memory_only == 0);
    CHECK(s.bytes == sl::format(NOW, 1, 'I', "one").size() + sl::format(NOW, 4, 'W', "four").size());
    CHECK(s.writes == 2);
    CHECK(s.write_max_ns <= s.write_ns && s.add_max_ns <= s.add_ns && s.add_ns > 0);
    // Lowered to Debug, the file takes Debug lines; Verbose is still refused.
    sl::configure({ sl::DEBUG, 512, 3 });
    sl::add(NOW, 5, 'D', "five");
    sl::add(NOW, 6, 'V', "six");
    CHECK(sl::stats().lines[sl::DEBUG] == 1 && sl::stats().lines[sl::VERBOSE] == 0);
    // Raised to Error: an Info line is kept for the crash files only.
    sl::configure({ sl::ERROR, 512, 3 });
    sl::add(NOW, 7, 'I', "seven");
    CHECK(sl::stats().memory_only == 1 && sl::stats().lines[sl::INFO] == 1);
    // The text.
    sl::Stats f;
    f.lines[sl::WARN] = 2;
    f.lines[sl::VERBOSE] = 5;
    f.memory_only = 1;
    f.bytes = 300;
    f.writes = 4;
    f.write_ns = 3'500'000;
    f.write_max_ns = 2'000'000;
    f.writes_over_16 = 1;
    f.add_ns = 1'200'000;
    f.add_max_ns = 40'000;
    CHECK(sl::stats_text(f, 90) ==
          "cost: 7 lines in 90 s (E 0, W 2, I 0, D 0, V 5; 1 kept in memory only), 300 bytes in 4 writes (total 3.5 ms, "
          "longest 2.00 ms, 1 over 16 ms), add() 1.2 ms in all, longest 0.040 ms, 0 rotations");
    sl::reset();
    CHECK(sl::stats().writes == 0);
}

int main()
{
    setenv("TZ", "UTC", 1);
    tzset();
    TempDir tmp("session_log", TempDir::Enter);   // paths::data_dir() is ./kittest_data on the host

    test_format();
    test_session();
    test_batches();
    test_stats();
    test_memory();
    test_rotation();
    test_level();
    test_unfinished();
    test_crash_files();

    tmp.remove();
    return CHECK_DONE("session log file, memory, rotation, level, unfinished run and crash file assertions passed");
}
