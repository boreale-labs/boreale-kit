// Host tests for source/util/backup_pack.cpp: a pack written and read back,
// another app's, a newer schema's, a file cut short or changed anywhere
// refused, an archive another tool packed again (deflate, an added file) read,
// no entry name that leads out of its folder, each JSON entry compressed on
// its own, and a pack of before (all stored) still read.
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

// A pack as the versions before compression wrote it, every entry stored: the
// backups already on a server or a card, byte for byte.
static const char* const STORED_PACK =
    "504b0304140000000000c093965dae1ffe20b0010000b00100000d0000006d616e69666573742e6a736f6e7b0a2020226162"
    "6f7574223a207b7d2c0a202022617070223a2022506c61794775617264222c0a20202263726561746564223a202232303236"
    "2d31322d32322031383a3330222c0a20202266696c6573223a205b0a202020207b0a202020202020226e616d65223a202261"
    "2e6a736f6e222c0a20202020202022736861323536223a202265386336323865646339393638656630633636386635346530"
    "626132363336623335353033333537656231616361306464633832386165616365343332663637222c0a2020202020202273"
    "697a65223a20390a202020207d2c0a202020207b0a202020202020226e616d65223a2022636f766572732f782e6a7067222c"
    "0a20202020202022736861323536223a20223632653635663631356238346135663232303065326266666639386537663833"
    "6562383261623963313139333564306162366432633033386533363432363161222c0a2020202020202273697a65223a2034"
    "0a202020207d0a20205d2c0a2020226b696e64223a202266756c6c2d6261636b7570222c0a202022736368656d61223a2031"
    "2c0a20202276657273696f6e223a2022312e352e30220a7d0a504b0304140000000000c093965dfaa1475c09000000090000"
    "0006000000612e6a736f6e7b2261223a20317d0a504b0304140000000000c093965df38ddc0b04000000040000000c000000"
    "636f766572732f782e6a7067ffd80001504b01021400140000000000c093965dae1ffe20b0010000b00100000d0000000000"
    "0000000000000000000000006d616e69666573742e6a736f6e504b01021400140000000000c093965dfaa1475c0900000009"
    "0000000600000000000000000000000000db010000612e6a736f6e504b01021400140000000000c093965df38ddc0b040000"
    "00040000000c0000000000000000000000000008020000636f766572732f782e6a7067504b05060000000003000300a90000"
    "00360200000000";

static std::string from_hex(const std::string& hex)
{
    std::string out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) out += (char)std::stoi(hex.substr(i, 2), nullptr, 16);
    return out;
}

static void test_stored_pack_still_read()
{
    Pack out;
    CHECK(backup_pack::read(from_hex(STORED_PACK), "PlayGuard", &out) == Status::Ok);
    CHECK(out.version == "1.5.0" && out.created == "2026-12-22 18:30");
    CHECK(out.files.size() == 2 && out.files["a.json"] == "{\"a\": 1}\n" &&
          out.files["covers/x.jpg"] == std::string("\xFF\xD8\0\x01", 4));
}

// An entry as the archive's directory lists it.
struct Listed
{
    std::string name, packed;
    uint32_t    method = 0, size = 0, crc = 0;
};

static std::vector<Listed> directory(const std::string& z)
{
    const auto u16 = [&z](size_t at) { return (uint32_t)(uint8_t)z.at(at) | (uint32_t)(uint8_t)z.at(at + 1) << 8; };
    const auto u32 = [&u16](size_t at) { return u16(at) | u16(at + 2) << 16; };
    const size_t end = z.size() - 22;
    std::vector<Listed> out;
    for (size_t at = u32(end + 16), n = 0; n < u16(end + 10); n++) {
        const size_t name_len = u16(at + 28), local = u32(at + 42);
        Listed e;
        e.name = z.substr(at + 46, name_len);
        e.method = u16(at + 10), e.crc = u32(at + 16), e.size = u32(at + 24);
        e.packed = z.substr(local + 30 + u16(local + 26) + u16(local + 28), u32(at + 20));
        out.push_back(e);
        at += 46 + name_len + u16(at + 30) + u16(at + 32);
    }
    return out;
}

// One entry opened alone, with nothing of the others: what a partial download does.
static std::string alone(const Listed& e)
{
    if (e.method == 0) return e.packed;
    std::string out(e.size + 1, '\0');
    z_stream s{};
    REQUIRE(inflateInit2(&s, -MAX_WBITS) == Z_OK);
    s.next_in = (Bytef*)e.packed.data(), s.avail_in = (uInt)e.packed.size();
    s.next_out = (Bytef*)out.data(), s.avail_out = (uInt)out.size();
    CHECK(inflate(&s, Z_FINISH) == Z_STREAM_END);
    out.resize(s.total_out);
    inflateEnd(&s);
    return out;
}

static void test_each_entry_compressed()
{
    Pack p = sample();
    std::string activity = "[";
    for (int i = 0; i < 500; i++) activity += "{\"title\": \"0100000000000001\", \"minutes\": " + std::to_string(i) + "},";
    activity += "{}]\n";
    p.files["activity/2026.json"] = activity;
    p.files["covers/repeats.jpg"] = std::string(4000, 'x');   // a picture is left as it is, whatever it would gain
    const std::string bytes = backup_pack::write(when(), p);
    const std::vector<Listed> entries = directory(bytes);
    REQUIRE(entries.size() == p.files.size() + 1);
    CHECK(entries[0].name == "manifest.json" && entries[0].method == 8);
    for (size_t i = 1; i < entries.size(); i++) {
        const Listed& e = entries[i];
        const std::string& data = p.files.at(e.name);
        CHECK(e.size == data.size() && alone(e) == data);
        CHECK(e.crc == (uint32_t)crc32(0, (const Bytef*)data.data(), (uInt)data.size()));
        CHECK(e.packed.size() <= data.size());
        if (e.name == "activity/2026.json") CHECK(e.method == 8 && e.packed.size() < data.size() / 4);
        // Too small to gain anything, or not JSON: stored.
        else CHECK(e.method == 0);
    }
    Pack back;
    CHECK(backup_pack::read(bytes, "PlayGuard", &back) == Status::Ok && back.files == p.files);
}

// The index alone, then some of the files: nothing else is asked for.
static void test_in_part()
{
    Pack p = sample();
    p.files["covers/big.jpg"] = std::string(200000, 'x');
    const std::string bytes = backup_pack::write(when(), p);
    size_t asked = 0, calls = 0;
    const backup_pack::Fetch fetch = [&](uint64_t offset, size_t size, std::string* out) {
        CHECK(offset <= bytes.size() && size <= bytes.size() - offset);
        asked += size, calls++;
        *out = bytes.substr(offset, size);
        return true;
    };
    backup_pack::Index index;
    REQUIRE(backup_pack::open_index(bytes.size(), fetch, &index) == Status::Ok);
    CHECK(index.files.size() == p.files.size() && index.head.app == "PlayGuard" && index.head.about == p.about);
    Pack back;
    calls = 0;
    REQUIRE(backup_pack::read_files(index, fetch, { "a.json", "empty.json", "no such file" }, &back) == Status::Ok);
    CHECK(back.files.size() == 2 && back.files["a.json"] == "{}\n" && back.files.count("empty.json"));
    CHECK(back.created == p.created && asked < 2000);
    // Records that follow one another: one request.
    std::set<std::string> all;
    for (const auto& [name, data] : p.files) all.insert(name);
    calls = 0;
    REQUIRE(backup_pack::read_files(index, fetch, all, &back) == Status::Ok);
    CHECK(calls == 1 && back.files == p.files);

    // A fetch that fails, or bytes that are not the manifest's, give nothing.
    Pack untouched;
    CHECK(backup_pack::read_files(index, [](uint64_t, size_t, std::string*) { return false; }, all, &untouched) == Status::Damaged);
    CHECK(untouched.files.empty());
    std::string changed = bytes;
    changed[index.files.front().to - 1] ^= 1;
    CHECK(backup_pack::read_files(
              index, [&](uint64_t o, size_t n, std::string* out) { return *out = changed.substr(o, n), true; }, all,
              &untouched) == Status::Damaged);
    for (size_t n : { size_t(0), size_t(21), bytes.size() - 1 }) {
        backup_pack::Index none;
        CHECK(backup_pack::open_index(n, fetch, &none) != Status::Ok);
    }
}

int main()
{
    test_round_trip();
    test_damaged();
    test_in_part();
    test_schema();
    test_packed_again();
    test_names();
    test_stored_pack_still_read();
    test_each_entry_compressed();
    return CHECK_DONE("backup_pack: all tests passed");
}
