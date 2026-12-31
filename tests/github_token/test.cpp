// util/github_auth.cpp: the token every Boréale app of a console shares. Two
// apps (two data folders, two keys of their own) on one SD card: signed in
// once for both, each one's earlier token handed over, signed out for both, a
// revoked token, another console, a newer file, a card that takes nothing.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <filesystem>
#include <string>

#include "check.h"
#include "fake_device_key.hpp"
#include "fs.hpp"
#include "temp_dir.hpp"
#include "util/github_auth.hpp"
#include "util/secret_box.hpp"

namespace
{
// This process as one app or the other. On the host the SD card is in the
// app's data folder: both have the same one here.
void as(const char* app)
{
    fake_console::app = app;
    paths::set_data_dir(paths::data_dir_of(app));
}

void one_card()
{
    std::filesystem::create_directories("card");
    for (const char* app : { "first", "second" }) {
        std::filesystem::create_directories(std::string(app) + "_data");
        std::filesystem::create_directory_symlink("../card", std::string(app) + "_data/sd");
    }
}

void fresh()
{
    std::filesystem::remove_all("card/config");
    for (const char* app : { "first", "second" }) std::filesystem::remove(std::string(app) + "_data/github_token");
    fake_console::id     = 1;
    fake_console::no_key = false;
    as("first");
}

// What the version before left: the token sealed with the app's own key.
void had(const char* app, const std::string& token)
{
    as(app);
    const auto box = secret_box::seal(token);
    REQUIRE(box);
    fs::write(github_auth::own_file(), *box + "\n");
}

bool in_file(const std::string& part) { return fs::read(github_auth::token_file()).find(part) != std::string::npos; }

void test_once_for_all()
{
    fresh();
    std::string error;
    CHECK(github_auth::token().empty() && !fs::exists(github_auth::token_file()));
    CHECK(github_auth::token_file().ends_with("sd/config/boreale/github.json"));
    CHECK(github_auth::save_token("ghu_abc123", &error) && github_auth::token() == "ghu_abc123");
    CHECK(!in_file("ghu_abc123") && in_file("\"schema\": 1") && in_file("\"token\": \"v1:"));
    as("second");
    CHECK(github_auth::token() == "ghu_abc123");

    // Nothing that could break an HTTP header is kept.
    CHECK(!github_auth::save_token("ghu abc", &error) && !github_auth::save_token("", nullptr) && github_auth::token() == "ghu_abc123");

    // Signed out in one: in both, and signed in again.
    github_auth::forget_token();
    CHECK(github_auth::token().empty() && in_file("\"signed_out\": true") && !in_file("token"));
    as("first");
    CHECK(github_auth::token().empty());
    CHECK(github_auth::save_token("ghu_new", &error) && !in_file("signed_out"));
    as("second");
    CHECK(github_auth::token() == "ghu_new");
}

void test_handed_over()
{
    // The first one updated hands its token over; the other's then goes.
    fresh();
    had("first", "ghu_first");
    had("second", "ghu_second");
    as("first");
    CHECK(github_auth::token() == "ghu_first" && !fs::exists(github_auth::own_file()));
    as("second");
    CHECK(fs::exists(github_auth::own_file()));   // not updated yet: it still has its own
    CHECK(github_auth::token() == "ghu_first" && !fs::exists(github_auth::own_file()));

    // Kept as it is, by a version older than the sealed box.
    fresh();
    fs::write(github_auth::own_file(), "ghu_plain42 \t\r\n");
    CHECK(github_auth::token() == "ghu_plain42" && !fs::exists(github_auth::own_file()) && !in_file("ghu_plain42"));

    // Signed out since in the app already updated: not signed in again.
    fresh();
    had("second", "ghu_second");
    as("first");
    github_auth::forget_token();
    as("second");
    CHECK(github_auth::token().empty() && !fs::exists(github_auth::own_file()));

    // But a token GitHub refused says nothing of the other's.
    fresh();
    had("second", "ghu_second");
    as("first");
    std::string error;
    CHECK(github_auth::save_token("ghu_first", &error) && github_auth::forget_if_revoked(401, "ghu_first"));
    CHECK(github_auth::token().empty());
    as("second");
    CHECK(github_auth::token() == "ghu_second");

    // Nothing of use in the app's own file: left as it is, the earlier OAuth
    // app's token excepted.
    for (const char* text : { "not a token!\n", " ghu_x\n", "v1:nothing\n" }) {
        fresh();
        fs::write(github_auth::own_file(), text);
        CHECK(github_auth::token().empty() && fs::read(github_auth::own_file()) == text);
    }
    had("first", "gho_old");
    CHECK(github_auth::token().empty() && !fs::exists(github_auth::own_file()));
}

void test_refused()
{
    fresh();
    std::string error;
    CHECK(github_auth::save_token("ghu_new", &error));
    github_auth::forget_refused("ghu_old");   // a sign-in made since keeps its own
    github_auth::forget_refused("");
    CHECK(!github_auth::forget_if_revoked(403, "ghu_new") && !github_auth::forget_if_revoked(0, "ghu_new"));
    CHECK(github_auth::forget_if_revoked(401, "ghu_old") && github_auth::token() == "ghu_new");
    CHECK(github_auth::forget_if_revoked(401, "ghu_new") && github_auth::token().empty() && !in_file("signed_out"));
}

// An SD card put in another console, or one that has no key to give.
void test_console()
{
    fresh();
    std::string error;
    CHECK(github_auth::save_token("ghu_one", &error));
    fake_console::id = 2;
    CHECK(github_auth::token().empty() && in_file("v1:"));   // left as it is
    fake_console::id = 1;
    CHECK(github_auth::token() == "ghu_one");

    fresh();
    had("first", "ghu_own");
    fake_console::no_key = true;
    CHECK(github_auth::token().empty() && !github_auth::save_token("ghu_two", &error) && !error.empty());
    CHECK(fs::exists(github_auth::own_file()) && !fs::exists(github_auth::token_file()));
    fake_console::no_key = false;
    CHECK(github_auth::token() == "ghu_own");
}

void test_file()
{
    // A newer version's: signed out, never written over, the app's own kept.
    fresh();
    std::string       error;
    const std::string newer = R"({"schema":2,"token":"v9:x"})";
    fs::write(github_auth::token_file(), newer);
    CHECK(github_auth::token().empty() && !github_auth::save_token("ghu_x", &error) && !error.empty());
    had("first", "ghu_own");
    CHECK(github_auth::token() == "ghu_own" && fs::exists(github_auth::own_file()));
    github_auth::forget_token();
    CHECK(github_auth::token().empty() && fs::read(github_auth::token_file()) == newer);

    // What this build does not know is kept; no schema is the first.
    fresh();
    fs::write(github_auth::token_file(), R"({"later":7})");
    CHECK(github_auth::token().empty() && github_auth::save_token("ghu_x", &error) && in_file("\"later\": 7"));
    github_auth::forget_token();
    CHECK(in_file("\"later\": 7"));

    // Of another type, damaged: none, and put aside when written.
    for (const char* text : { R"({"token":5,"signed_out":"yes"})", "{ damaged", "[]", "" }) {
        fresh();
        fs::write(github_auth::token_file(), text);
        CHECK(github_auth::token().empty() && github_auth::save_token("ghu_x", &error) && github_auth::token() == "ghu_x");
    }

    // The card takes nothing (a file where the folder goes): the app's own
    // token still serves, and stays for the next time.
    fresh();
    fs::write("card/config/boreale", "a file");
    had("first", "ghu_own");
    CHECK(github_auth::token() == "ghu_own" && fs::exists(github_auth::own_file()));
    CHECK(!github_auth::save_token("ghu_x", &error) && !error.empty());
}
}   // namespace

int main()
{
    TempDir tmp("github_token", TempDir::Enter);
    one_card();
    test_once_for_all();
    test_handed_over();
    test_refused();
    test_console();
    test_file();
    CHECK(tmp.remove());
    return CHECK_DONE("github token: shared, handed over, signed out for all, refused, another console, newer and damaged files passed");
}
