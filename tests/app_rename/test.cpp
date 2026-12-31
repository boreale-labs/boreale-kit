// util/app_rename.cpp (and reseal() of util/secret_box): an app takes over
// what it kept under its earlier name, from a folder another program writes
// in too. The calls that change the card go through this file's own rename,
// mkdir, rmdir, remove and fsync, so that a run can be cut at each of them, or
// told that the card is full; its rename refuses to replace a file, as FAT's
// does. Each run is a process of its own, as each start of the app is.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cctype>
#include <cerrno>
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
#include "core/device_key.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include "util/app_rename.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"

namespace
{
constexpr int CUT = 42;   // the exit status of a run cut short

int         s_cut_at    = 0;   // the change to stop at (0: none)
int         s_changes   = 0;
bool        s_no_mkdir  = false;   // no room for another folder
bool        s_no_write  = false;   // no room for another file
std::string s_no_rename;           // this source cannot be moved

void change()
{
    if (s_cut_at && ++s_changes == s_cut_at) _exit(CUT);
}
int refuse(int why)
{
    errno = why;
    return -1;
}
}   // namespace

extern "C" int rename(const char* from, const char* to) noexcept
{
    change();
    struct stat st;
    if (!s_no_rename.empty() && s_no_rename == from) return refuse(EIO);
    if (stat(from, &st) == 0 && stat(to, &st) == 0) return refuse(EEXIST);
    return (int)syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 0);
}
extern "C" int mkdir(const char* path, mode_t mode) noexcept
{
    change();
    struct stat st;
    if (s_no_mkdir && stat(path, &st) != 0) return refuse(ENOSPC);
    return (int)syscall(SYS_mkdirat, AT_FDCWD, path, mode);
}
extern "C" int rmdir(const char* path) noexcept
{
    change();
    return (int)syscall(SYS_unlinkat, AT_FDCWD, path, AT_REMOVEDIR);
}
extern "C" int remove(const char* path) noexcept
{
    change();
    return (int)syscall(SYS_unlinkat, AT_FDCWD, path, 0);
}
extern "C" int fsync(int)
{
    change();
    return s_no_write ? refuse(ENOSPC) : 0;
}

namespace
{
const std::string FORMER = "elder";
const std::string OLD = "./elder_data", NEW = "./" APP_ID "_data";
const std::string TOKEN = "tok-very-secret-1", SEED = "seed-very-secret-2", GITHUB = "ghu_verysecret3";
const std::string FOREIGN[] = { "history.txt", "names.txt", "claims.txt", "adjust.txt", "titles.txt", "profile.txt", "sort.txt",
                                "steamgriddb.txt", "steamgriddb_lookups.txt", "debug.log", "dump.txt", "art/a.png", "grids/a.png",
                                "icons/a.jpg", "avatars/a.png" };

const secret_box::Key KEY = { 'k', 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

std::string old_box(const std::string& secret, uint8_t n = 1) { return secret_box::seal_as(FORMER, secret, KEY, { n }); }
std::string strange_box()
{
    secret_box::Key other = KEY;
    other[3] ^= 1;
    return secret_box::seal_as(FORMER, "another console's", other, { 9 });
}

app_rename::Plan plan()
{
    app_rename::Plan p;
    p.from  = FORMER;
    p.items = app_rename::kit_items();
    p.items.push_back({ "config.json", app_rename::Kind::File, true, app_rename::json_with({ "schema", "language" }) });
    p.items.push_back({ "lantern.json", app_rename::Kind::File, true, app_rename::json_with({ "servers" }) });
    p.items.push_back({ "wishlist.txt", app_rename::Kind::File, false, app_rename::first_line("schema=") });
    p.items.push_back({ "library", app_rename::Kind::Folder });
    p.sealed = { "lantern.json", "github_token" };
    return p;
}

const std::string CONFIG = R"({"schema": 1, "language": "fr", "unknown": [1, 2]})";

std::string lantern_text(const std::string& token, const std::string& seed)
{
    return "{\n  \"schema\": 1,\n  \"later\": \"rev1:kept\",\n  \"servers\": {\"a\": {\"token\": \"" + token + "\", \"key\": \"" + seed +
           "\"}, \"b\": {\"token\": \"" + strange_box() + "\"}}\n}\n";
}

void write_ours()
{
    fs::write(OLD + "/device.key", std::string(KEY.begin(), KEY.end()));
    fs::write(OLD + "/github_token", old_box(GITHUB, 3) + "\n");
    fs::write(OLD + "/migrations.json", R"({"schema":1,"level":3,"version":"0.4.0"})");
    fs::write(OLD + "/config.json", CONFIG);
    fs::write(OLD + "/config.json.bad", "{damaged");
    fs::write(OLD + "/config.json.part", "{\"sch");
    fs::write(OLD + "/lantern.json.tmp", lantern_text(old_box(TOKEN), old_box(SEED, 2)));   // cut before its last rename
    fs::write(OLD + "/wishlist.txt", "schema=1\n0100000000010000\n");
    fs::write(OLD + "/logs/sessions/session_1.txt", "one");
    fs::write(OLD + "/logs/frame_stats.txt", "stats");
    fs::write(OLD + "/library/deep/er/x.json", "deep");
}
void write_foreign()
{
    for (const std::string& f : FOREIGN) fs::write(OLD + "/" + f, "theirs: " + f);
}

// `work` in a process of its own, with the checks it does counted here.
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

void check_no_secret(const app_rename::Report& r)
{
    for (const auto& [level, line] : r.lines)
        for (const std::string& s : { TOKEN, SEED, GITHUB, std::string("v1:") }) CHECK(line.find(s) == std::string::npos);
}

// Everything under the new name, readable, and the other program's untouched.
void check_taken(bool shared)
{
    CHECK(fs::content_of(NEW + "/config.json") == CONFIG);
    CHECK(fs::content_of(NEW + "/config.json.bad") == "{damaged");
    CHECK(!fs::exists(NEW + "/config.json.part"));
    // Cut at the last rename of its writing, the ".tmp" is the file (paths::read_file).
    struct stat st;
    CHECK((stat((NEW + "/lantern.json").c_str(), &st) == 0) != (stat((NEW + "/lantern.json.tmp").c_str(), &st) == 0));
    CHECK(fs::content_of(NEW + "/migrations.json") == R"({"schema":1,"level":3,"version":"0.4.0"})");
    CHECK(fs::content_of(NEW + "/wishlist.txt") == "schema=1\n0100000000010000\n");
    CHECK(fs::content_of(NEW + "/logs/sessions/session_1.txt") == "one");
    CHECK(fs::content_of(NEW + "/logs/frame_stats.txt") == "stats");
    CHECK(fs::content_of(NEW + "/library/deep/er/x.json") == "deep");

    // Under the new id alone: open() with the key knows no earlier one.
    const std::string token = fs::read(NEW + "/github_token");
    CHECK(token.ends_with("\n") && secret_box::open(token.substr(0, token.size() - 1), KEY) == GITHUB);
    const std::string text = fs::read(NEW + "/lantern.json");
    const auto        at   = [&text](size_t from) {
        const size_t begin = text.find("v1:", from);
        return text.substr(begin, text.find('"', begin) - begin);
    };
    const std::string first = at(text.find("\"token\"")), second = at(text.find("\"key\""));
    CHECK(secret_box::open(first, KEY) == TOKEN);
    CHECK(secret_box::open(second, KEY) == SEED);
    // Nothing else of the file changed, the box that opens nowhere included.
    CHECK(text == lantern_text(first, second));

    if (!shared) {
        CHECK(!fs::exists(OLD));
        return;
    }
    for (const std::string& f : FOREIGN) CHECK(fs::content_of(OLD + "/" + f) == "theirs: " + f);
    for (const char* f : { "/config.json", "/github_token", "/lantern.json", "/lantern.json.tmp", "/logs", "/library", "/device.key" })
        CHECK(!fs::exists(OLD + f));
}

void test_whole(bool shared)
{
    TempDir tmp("app_rename", TempDir::Enter);
    write_ours();
    if (shared) write_foreign();
    start([shared]() {
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Done);
        CHECK(r.moved == 9 && r.resealed == 3 && r.unreadable == 1);
        CHECK(r.kept.empty() && r.foreign.empty() && r.failed.empty());
        CHECK(paths::data_dir() == NEW);
        check_no_secret(r);
        check_taken(shared);
    });
    // A second start: nothing to do, nothing changed.
    const std::string before = fs::read(NEW + "/lantern.json");
    start([shared, &before]() {
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Nothing && r.moved == 0 && r.resealed == 0 && r.unreadable == 1);
        CHECK(fs::read(NEW + "/lantern.json") == before);
        check_taken(shared);
    });
}

// Cut before each change made to the card, then started again.
void test_cut()
{
    int cuts = 0;
    for (int n = 1;; n++) {
        TempDir tmp("app_rename", TempDir::Enter);
        write_ours();
        write_foreign();
        const int how = start([n]() {
            s_cut_at = n;
            app_rename::run(plan());
            s_cut_at = 0;
        });
        if (how != CUT) break;
        cuts++;
        // Whole in one of the two folders, wherever it stopped.
        CHECK((fs::content_of(OLD + "/config.json") == CONFIG) != (fs::content_of(NEW + "/config.json") == CONFIG));
        CHECK((fs::content_of(OLD + "/lantern.json") == "<none>") != (fs::content_of(NEW + "/lantern.json") == "<none>"));
        // Cut a second time a little further, then left to finish.
        start([]() {
            s_cut_at = 3;
            app_rename::run(plan());
            s_cut_at = 0;
        });
        start([]() {
            const auto r = app_rename::run(plan());
            CHECK(r.state == app_rename::State::Done || r.state == app_rename::State::Nothing);
            CHECK(r.kept.empty() && r.failed.empty());
            check_taken(true);
        });
    }
    CHECK(cuts > 20);
}

// No room for the new folder: this start keeps to the earlier one, and what
// it writes there is what the next one takes.
void test_full_folder()
{
    for (const bool half : { false, true }) {
        TempDir tmp("app_rename", TempDir::Enter);
        write_ours();
        write_foreign();
        if (half) fs::make_dirs(NEW);   // cut between the folders, before anything moved
        start([]() {
            s_no_mkdir   = true;
            const auto r = app_rename::run(plan());
            CHECK(r.state == app_rename::State::Waiting && r.moved == 0 && r.resealed == 0);
            CHECK(!fs::exists(NEW));
            CHECK(paths::data_dir() == OLD && paths::config_file() == OLD + "/config.json" && paths::sd_root() == OLD + "/sd");
            check_no_secret(r);
            const std::string token = fs::read(OLD + "/github_token");
            CHECK(secret_box::open(token.substr(0, token.size() - 1)) == GITHUB);   // the earlier id, still known
            CHECK(paths::atomic_write(paths::data_dir() + "/wishlist.txt", "schema=1\n0100000000020000\n"));
        });
        start([]() {
            const auto r = app_rename::run(plan());
            CHECK(r.state == app_rename::State::Done && paths::data_dir() == NEW);
            CHECK(fs::read(NEW + "/wishlist.txt") == "schema=1\n0100000000020000\n");
            fs::write(NEW + "/wishlist.txt", "schema=1\n0100000000010000\n");
            check_taken(true);
        });
    }
}

// Room for the folder, none to write: the secrets stay as they were, open all
// the same, and are sealed again once there is room.
void test_full_write()
{
    TempDir tmp("app_rename", TempDir::Enter);
    write_ours();
    start([]() {
        s_no_write   = true;
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Done && r.moved == 9 && r.resealed == 0);
        CHECK(r.failed.size() == 2);
        check_no_secret(r);
        const std::string token = fs::read(NEW + "/github_token");
        CHECK(token == old_box(GITHUB, 3) + "\n");
        CHECK(!secret_box::open(token.substr(0, token.size() - 1), KEY));
        CHECK(secret_box::open(token.substr(0, token.size() - 1)) == GITHUB);
    });
    start([]() {
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Nothing && r.resealed == 3 && r.failed.empty());
        check_taken(false);
    });
}

// A file the card will not move: a needed one stops the app, which starts
// again where it was; another is left for later.
void test_refused()
{
    TempDir tmp("app_rename", TempDir::Enter);
    write_ours();
    start([]() {
        s_no_rename  = OLD + "/config.json";
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Stopped && r.failed == std::vector<std::string>{ "config.json" });
        CHECK(fs::content_of(OLD + "/config.json") == CONFIG && !fs::exists(NEW + "/config.json"));
    });
    start([]() {
        s_no_rename  = OLD + "/wishlist.txt";
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Done && r.failed == std::vector<std::string>{ "wishlist.txt" });
    });
    start([]() {
        CHECK(app_rename::run(plan()).moved == 1);
        check_taken(false);
    });
}

// Files of the other program under names of ours, and files of ours in both
// folders: none taken, none written over, none lost.
void test_not_ours()
{
    TempDir tmp("app_rename", TempDir::Enter);
    write_foreign();
    fs::write(OLD + "/config.json", R"({"theme": "dark"})");
    fs::write(OLD + "/config.json.tmp", "their own");
    fs::write(OLD + "/config.json.part", "their own");
    fs::write(OLD + "/wishlist.txt", "Some game\n");
    fs::write(OLD + "/github_token", "a note\n");
    fs::write(OLD + "/lantern.json/x", "a folder");
    start([]() {
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Nothing && r.moved == 0 && r.foreign.size() == 3);
        CHECK(!fs::exists(NEW));   // nothing to take: not even made
        CHECK(fs::read(OLD + "/config.json") == R"({"theme": "dark"})" && fs::read(OLD + "/config.json.tmp") == "their own");
        CHECK(fs::read(OLD + "/config.json.part") == "their own" && fs::read(OLD + "/github_token") == "a note\n");
        CHECK(fs::exists(OLD + "/lantern.json/x"));
    });

    TempDir both("app_rename", TempDir::Enter);
    write_ours();
    fs::write(NEW + "/config.json.tmp", "newer");   // there too, when only its .tmp is
    fs::write(NEW + "/logs/sessions/session_1.txt", "newer");
    fs::write(NEW + "/logs/sessions/session_2.txt", "two");
    fs::write(OLD + "/logs/sessions/session_3.txt", "three");
    start([]() {
        const auto r = app_rename::run(plan());
        CHECK(r.state == app_rename::State::Done);
        CHECK((r.kept == std::vector<std::string>{ "logs/sessions/session_1.txt", "config.json" }));
        CHECK(fs::read(NEW + "/config.json") == "newer" && fs::read(OLD + "/config.json") == CONFIG);
        CHECK(fs::exists(OLD + "/config.json.bad") && fs::exists(OLD + "/config.json.part"));
        CHECK(fs::read(NEW + "/logs/sessions/session_1.txt") == "newer" && fs::read(OLD + "/logs/sessions/session_1.txt") == "one");
        CHECK(fs::read(NEW + "/logs/sessions/session_2.txt") == "two" && fs::read(NEW + "/logs/sessions/session_3.txt") == "three");
    });
}

// The same folder on a card that does not tell the cases apart, and a first
// install.
void test_nothing()
{
    TempDir tmp("app_rename", TempDir::Enter);
    std::string upper = APP_ID;
    upper[0]          = (char)std::toupper((unsigned char)upper[0]);
    fs::write("./" + upper + "_data/config.json", CONFIG);
    start([&upper]() {
        app_rename::Plan p = plan();
        p.from             = upper;
        CHECK(app_rename::run(p).moved == 0 && fs::exists("./" + upper + "_data/config.json"));
        CHECK(app_rename::run(plan()).state == app_rename::State::Nothing && !fs::exists(NEW));
    });
}

// --- relocate(): the app's own folder into the shared one --------------------

const std::string FLAT = "./" APP_ID "_flat";

void write_flat()
{
    fs::write(FLAT + "/config.json", CONFIG);
    fs::write(FLAT + "/config.json.bad", "{damaged");
    fs::write(FLAT + "/lantern.json.tmp", "only copy");
    fs::write(FLAT + "/nand/a/state.json", "state");
    fs::write(FLAT + "/nand/a/history.json.tmp", "history");
    fs::write(FLAT + "/logs/sessions/session_1.txt", "one");
    fs::write(FLAT + "/gate-1234.nro", "gate");
}

void check_relocated()
{
    CHECK(fs::content_of(NEW + "/config.json") == CONFIG);
    CHECK(fs::content_of(NEW + "/config.json.bad") == "{damaged");
    CHECK(fs::content_of(NEW + "/lantern.json") == "only copy");
    CHECK(fs::content_of(NEW + "/nand/a/state.json") == "state");
    CHECK(fs::content_of(NEW + "/nand/a/history.json") == "history");
    CHECK(fs::content_of(NEW + "/logs/sessions/session_1.txt") == "one");
    CHECK(fs::content_of(NEW + "/gate-1234.nro") == "gate");   // nothing is listed: all of it goes
    CHECK(!fs::exists(FLAT));
}

void test_relocate()
{
    {
        TempDir tmp("relocate", TempDir::Enter);
        start([]() {
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Nothing && r.moved == 0 && !fs::exists(NEW));
        });
        write_flat();
        start([]() {
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Done && r.moved == 1 && paths::data_dir() == NEW);
            check_relocated();
        });
        start([]() { CHECK(app_rename::relocate().state == app_rename::State::Nothing); });
    }
    // The card refuses: the earlier folder for this run, moved at a later one.
    for (const bool full : { false, true }) {
        TempDir tmp("relocate", TempDir::Enter);
        write_flat();
        start([full]() {
            if (full)
                s_no_mkdir = true;   // no effect on ".": the rename is refused instead
            s_no_rename  = FLAT;
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Waiting && paths::data_dir() == FLAT && paths::sd_root() == FLAT + "/sd");
            CHECK(!fs::exists(NEW) && fs::content_of(FLAT + "/config.json") == CONFIG);
            check_no_secret(r);
        });
        start([]() {
            CHECK(app_rename::relocate().state == app_rename::State::Done);
            check_relocated();
        });
    }
    // The new folder there already: what it lacks is taken, nothing written over.
    {
        TempDir tmp("relocate", TempDir::Enter);
        write_flat();
        fs::write(NEW + "/config.json", "newer");
        fs::write(NEW + "/nand/a/other.json", "other");
        start([]() {
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Done && r.failed.empty());
            CHECK(r.kept == std::vector<std::string>{ "config.json" });
            CHECK(fs::content_of(NEW + "/config.json") == "newer" && fs::content_of(FLAT + "/config.json") == CONFIG);
            CHECK(fs::content_of(NEW + "/nand/a/state.json") == "state" && fs::content_of(NEW + "/nand/a/other.json") == "other");
            CHECK(fs::content_of(NEW + "/gate-1234.nro") == "gate");
        });
    }
    // A file that will not move stops the app; a log does not.
    {
        TempDir tmp("relocate", TempDir::Enter);
        write_flat();
        fs::make_dirs(NEW);
        fs::write(FLAT + "/agent.log", "log");
        start([]() {
            s_no_rename  = FLAT + "/agent.log";
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Done && r.failed == std::vector<std::string>{ "agent.log" });
        });
        fs::write(FLAT + "/profiles.json", "kept settings");
        start([]() {
            s_no_rename  = FLAT + "/profiles.json";
            const auto r = app_rename::relocate();
            CHECK(r.state == app_rename::State::Stopped);
            CHECK(fs::content_of(FLAT + "/profiles.json") == "kept settings" && !fs::exists(NEW + "/profiles.json"));
        });
    }
    // Cut before each change, with the new folder absent and there already.
    for (const bool there : { false, true }) {
        int cuts = 0;
        for (int n = 1;; n++) {
            TempDir tmp("relocate", TempDir::Enter);
            write_flat();
            if (there) fs::write(NEW + "/cache/x", "x");
            const int how = start([n]() {
                s_cut_at = n;
                app_rename::relocate();
                s_cut_at = 0;
            });
            if (how != CUT) break;
            cuts++;
            CHECK((fs::content_of(FLAT + "/config.json") == CONFIG) != (fs::content_of(NEW + "/config.json") == CONFIG));
            start([]() {
                const auto r = app_rename::relocate();
                CHECK(r.state != app_rename::State::Stopped && r.state != app_rename::State::Waiting && r.failed.empty());
                check_relocated();
            });
        }
        CHECK(cuts >= (there ? 6 : 1));
    }
    // An app that changed its name finds the earlier one's folder beside the
    // shared one too, after its own has moved.
    {
        TempDir tmp("relocate", TempDir::Enter);
        fs::write("./" + FORMER + "_flat/config.json", CONFIG);
        fs::write(FLAT + "/synced.json", "mine");
        start([]() {
            CHECK(app_rename::relocate().state == app_rename::State::Done);
            const auto r = app_rename::run(plan());
            CHECK(r.state == app_rename::State::Done && r.moved == 1);
            CHECK(fs::content_of(NEW + "/config.json") == CONFIG && fs::content_of(NEW + "/synced.json") == "mine");
            CHECK(!fs::exists("./" + FORMER + "_flat"));
        });
    }
}

void test_log()
{
    static std::string seen;
    klog::install([](char level, const char* module, const std::string& text, std::time_t, int) {
        seen += std::string(1, level) + " " + module + " " + text + "\n";
    }, session_log::VERBOSE);
    app_rename::Report r;
    r.lines = { { 'E', "e {}" }, { 'W', "w" }, { 'I', "i" }, { 'D', "d" }, { 'V', "v" } };
    app_rename::log(r);
    CHECK(seen == "E rename e {}\nW rename w\nI rename i\nD rename d\nV rename v\n");
    klog::install(nullptr, session_log::VERBOSE);
}
}   // namespace

int main()
{
    test_whole(false);
    test_whole(true);
    test_cut();
    test_full_folder();
    test_full_write();
    test_refused();
    test_not_ours();
    test_nothing();
    test_relocate();
    test_log();
    return CHECK_DONE("app rename: shared folder, each cut, full card, refused, not ours, second start passed");
}
