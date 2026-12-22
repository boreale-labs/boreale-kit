// util/icon_cache: the LRU of pictures (entry and byte bounds, the least
// recently used goes first, a read renews and contains() does not, erased,
// a value too heavy is not kept and takes the old one with it), the size a
// picture is reduced to, the mean of the covered pixels, and the size bound
// of a folder (the oldest files go first, nothing under the bound, a missing
// folder).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "temp_dir.hpp"
#include "util/icon_cache.hpp"

namespace
{
namespace fs = std::filesystem;
using Lru = icon_cache::Lru<int>;
using ById = icon_cache::Lru<int, uint64_t>;

std::shared_ptr<const int> v(int n) { return std::make_shared<const int>(n); }

void test_entries()
{
    Lru lru(2, 1000);
    lru.put("a", v(1), 10);
    lru.put("b", v(2), 10);
    CHECK(lru.get("a") && *lru.get("a") == 1);   // a renewed: b is the oldest
    lru.put("c", v(3), 10);
    CHECK(lru.size() == 2);
    CHECK(!lru.get("b"));
    CHECK(lru.get("a") && lru.get("c"));
}

void test_bytes()
{
    Lru lru(10, 100);
    lru.put("a", v(1), 60);
    lru.put("b", v(2), 30);
    CHECK(lru.bytes() == 90);
    lru.put("c", v(3), 30);   // 120 > 100: a, the oldest, goes
    CHECK(!lru.get("a") && lru.get("b") && lru.get("c"));
    CHECK(lru.bytes() == 60);
    lru.put("huge", v(4), 101);   // heavier than the whole budget: not kept
    CHECK(!lru.get("huge") && lru.bytes() == 60);
    lru.put("b", v(5), 10);   // replaced, its weight too
    CHECK(*lru.get("b") == 5 && lru.bytes() == 40 && lru.size() == 2);
    lru.put("none", nullptr, 1);
    CHECK(lru.size() == 2);
    lru.put("b", v(6), 101);   // too heavy now: the former b is not served for it
    CHECK(!lru.get("b") && lru.bytes() == 30 && lru.size() == 1);
    lru.clear();
    CHECK(lru.size() == 0 && lru.bytes() == 0 && !lru.get("c"));
}

// By title ID, bounded by their number alone.
void test_by_id()
{
    ById lru(3);
    lru.put(900, v(1));
    lru.put(10, v(2));
    lru.put(500, v(3));
    CHECK(lru.contains(900));   // looked at, not used: still the oldest
    lru.put(20, v(4));          // the oldest goes, not the smallest ID
    CHECK(!lru.contains(900) && lru.contains(10) && lru.contains(500) && lru.contains(20));
    const std::shared_ptr<const int> held = lru.get(10);
    REQUIRE(held);
    lru.erase(10);
    lru.erase(42);
    CHECK(!lru.contains(10) && lru.size() == 2 && *held == 2);   // still its reader's
    for (uint64_t id = 1000; id < 1500; id++) lru.put(id, v((int)id));
    CHECK(lru.size() == 3 && lru.contains(1499) && lru.contains(1497) && !lru.contains(1496));
}

void test_fit()
{
    using icon_cache::fit;
    CHECK(fit(256, 256, 88, 88) == std::make_pair(88, 88));
    CHECK(fit(64, 64, 88, 88) == std::make_pair(64, 64));   // smaller: its own size
    CHECK(fit(256, 128, 88, 88) == std::make_pair(88, 44));
    CHECK(fit(128, 256, 88, 88) == std::make_pair(44, 88));
    CHECK(fit(400, 100, 200, 10) == std::make_pair(40, 10));   // the tighter bound decides
    CHECK(fit(1000, 1, 88, 88) == std::make_pair(88, 1));      // never 0 high
    CHECK(fit(0, 10, 88, 88) == std::make_pair(0, 10));        // a bad size, no bound: left alone
    CHECK(fit(100, 100, 0, 50) == std::make_pair(100, 100));
    CHECK(fit(2000000000, 2000000000, 1000000000, 1000000000) == std::make_pair(1000000000, 1000000000));
}

void test_shrink()
{
    using icon_cache::shrink;
    // 4 x 2 to 2 x 1: each pixel the mean of a 2 x 2 block, alpha too, rounded.
    const uint8_t src[4 * 2 * 4] = {
        0, 0,   0, 255, 100, 0, 0,   255, 10, 10, 10, 0, 10, 10, 10, 0,
        0, 100, 0, 255, 0,   0, 102, 255, 30, 30, 30, 0, 30, 30, 30, 100,
    };
    const std::vector<uint8_t> out = shrink(src, 4, 2, 2, 1);
    REQUIRE(out.size() == 2 * 1 * 4);
    CHECK(out[0] == 25 && out[1] == 25 && out[2] == 26 && out[3] == 255);   // 102 / 4 = 25.5
    CHECK(out[4] == 20 && out[5] == 20 && out[6] == 20 && out[7] == 25);

    // 256 to 88 (not a whole ratio): the left half black, the right half
    // white, still split down the middle.
    std::vector<uint8_t> halves(256 * 256 * 4, 0);
    for (size_t y = 0; y < 256; y++)
        for (size_t i = 128 * 4; i < 256 * 4; i++) halves[y * 256 * 4 + i] = 255;
    const std::vector<uint8_t> split = shrink(halves.data(), 256, 256, 88, 88);
    REQUIRE(split.size() == 88 * 88 * 4);
    CHECK(split[0] == 0 && split[43 * 4] == 0 && split[44 * 4] == 255 && split[87 * 4] == 255);

    // The same size: itself. Larger, or a bad one: nothing.
    CHECK(shrink(src, 4, 2, 4, 2) == std::vector<uint8_t>(src, src + sizeof src));
    CHECK(shrink(src, 4, 2, 8, 2).empty() && shrink(src, 4, 2, 0, 1).empty() && shrink(nullptr, 4, 2, 2, 1).empty());
}

void test_reduce()
{
    std::vector<uint8_t> out;
    int                  ow = 0, oh = 0;
    std::vector<uint8_t> big(400 * 100 * 4, 7);
    CHECK(icon_cache::reduce(big.data(), 400, 100, 100, 100, out, ow, oh));
    CHECK(ow == 100 && oh == 25 && out == std::vector<uint8_t>(100 * 25 * 4, 7));
    // Nothing to do: it fits, no bound, no pixels.
    out.assign(3, 9);
    CHECK(!icon_cache::reduce(big.data(), 400, 100, 400, 100, out, ow, oh));
    CHECK(!icon_cache::reduce(big.data(), 400, 100, 0, 0, out, ow, oh));
    CHECK(!icon_cache::reduce(nullptr, 400, 100, 10, 10, out, ow, oh));
    CHECK(out.size() == 3 && ow == 100 && oh == 25);   // untouched
}

void put_file(const fs::path& p, size_t size, int age_seconds)
{
    std::ofstream(p, std::ios::binary) << std::string(size, 'x');
    fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::seconds(age_seconds));
}

void test_prune()
{
    TempDir        tmp("icon_cache");
    const fs::path dir = tmp.path();
    fs::create_directories(dir / "sub");
    CHECK(icon_cache::prune_dir((dir / "missing").string(), 0) == 0);
    put_file(dir / "old", 40, 300);
    put_file(dir / "mid", 40, 200);
    put_file(dir / "new", 40, 100);
    put_file(dir / "sub" / "kept", 500, 1000);   // a sub-folder is left alone
    CHECK(icon_cache::prune_dir(dir.string(), 120) == 0);   // exactly at the bound
    CHECK(fs::exists(dir / "old"));
    CHECK(icon_cache::prune_dir(dir.string(), 100) == 1);   // the oldest goes
    CHECK(!fs::exists(dir / "old") && fs::exists(dir / "mid") && fs::exists(dir / "new"));
    CHECK(icon_cache::prune_dir(dir.string(), 40) == 1);
    CHECK(!fs::exists(dir / "mid") && fs::exists(dir / "new") && fs::exists(dir / "sub" / "kept"));
}
}   // namespace

int main()
{
    test_entries();
    test_bytes();
    test_by_id();
    test_fit();
    test_shrink();
    test_reduce();
    test_prune();
    return CHECK_DONE("icon_cache tests passed");
}
