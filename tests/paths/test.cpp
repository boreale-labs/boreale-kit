// Host tests for util/paths.hpp: a file read whole, or not at all, and a write
// while another reader has the file open (the SD card's FAT).
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/stat.h>

#include "util/paths.hpp"

namespace
{
// The SD card's FAT as the console sees it: a rename does not replace a file,
// and a file another process has open is not removed.
std::string s_held;           // the path held open
int         s_holds = 0;      // how many more removes of it are refused
int         s_waits = 0, s_waited_ms = 0;

int fat_remove(const char* p)
{
    if (s_held == p && s_holds > 0) {
        s_holds--;
        errno = EIO;
        return -1;
    }
    return std::remove(p);
}

int fat_rename(const char* from, const char* to)
{
    struct stat st;
    if (stat(to, &st) == 0) {
        errno = EEXIST;
        return -1;
    }
    return std::rename(from, to);
}

void fat_wait(int ms)
{
    s_waits++;
    s_waited_ms += ms;
}

const paths::CardOps FAT = { fat_remove, fat_rename, fat_wait };

void hold(const std::string& path, int removes)
{
    s_held  = path;
    s_holds = removes;
    s_waits = s_waited_ms = 0;
}

void test_fat_writes()
{
    paths::set_card_ops(&FAT);
    std::string out, why;

    // Read while it is saved, then closed: saved all the same.
    hold("", 0);
    CHECK(paths::atomic_write("state", "one", &why) && s_waits == 0);
    hold("state", 2);
    CHECK(paths::atomic_write("state", "two", &why));
    CHECK(paths::read_file("state", out) && out == "two");
    CHECK(s_waits == 2);

    // Held for good: refused after a short while, with both codes, and the
    // old file is still there.
    hold("state", 1000);
    why.clear();
    CHECK(!paths::atomic_write("state", "three", &why));
    CHECK(why.find("Could not rename the file: File exists (errno " + std::to_string(EEXIST) + ")") != std::string::npos);
    CHECK(why.find("old file not removed: errno " + std::to_string(EIO)) != std::string::npos);
    CHECK(s_waited_ms > 0 && s_waited_ms < 200);
    CHECK(paths::read_file("state", out) && out == "two");

    // The next write, with the reader gone, goes through.
    hold("", 0);
    CHECK(paths::atomic_write("state", "four", &why));
    CHECK(paths::read_file("state", out) && out == "four");
    CHECK(!paths::file_exists("state.tmp") && !paths::file_exists("state.part"));

    // Cut between the remove and the rename: the ".tmp" is what is read, and
    // a later write that cannot finish still keeps it.
    fs::write("gone.tmp", "only copy");
    CHECK(paths::read_file("gone", out) && out == "only copy");
    CHECK(paths::atomic_write("gone", "newer", &why) && paths::read_file("gone", out) && out == "newer");

    paths::set_card_ops(nullptr);
}

// A ".tmp" that is the only copy and cannot take its name (read right now):
// the write waits and then goes through; it is never removed first.
int s_refused_renames = 0;
int stuck_rename(const char* from, const char* to)
{
    if (s_refused_renames > 0 && std::string(from) == "lone.tmp") {
        s_refused_renames--;
        errno = EIO;
        return -1;
    }
    return fat_rename(from, to);
}

void test_lone_tmp()
{
    const paths::CardOps ops = { fat_remove, stuck_rename, fat_wait };
    paths::set_card_ops(&ops);
    std::string out, why;
    fs::write("lone.tmp", "only copy");
    s_refused_renames = 1000;
    CHECK(!paths::atomic_write("lone", "newer", &why));
    CHECK(paths::read_file("lone", out) && out == "only copy");
    s_refused_renames = 2;
    CHECK(paths::atomic_write("lone", "newer", &why) && paths::read_file("lone", out) && out == "newer");
    paths::set_card_ops(nullptr);
}
}   // namespace

int main()
{
    TempDir tmp("paths", TempDir::Enter);
    std::string out = "kept";
    // Larger than one read, with every byte value.
    std::string big;
    for (int i = 0; i < 20000; i++) big += (char)i;
    CHECK(paths::atomic_write("big", big) && paths::read_file("big", out) && out == big);
    CHECK(paths::atomic_write("empty", "") && paths::read_file("empty", out) && out.empty());
    out = "kept";
    CHECK(!paths::read_file("missing", out) && out == "kept");
    // It opens, then the read fails: no file, rather than an empty one that
    // the next save would write over it.
    CHECK(!paths::read_file("/proc/self/mem", out) && out == "kept");
    CHECK(!paths::read_file(".", out) && out == "kept");
    // Only the ".tmp" of a write cut short: read instead.
    fs::write("cut.tmp", "whole");
    CHECK(paths::read_file("cut", out) && out == "whole");
    test_fat_writes();
    test_lone_tmp();
    return CHECK_DONE("paths tests passed");
}
