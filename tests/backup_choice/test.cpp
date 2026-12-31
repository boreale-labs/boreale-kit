// source/lantern_kit/backup_choice.cpp: the server the person agreed to, in
// backups.json (`schema`: absent, newer, unknown keys).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"
#include "fs.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "temp_dir.hpp"

using namespace lantern_kit;

int main()
{
    TempDir     tmp("backup_choice", TempDir::Enter);
    std::string why;
    CHECK(load_choice().server.empty() && load_choice().sent == 0);   // none agreed to without an answer
    CHECK(save_choice({ "u-1", 1'800'000'000, "print" }, &why));
    BackupChoice c = load_choice();
    CHECK(c.server == "u-1" && c.sent == 1'800'000'000 && c.print == "print");
    CHECK(fs::read(choice_file()).find("\"schema\": 1") != std::string::npos);

    BackupChoice all{ "u-1", 1, "p" };
    all.answered = "required", all.tell = true, all.left_out = { "covers" };
    all.boxed = 7, all.boxed_parts = { "activity" }, all.boxed_version = "1.0.0";
    CHECK(save_choice(all, &why));
    c = load_choice();
    CHECK(c.answered == "required" && c.tell && c.left_out == all.left_out);
    CHECK(c.boxed == 7 && c.boxed_parts == all.boxed_parts && c.boxed_version == "1.0.0");
    fs::write(choice_file(), R"({"tell":"yes","left_out":[1,"a"]})");
    c = load_choice();
    CHECK(!c.tell && c.left_out == std::vector<std::string>{ "a" });

    // Without a schema: the first one. A key this build does not know is kept.
    fs::write(choice_file(), R"({"server":"u-2","later":{"a":1}})");
    c = load_choice();
    CHECK(c.server == "u-2" && c.sent == 0);
    c.sent = 5;
    CHECK(save_choice(c, &why) && fs::read(choice_file()).find("\"later\"") != std::string::npos);

    // A newer one: nothing agreed as far as this build knows, never written over.
    const std::string newer = R"({"schema":2,"server":{"uid":"u-3"}})";
    fs::write(choice_file(), newer);
    CHECK(load_choice().server.empty() && !save_choice(c, &why) && !why.empty() && fs::read(choice_file()) == newer);

    // Values of another type, or no JSON at all.
    fs::write(choice_file(), R"({"schema":1,"server":3,"sent":"x"})");
    CHECK(load_choice().server.empty() && load_choice().sent == 0);
    fs::write(choice_file(), "{");
    CHECK(load_choice().server.empty() && save_choice({}, &why));
    CHECK(tmp.remove());
    return CHECK_DONE("backup choice: absent, kept, unknown key, newer schema, damaged passed");
}
