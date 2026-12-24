// util/developer_mode.cpp: the developer mode every Boréale app shares: an
// app's own handed over once, the shared answer followed, and the file's
// schema (absent, newer, unknown keys, damaged).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <filesystem>
#include <string>

#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include "util/developer_mode.hpp"

namespace
{
void fresh() { std::filesystem::remove_all(paths::sd_root() + "/config"); }
bool in_file(const std::string& part) { return fs::read(developer_mode::file()).find(part) != std::string::npos; }
}   // namespace

int main()
{
    TempDir tmp("developer_mode", TempDir::Enter);
    CHECK(developer_mode::file().ends_with("/config/boreale/developer.json"));
    CHECK(!developer_mode::followed() && !developer_mode::on());

    // Off in an app says nothing for the others.
    CHECK(developer_mode::start(false) && developer_mode::followed() && !developer_mode::on() && !fs::exists(developer_mode::file()));
    // On in one: on for all, whatever another one had.
    CHECK(developer_mode::start(true) && developer_mode::on() && in_file("\"on\": true") && in_file("\"schema\": 1"));
    CHECK(developer_mode::start(false) && developer_mode::on());
    // Turned off: an app updated later, whose own was on, does not turn it on again.
    CHECK(developer_mode::set(false) && !developer_mode::on() && in_file("\"on\": false"));
    CHECK(developer_mode::start(true) && !developer_mode::on());
    CHECK(developer_mode::set(true) && developer_mode::start(false) && developer_mode::on());

    // A newer version's: this app's own is followed and kept, the file untouched.
    std::string       why;
    const std::string newer = R"({"schema":2,"on":true})";
    fs::write(developer_mode::file(), newer);
    CHECK(developer_mode::start(false) && !developer_mode::on());
    CHECK(!developer_mode::start(true) && developer_mode::on());
    CHECK(!developer_mode::set(false, &why) && !why.empty() && !developer_mode::on() && fs::read(developer_mode::file()) == newer);

    // Unknown keys kept; no schema is the first; another type says nothing.
    fs::write(developer_mode::file(), R"({"later":7,"on":"yes"})");
    CHECK(developer_mode::start(false) && !developer_mode::on());
    CHECK(developer_mode::set(true) && in_file("\"later\": 7") && in_file("\"on\": true"));

    // Damaged: as if not said, and put aside at the next write.
    fs::write(developer_mode::file(), "{ damaged");
    CHECK(developer_mode::start(false) && !developer_mode::on() && fs::read(developer_mode::file()) == "{ damaged");
    CHECK(developer_mode::start(true) && developer_mode::on() && fs::read(developer_mode::file() + ".bad") == "{ damaged");

    // A card that takes nothing: on for this run, and the app keeps its own.
    fresh();
    fs::write(paths::sd_root() + "/config/boreale", "a file");
    CHECK(!developer_mode::start(true) && developer_mode::on());
    CHECK(!developer_mode::set(false, nullptr) && !developer_mode::on());

    CHECK(tmp.remove());
    return CHECK_DONE("developer mode: handed over, followed, turned off, newer, unknown, damaged and unwritable files passed");
}
