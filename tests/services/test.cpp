// source/util/services.cpp: how a service's line reads (SPEC.md § 5.12), and
// services.json (`schema`: absent, newer, unknown keys).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"
#include "util/services.hpp"

using namespace services;

int main()
{
    TempDir     tmp("services", TempDir::Enter);
    std::string why;

    // on, requires, proposes, pledged
    CHECK(status(false, false, false, false) == Status::OFF);
    CHECK(status(true, false, true, false) == Status::ON);
    CHECK(status(false, false, true, false) == Status::PROPOSED);
    CHECK(status(true, true, false, true) == Status::REQUIRED);
    CHECK(status(false, true, false, true) == Status::REQUIRED);
    CHECK(status(false, true, false, false) == Status::PROPOSED);   // paired before it was required (L-5.12-10)
    CHECK(status(true, false, false, true) == Status::ON);          // no longer required
    CHECK(warns_before_off(true, true) && !warns_before_off(true, false) && !warns_before_off(false, true));

    CHECK(Set{}.empty() && names({ Service::BACKUPS, Service::SAVES }) == "app_backups,saves");
    CHECK(((Set{ Service::BACKUPS, Service::SAVES } - Set{ Service::SAVES }) == Set{ Service::BACKUPS }));

    CHECK(load("u-1") == Record{} && stopped_servers().empty());
    CHECK(!save("", { true, {}, {} }, &why));
    CHECK(save("u-1", { true, { Service::BACKUPS }, {} }, &why));
    CHECK((load("u-1") == Record{ true, { Service::BACKUPS }, {} }));
    CHECK(load("u-2") == Record{});
    CHECK(fs::read(file()).find("\"schema\": 1") != std::string::npos);
    CHECK(save("u-2", { false, { Service::SAVES }, { Service::SAVES } }, &why));
    CHECK(stopped_servers() == std::vector<std::string>{ "u-2" });
    CHECK(save("u-2", {}, &why) && fs::read(file()).find("u-2") == std::string::npos);

    // Without a schema: the first one. What this build does not know is kept.
    fs::write(file(), R"({"later":1,"servers":{"u-3":{"saves":"yes","pledged":["app_backups","time"],"extra":{"a":1}}}})");
    Record r = load("u-3");
    CHECK((!r.saves && r.pledged == Set{ Service::BACKUPS }));
    r.saves = true;
    CHECK(save("u-3", r, &why));
    const std::string text = fs::read(file());
    CHECK(text.find("\"later\"") != std::string::npos && text.find("\"extra\"") != std::string::npos && text.find("\"time\"") != std::string::npos);

    // The switches (§ 5.12): all on until turned off, server by server.
    CHECK(Extras{}.empty() && names({ Extra::GAMES, Extra::COMPANIONS }) == "library,companions");
    CHECK(on("u-4", Extra::GAMES) && on("u-4", Extra::OFFLINE));
    CHECK(turn("u-4", Extra::GAMES, false, &why) && turn("u-4", Extra::MIRRORS, false, &why));
    CHECK(!on("u-4", Extra::GAMES) && !on("u-4", Extra::MIRRORS) && on("u-4", Extra::HOMEBREW) && on("u-5", Extra::GAMES));
    CHECK(fs::read(file()).find("\"peers\"") != std::string::npos);
    CHECK(load("u-4").saves == false && stopped_servers().empty());   // a switch is no required service
    CHECK(turn("u-4", Extra::GAMES, true, &why) && turn("u-4", Extra::MIRRORS, true, &why));
    CHECK(load("u-4") == Record{} && fs::read(file()).find("u-4") == std::string::npos);
    // A switch of a later build is kept.
    fs::write(file(), R"({"servers":{"u-6":{"off":["cheats","radio"]}}})");
    CHECK(!on("u-6", Extra::CHEATS) && turn("u-6", Extra::CHEATS, true, &why));
    CHECK(fs::read(file()).find("\"radio\"") != std::string::npos);

    // A newer one: no yes as far as this build knows, never written over.
    const std::string newer = R"({"schema":2,"servers":{"u-1":{"saves":true}}})";
    fs::write(file(), newer);
    CHECK(load("u-1") == Record{});
    CHECK(!save("u-1", { true, {}, {} }, &why) && fs::read(file()) == newer);

    return CHECK_DONE("services: statuses, warning, record, unknown keys, newer schema passed");
}
