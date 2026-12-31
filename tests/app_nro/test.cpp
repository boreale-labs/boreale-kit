// util/app_nro: the app's .nro moving to sd:/switch/boreale/, on a simulated
// SD card. A .nro here is its header, its assets and its NACP, as the real
// ones are laid out.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app_id.h"
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include "util/app_nro.hpp"
#include "util/paths.hpp"

namespace
{
constexpr int CUT = 42;
int           s_cut_at = 0, s_changes = 0;
bool          s_no_write = false;

void change()
{
    if (s_cut_at && ++s_changes == s_cut_at) _exit(CUT);
}
}   // namespace

// As the card's FAT: a rename refuses to replace a file.
extern "C" int rename(const char* from, const char* to) noexcept
{
    change();
    struct stat st;
    if (stat(from, &st) == 0 && stat(to, &st) == 0) {
        errno = EEXIST;
        return -1;
    }
    return (int)syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 0);
}
extern "C" int remove(const char* path) noexcept
{
    change();
    return (int)syscall(SYS_unlinkat, AT_FDCWD, path, 0);
}
extern "C" int rmdir(const char* path) noexcept
{
    change();
    return (int)syscall(SYS_unlinkat, AT_FDCWD, path, AT_REMOVEDIR);
}
extern "C" int fsync(int)
{
    change();
    if (!s_no_write) return 0;
    errno = ENOSPC;
    return -1;
}

namespace
{
const std::string ROOT  = "sd";
const std::string PLACE = "/switch/boreale/" APP_ID ".nro";
const std::string OLD   = "/switch/" APP_ID "/" APP_ID ".nro";
const std::string LOOSE = "/switch/" APP_ID ".nro";

std::string at(const std::string& p) { return ROOT + p; }

std::string nro(const std::string& version, const std::string& name = APP_NAME, const std::string& author = "JigSawFr")
{
    std::string out(0x100, '\0');
    const auto  word = [&out](size_t where, uint32_t v) {
        for (int i = 0; i < 4; i++) out[where + i] = (char)(v >> (8 * i));
    };
    std::memcpy(&out[0x10], "NRO0", 4);
    word(0x18, 0x100);
    std::string assets(0x38, '\0');
    std::memcpy(&assets[0], "ASET", 4);
    assets[0x18] = 0x38;
    assets[0x21] = 0x40;   // the NACP's size: 0x4000
    std::string nacp(0x4000, '\0');
    nacp.replace(0, name.size(), name);
    nacp.replace(0x200, author.size(), author);
    nacp.replace(0x3060, version.size(), version);
    return out + assets + nacp + std::string(200000, 'x') + version;
}

int start(const std::function<void()>& work)
{
    std::fflush(nullptr);
    const pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        const int before = *check_failures_();
        work();
        std::fflush(nullptr);
        _exit(*check_failures_() == before ? 0 : 1);
    }
    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid && WIFEXITED(status));
    if (WEXITSTATUS(status) != CUT) CHECK(WEXITSTATUS(status) == 0);
    return WEXITSTATUS(status);
}

void test_info()
{
    TempDir tmp("app_nro", TempDir::Enter);
    fs::write(at(OLD), nro("1.4.0"));
    const auto i = app_nro::info(at(OLD));
    CHECK(i && i->name == APP_NAME && i->author == "JigSawFr" && i->version == "1.4.0");
    fs::write(at(OLD), "not a nro");
    CHECK(!app_nro::info(at(OLD)));
    fs::write(at(OLD), nro("1.4.0").substr(0, 500));   // cut short
    CHECK(!app_nro::info(at(OLD)));
    CHECK(!app_nro::info(at("/missing.nro")));
}

// The whole move: the earlier copy starts, then the new one.
void test_move()
{
    TempDir tmp("app_nro", TempDir::Enter);
    const std::string build = nro("1.5.0");
    fs::write(at(OLD), build);
    fs::write(at(OLD) + ".previous", nro("1.4.0"));
    fs::write(at(OLD) + ".old", "left by an update");
    fs::write(at("/switch/" APP_ID "/LICENSE.txt"), "licence");
    start([&build]() {
        const auto r = app_nro::take(ROOT, OLD, "1.5.0");
        CHECK(r.launch == PLACE && !r.failed);
        CHECK(fs::read(at(PLACE)) == build && !fs::exists(at(PLACE) + ".part"));
        CHECK(fs::read(at(OLD)) == build);   // still running: not removed yet
        CHECK(fs::exists(at(PLACE) + ".previous"));
    });
    start([&build]() {
        CHECK(app_nro::take(ROOT, PLACE, "1.5.0").launch.empty());
        const auto r = app_nro::remove_earlier(ROOT, PLACE, "1.5.0");
        CHECK(r.removed == 3 && !r.failed);
        CHECK(!fs::exists(at("/switch/" APP_ID)) && fs::read(at(PLACE)) == build);
    });
    start([]() { CHECK(app_nro::remove_earlier(ROOT, PLACE, "1.5.0").removed == 0); });
}

// Two copies, from a zip unpacked by hand: the new one removes the other; a
// newer one is not lost.
void test_two()
{
    TempDir tmp("app_nro", TempDir::Enter);
    fs::write(at(PLACE), nro("1.5.0"));
    fs::write(at(OLD), nro("1.4.0"));
    fs::write(at(LOOSE), nro("1.4.0"));
    fs::write(at("/switch/" APP_ID "/history.csv"), "theirs");
    start([]() {
        CHECK(app_nro::remove_earlier(ROOT, PLACE, "1.5.0").removed == 2);
        CHECK(!fs::exists(at(OLD)) && !fs::exists(at(LOOSE)));
        CHECK(fs::exists(at("/switch/" APP_ID "/history.csv")) && fs::exists(at("/switch")));
    });

    // The earlier one newer (an update installed there): kept, and it takes
    // the new place when started.
    const std::string newer = nro("1.6.0");
    fs::write(at(OLD), newer);
    start([]() {
        CHECK(app_nro::remove_earlier(ROOT, PLACE, "1.5.0").removed == 0);
        CHECK(fs::exists(at(OLD)));
    });
    start([&newer]() {
        CHECK(app_nro::take(ROOT, OLD, "1.6.0").launch == PLACE);
        CHECK(fs::read(at(PLACE)) == newer);
    });

    // An older one started while a newer is at the new place: that one starts,
    // untouched.
    fs::write(at(OLD), nro("1.4.0"));
    start([&newer]() {
        CHECK(app_nro::take(ROOT, OLD, "1.4.0").launch == PLACE);
        CHECK(fs::read(at(PLACE)) == newer);
    });

    // Not ours at an earlier place: left.
    fs::write(at(LOOSE), nro("1.0.0", APP_NAME, "someone else"));
    start([]() {
        app_nro::remove_earlier(ROOT, PLACE, "1.6.0");
        CHECK(fs::exists(at(LOOSE)));
    });
}

void test_elsewhere()
{
    TempDir tmp("app_nro", TempDir::Enter);
    fs::write(at("/switch/games/" APP_ID ".nro"), nro("1.5.0"));
    start([]() {
        for (const std::string& self : { std::string(), std::string("/switch/games/" APP_ID ".nro") }) {
            CHECK(app_nro::take(ROOT, self, "1.5.0").launch.empty());
            CHECK(app_nro::remove_earlier(ROOT, self, "1.5.0").removed == 0);
        }
        CHECK(!fs::exists(at("/switch/boreale")));
        // Never without the new one in place.
        CHECK(app_nro::remove_earlier(ROOT, PLACE, "1.5.0").removed == 0);
    });
}

// The card full: the app stays where it is, nothing left half-written.
void test_full()
{
    TempDir tmp("app_nro", TempDir::Enter);
    fs::write(at(OLD), nro("1.5.0"));
    start([]() {
        s_no_write   = true;
        const auto r = app_nro::take(ROOT, OLD, "1.5.0");
        CHECK(r.launch.empty() && r.failed);
        CHECK(!fs::exists(at(PLACE)) && !fs::exists(at(PLACE) + ".part") && fs::exists(at(OLD)));
    });
}

// Cut before each change: a whole .nro starts at all times, and the next
// starts finish.
void test_cut()
{
    const std::string build = nro("1.5.0"), before = nro("1.4.0");
    for (const bool over : { false, true }) {
        int cuts = 0;
        for (int n = 1;; n++) {
            TempDir tmp("app_nro", TempDir::Enter);
            fs::write(at(OLD), build);
            fs::write(at(OLD) + ".previous", before);
            fs::write(at("/switch/" APP_ID "/LICENSE.txt"), "licence");
            if (over) fs::write(at(PLACE), before);
            const int how = start([n]() {
                s_cut_at = n;
                app_nro::take(ROOT, OLD, "1.5.0");
                app_nro::remove_earlier(ROOT, PLACE, "1.5.0");
                s_cut_at = 0;
            });
            if (how != CUT) break;
            cuts++;
            CHECK(fs::content_of(at(OLD)) == build || fs::content_of(at(PLACE)) == build);
            start([&]() {
                // The one the person can start: the new place once it is whole.
                if (fs::content_of(at(PLACE)) != build) CHECK(app_nro::take(ROOT, OLD, "1.5.0").launch == PLACE);
                app_nro::remove_earlier(ROOT, PLACE, "1.5.0");
                CHECK(fs::content_of(at(PLACE)) == build && !fs::exists(at(OLD)));
                CHECK(fs::content_of(at(PLACE) + ".previous") == before);
            });
        }
        CHECK(cuts > 3);
    }
}
}   // namespace

int main()
{
    test_info();
    test_move();
    test_two();
    test_elsewhere();
    test_full();
    test_cut();
    return CHECK_DONE("app nro: moved, two copies, elsewhere, full card, each cut passed");
}
