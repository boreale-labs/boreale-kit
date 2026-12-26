// Host tests for util/paths.hpp: a file read whole, or not at all.
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include <string>

#include "util/paths.hpp"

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
    return CHECK_DONE("paths tests passed");
}
