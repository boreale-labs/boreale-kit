// Host tests for source/util/backup_pack.cpp: a pack written and read back,
// another app's, a newer schema's, a file cut short or changed anywhere
// refused, an archive another tool packed again (deflate, an added file) read,
// and no entry name that leads out of its folder.
#include "check.h"

#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>
#include <zlib.h>

#include "util/backup_pack.hpp"
#include "util/sha256.hpp"
#include "util/zip_write.hpp"

using backup_pack::Pack;
using backup_pack::Status;

static std::tm when()
{
    std::tm t{};
    t.tm_year = 126, t.tm_mon = 11, t.tm_mday = 22, t.tm_hour = 18, t.tm_min = 30;
    return t;
}

static Pack sample()
{
    Pack p;
    p.app = "PlayGuard";
    p.version = "1.5.0";
    p.created = "2026-12-22 18:30";
    p.about = { { "system", "emummc" }, { "console", "abcd" } };
    p.files = { { "a.json", "{}\n" }, { "systems/emummc/covers/01.jpg", std::string("\xFF\xD8\0\x01", 4) }, { "empty.json", "" } };
    return p;
}

static void test_round_trip()
{
    const Pack p = sample();
    const std::string bytes = backup_pack::write(when(), p);
    Pack back;
    CHECK(backup_pack::read(bytes, "PlayGuard", &back) == Status::Ok);
    CHECK(back.version == p.version && back.created == p.created && back.about == p.about && back.files == p.files);
    CHECK(backup_pack::read(bytes, "Pulka", &back) == Status::OtherApp);
}

static void test_damaged()
{
    const std::string bytes = backup_pack::write(when(), sample());
    Pack untouched;
    untouched.app = "kept";
    // Cut anywhere, it gives nothing.
    for (size_t n = 0; n < bytes.size(); n++) {
        const Status st = backup_pack::read(bytes.substr(0, n), "PlayGuard", &untouched);
        CHECK(st == (n < 4 ? Status::NotABackup : Status::Damaged));
    }
    CHECK(untouched.app == "kept" && untouched.files.empty());
    // One byte of an entry changed.
    std::string changed = bytes;
    const size_t at = changed.find(std::string("\xFF\xD8\0\x01", 4));
    CHECK(at != std::string::npos);
    changed[at + 3] = 2;
    CHECK(backup_pack::read(changed, "PlayGuard", &untouched) == Status::Damaged);
    // Any byte changed: never a crash, never other content taken for good.
    const Pack p = sample();
    for (size_t i = 0; i < bytes.size(); i++) {
        std::string s = bytes;
        s[i] = (char)(s[i] ^ 0x55);
        Pack out;
        if (backup_pack::read(s, "PlayGuard", &out) == Status::Ok) CHECK(out.files == p.files);
    }
    CHECK(backup_pack::read("no zip at all", "PlayGuard", &untouched) == Status::NotABackup);
    CHECK(backup_pack::read(zip_write::stored(when(), { { "readme.txt", "hello" } }), "PlayGuard", &untouched) == Status::NotABackup);
}

static std::string with_manifest(const std::string& manifest, const std::string& a = "{}\n")
{
    return zip_write::stored(when(), { { "manifest.json", manifest }, { "a.json", a } });
}

static std::string sha(const std::string& s)
{
    Sha256 h;
    h.update(std::string_view(s));
    return h.hex();
}

static void test_schema()
{
    Pack out;
    const std::string files = R"("files":[{"name":"a.json","size":3,"sha256":")" + sha("{}\n") + "\"}]}";
    const std::string head = R"({"kind":"full-backup","app":"PlayGuard",)";
    // A key this version does not know is skipped.
    CHECK(backup_pack::read(with_manifest(head + R"("schema":1,"later":[1],)" + files), "PlayGuard", &out) == Status::Ok);
    CHECK(out.files.size() == 1);
    CHECK(backup_pack::read(with_manifest(head + R"("schema":2,)" + files), "PlayGuard", &out) == Status::Newer);
    CHECK(backup_pack::read(with_manifest(head + files), "PlayGuard", &out) == Status::NotABackup);
    // The manifest and the archive disagree.
    CHECK(backup_pack::read(with_manifest(head + R"("schema":1,)" + files, "[]\n"), "PlayGuard", &out) == Status::Damaged);
    CHECK(backup_pack::read(with_manifest(head + R"("schema":1,"files":[{"name":"b.json","size":0,"sha256":""}]})"), "PlayGuard", &out) ==
          Status::Damaged);
}

static void put(std::string& s, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; i++) s += (char)(v >> (8 * i));
}

// What a computer makes of it when it packs the files again.
static std::string deflated(const std::vector<std::pair<std::string, std::string>>& files)
{
    std::string out, central;
    for (const auto& [name, data] : files) {
        z_stream z{};
        REQUIRE(deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
        std::string packed(deflateBound(&z, data.size()), '\0');
        z.next_in = (Bytef*)data.data(), z.avail_in = (uInt)data.size();
        z.next_out = (Bytef*)packed.data(), z.avail_out = (uInt)packed.size();
        REQUIRE(deflate(&z, Z_FINISH) == Z_STREAM_END);
        packed.resize(z.total_out);
        deflateEnd(&z);
        const uint32_t crc = (uint32_t)crc32(0, (const Bytef*)data.data(), (uInt)data.size()), at = (uint32_t)out.size();
        std::string common;
        put(common, 20, 2), put(common, 0, 2), put(common, 8, 2), put(common, 0, 4);
        put(common, crc, 4), put(common, (uint32_t)packed.size(), 4), put(common, (uint32_t)data.size(), 4);
        put(common, (uint32_t)name.size(), 2), put(common, 0, 2);
        put(out, 0x04034B50, 4), out += common + name + packed;
        put(central, 0x02014B50, 4), put(central, 20, 2), central += common;
        put(central, 0, 2), put(central, 0, 2), put(central, 0, 2), put(central, 0, 4), put(central, at, 4);
        central += name;
    }
    const uint32_t at = (uint32_t)out.size();
    out += central;
    put(out, 0x06054B50, 4), put(out, 0, 4), put(out, (uint32_t)files.size(), 2), put(out, (uint32_t)files.size(), 2);
    put(out, (uint32_t)central.size(), 4), put(out, at, 4), put(out, 5, 2);
    return out + "hello";   // and a comment
}

static void test_packed_again()
{
    const std::string manifest = R"({"schema":1,"kind":"full-backup","app":"PlayGuard","files":[{"name":"a.json","size":3,"sha256":")" +
                                 sha("{}\n") + "\"}]}";
    Pack out;
    CHECK(backup_pack::read(deflated({ { "a.json", "{}\n" }, { ".DS_Store", "junk" }, { "manifest.json", manifest } }), "PlayGuard", &out) ==
          Status::Ok);
    CHECK(out.files.size() == 1 && out.files["a.json"] == "{}\n");
}

static void test_names()
{
    for (const char* ok : { "a.json", "systems/emummc/activity/2026.json", "profiles/School week.json", "a..b" }) CHECK(backup_pack::safe_name(ok));
    for (const char* bad : { "", "/a", "a/", "a//b", "../a", "a/../b", ".", "a/.", "a\\b", "sdmc:/a", "manifest.json", "\xC3\xA9" })
        CHECK(!backup_pack::safe_name(bad));
    Pack p = sample();
    p.files["../out"] = "x";
    CHECK(backup_pack::write(when(), p).empty());
    // Read from a file somebody made.
    Pack out;
    const std::string manifest = R"({"schema":1,"kind":"full-backup","app":"PlayGuard","files":[{"name":"../a","size":1,"sha256":")" + sha("x") + "\"}]}";
    CHECK(backup_pack::read(zip_write::stored(when(), { { "manifest.json", manifest }, { "../a", "x" } }), "PlayGuard", &out) == Status::Damaged);
    // Too much of it.
    p = sample();
    p.files["big"] = std::string(backup_pack::MAX_BYTES, 'x');
    CHECK(backup_pack::write(when(), p).empty());
}

int main()
{
    test_round_trip();
    test_damaged();
    test_schema();
    test_packed_again();
    test_names();
    return CHECK_DONE("backup_pack: all tests passed");
}
