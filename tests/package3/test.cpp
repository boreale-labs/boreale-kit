// package3: the header of the SD's package3 and the restart question.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "check.h"
#include "core/sysinfo.h"
#include "util/package3.hpp"

using namespace package3;

// A fake header: "PK31", the version at 0x38 (relstep, micro, minor, major), the revision at 0x3C.
static std::vector<unsigned char> fake(unsigned major, unsigned minor, unsigned micro, std::uint32_t rev, std::size_t size = 0x800)
{
    std::vector<unsigned char> b(size, 0xCC);
    if (size >= 4) std::memcpy(b.data(), "PK31", 4);
    if (size >= 0x40) {
        b[0x38] = 0; b[0x39] = (unsigned char)micro; b[0x3A] = (unsigned char)minor; b[0x3B] = (unsigned char)major;
        for (int i = 0; i < 4; i++) b[0x3C + i] = (unsigned char)(rev >> (8 * i));
    }
    return b;
}

static void test_parse()
{
    Header h;
    auto b = fake(1, 12, 3, 0xA1B2C3D4u);
    CHECK(parse(b.data(), b.size(), &h) == Read::Ok);
    CHECK(h.major == 1 && h.minor == 12 && h.micro == 3 && h.git_revision == 0xA1B2C3D4u);
    CHECK(parse(b.data(), HEADER_SIZE, &h) == Read::Ok);           // exactly the header
    CHECK(parse(b.data(), HEADER_SIZE - 1, &h) == Read::TooShort);
    CHECK(parse(nullptr, 100, &h) == Read::TooShort);
    CHECK(parse(b.data(), 0, &h) == Read::TooShort);
    b[0] = 'X';
    Header untouched; untouched.major = 7;
    CHECK(parse(b.data(), b.size(), &untouched) == Read::BadMagic && untouched.major == 7);
    CHECK(parse(b.data(), b.size(), nullptr) == Read::BadMagic);
}

static void test_file()
{
    char dir[] = "/tmp/package3_testXXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    const std::string root = dir, ams = root + "/atmosphere", file = path_on(root + "/");
    CHECK(file == ams + "/package3");
    REQUIRE(mkdir(ams.c_str(), 0700) == 0);
    Header h;
    CHECK(read_file(file, &h) == Read::Absent);
    auto write = [&](const std::vector<unsigned char>& b) {
        // Owner-only, like every file the program writes (fopen would ask for 0666).
        const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        REQUIRE(fd >= 0);
        std::FILE* f = ::fdopen(fd, "wb");
        REQUIRE(f != nullptr);
        std::fwrite(b.data(), 1, b.size(), f);
        std::fclose(f);
    };
    write(fake(1, 12, 0, 0x11223344u, 10));
    CHECK(read_file(file, &h) == Read::TooShort);
    write(fake(1, 12, 0, 0x11223344u));
    CHECK(read_file(file, &h) == Read::Ok && h.git_revision == 0x11223344u && h.minor == 12);
    // Only the head is read: a big file is no different.
    write(fake(2, 0, 1, 5, 3 * 1024 * 1024));
    CHECK(read_file(file, &h) == Read::Ok && h.major == 2 && h.micro == 1 && h.git_revision == 5);
    SysInfo info{};
    info.is_atmosphere = true; info.ams_valid = true; info.ams_major = 2; info.ams_micro = 1; info.ams_git_valid = true; info.ams_git = 0x00000005'12345678ULL;
    std::string detail;
    CHECK(check(root, info, &detail) == Restart::NotNeeded && detail.find("rev 00000005") != std::string::npos);
    info.ams_git = 0x00000006'12345678ULL;
    CHECK(check(root, info, &detail) == Restart::Needed);
    unlink(file.c_str());
    CHECK(check(root, info, &detail) == Restart::Unknown && detail == "package3 absent");
    rmdir(ams.c_str());
    rmdir(dir);
}

static Running run(bool ver, unsigned major, unsigned minor, unsigned micro, bool git, std::uint32_t rev)
{
    Running r;
    r.version_valid = ver; r.major = (std::uint8_t)major; r.minor = (std::uint8_t)minor; r.micro = (std::uint8_t)micro;
    r.git_valid = git; r.git_revision = rev;
    return r;
}

static void test_compare()
{
    Header sd;
    sd.major = 1; sd.minor = 12; sd.micro = 0; sd.git_revision = 0xAAAA0001u;
    // Same revision: nothing to do, whatever the version says.
    CHECK(compare(sd, run(true, 1, 12, 0, true, 0xAAAA0001u)) == Restart::NotNeeded);
    // Another revision of the same version (a rebuild): restart.
    CHECK(compare(sd, run(true, 1, 12, 0, true, 0xBBBB0002u)) == Restart::Needed);
    // Revision unread: the version decides.
    CHECK(compare(sd, run(true, 1, 12, 0, false, 0)) == Restart::NotNeeded);
    CHECK(compare(sd, run(true, 1, 11, 1, false, 0)) == Restart::Needed);
    // The file records no revision: the version decides too.
    Header norev = sd; norev.git_revision = 0;
    CHECK(compare(norev, run(true, 1, 12, 0, true, 0x1234u)) == Restart::NotNeeded);
    CHECK(compare(norev, run(true, 1, 13, 0, true, 0x1234u)) == Restart::Needed);
    // Nothing known of what runs.
    CHECK(compare(sd, run(false, 0, 0, 0, false, 0)) == Restart::Unknown);
    CHECK(compare(norev, run(false, 0, 0, 0, true, 7)) == Restart::Unknown);
}

static void test_running()
{
    SysInfo info{};
    CHECK(!running_from(info).version_valid && !running_from(info).git_valid);   // not Atmosphère
    info.ams_valid = true; info.ams_git_valid = true; info.ams_git = 0x1a2b3c4d'5e6f7081ULL;
    CHECK(!running_from(info).version_valid);                                    // kaiHEN or stock: nothing runs
    info.is_atmosphere = true; info.ams_major = 1; info.ams_minor = 12;
    const Running r = running_from(info);
    CHECK(r.version_valid && r.major == 1 && r.minor == 12 && r.git_valid && r.git_revision == 0x1a2b3c4du);   // the first 8 hex digits, as package3 carries
    CHECK(std::string(restart_name(Restart::Needed)) == "needed" && std::string(restart_name(Restart::Unknown)) == "unknown");
}

int main()
{
    test_parse();
    test_file();
    test_compare();
    test_running();
    return CHECK_DONE("package3");
}
