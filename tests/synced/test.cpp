// Host tests for source/util/synced.cpp: a time kept server by server; a file
// absent, broken, with keys not known, or of a newer version.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"
#include "temp_dir.hpp"

#include <string>

#include "util/paths.hpp"
#include "util/synced.hpp"

namespace
{
void put(const std::string& text)
{
    std::string why;
    REQUIRE(paths::ensure_dir(paths::data_dir()) && paths::atomic_write(synced::file(), text, &why));
}

std::string kept_text()
{
    std::string text;
    paths::read_file(synced::file(), text);
    return text;
}
}   // namespace

int main()
{
    TempDir dir("synced", TempDir::Enter);

    CHECK(synced::load("a").empty());   // no file
    CHECK(synced::save("a", "2026-12-30 22:14") && synced::save("b", "2026-12-31 08:00"));
    CHECK(synced::load("a") == "2026-12-30 22:14" && synced::load("b") == "2026-12-31 08:00");
    CHECK(!synced::save("", "2026-12-30 22:14"));

    put("not json");
    CHECK(synced::load("a").empty());

    put(R"({"schema":1,"later":true,"servers":{"a":"2026-12-30 22:14"}})");
    CHECK(synced::save("b", "2026-12-31 08:00") && kept_text().find("\"later\"") != std::string::npos);
    CHECK(synced::load("a") == "2026-12-30 22:14");

    const std::string newer = R"({"schema":2,"servers":{"a":"2026-12-30 22:14"}})";
    put(newer);
    CHECK(synced::load("a").empty() && !synced::save("a", "2026-12-31 08:00") && kept_text() == newer);
    return CHECK_DONE("synced");
}
