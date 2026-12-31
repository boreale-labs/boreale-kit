// Host tests of util/works_with: boreale-site's list as an app reads it, keeps
// it and matches it with the console. works-with.json beside this file is
// boreale-site's.
#include <string>

#include "check.h"
#include "temp_dir.hpp"
#include "util/paths.hpp"
#include "util/works_with.hpp"

namespace
{
using works_with::State;

const std::string SMALL = R"({"schema": 1, "extra": 1, "entries": [
  {"key": "a", "name": "A", "kind": "companion", "by": "x", "url": "https://example.org/a",
   "about": {"en-US": "English", "fr": "Français"}, "with": ["kittest"], "platforms": ["switch"],
   "detect": {"nro": ["switch/a.nro", "../escape"], "module": "amod", "later": 1}},
  {"key": "new", "name": "New", "kind": "something-new", "url": "https://example.org/", "with": ["kittest"], "platforms": ["switch"]},
  {"key": "http", "name": "Http", "kind": "app", "url": "http://example.org/", "with": ["kittest"], "platforms": ["switch"]},
  {"key": "other", "name": "Other", "kind": "app", "url": "https://example.org/", "with": ["else"], "platforms": ["switch"]},
  {"key": "two", "name": "Two", "kind": "app", "url": "https://example.org/", "with": ["kittest"], "platforms": ["switch2"]},
  {"key": "ha", "name": "HA", "kind": "integration", "ours": true, "url": "https://example.org/", "with": ["kittest"],
   "platforms": ["switch"], "detect": {"integration": true}},
  7
]})";

bool write_at(const std::string& path, const std::string& text)
{
    std::string why;
    return paths::ensure_dir(path.substr(0, path.rfind('/'))) && paths::atomic_write(path, text, &why);
}
}   // namespace

int main()
{
    bool readable = false;
    const auto list = works_with::read(SMALL, "fr-BE", "kittest", false, &readable);
    CHECK(readable);
    if (!CHECK(list.size() == 2)) return CHECK_DONE("works_with");
    CHECK(list[0].key == "a");
    CHECK(list[0].about == "Français");
    CHECK(list[0].nro.size() == 1);
    CHECK(list[1].ours && list[1].integration);
    CHECK(works_with::read(SMALL, "de", "kittest", false)[0].about == "English");
    CHECK(works_with::read(SMALL, "fr", "kittest", true).size() == 1);

    // Absent, broken, of another schema: no list, which is not an empty one.
    for (const char* text : { "", "[1]", R"({"schema": 2, "entries": []})", R"({"entries": []})", R"({"schema": 1})" }) {
        CHECK(works_with::read(text, "fr", "kittest", false, &readable).empty());
        CHECK(!readable);
    }

    // boreale-site's own file: every entry is read.
    std::string shipped;
    CHECK(paths::read_file("tests/works_with/works-with.json", shipped));
    CHECK(works_with::read(shipped, "fr", "playguard", false).size() == 4);
    CHECK(works_with::read(shipped, "fr", "pulka", false).empty());

    TempDir           dir("works_with");
    const std::string sd   = dir.path();
    const std::string copy = works_with::copy_file(sd);
    std::string       why;

    // Without a copy, the app's; with one, the copy's.
    CHECK(works_with::load(sd, SMALL, "en-US", "kittest", false).size() == 2);
    CHECK(works_with::due(sd, 1000));
    CHECK(works_with::keep(sd, R"({"schema": 1, "entries": []})", 1000, &why));
    CHECK(works_with::load(sd, SMALL, "en-US", "kittest", false).empty());
    CHECK(!works_with::due(sd, 1000 + works_with::EVERY - 1));
    CHECK(works_with::due(sd, 1000 + works_with::EVERY));
    CHECK(works_with::due(sd, 999));

    // What is no list is not kept.
    CHECK(!works_with::keep(sd, "<html>", 2000, &why));
    CHECK(!works_with::keep(sd, R"({"schema": 2, "entries": []})", 2000, &why));

    // A damaged copy leaves the app's, and is written over.
    CHECK(write_at(copy, "{"));
    CHECK(works_with::load(sd, SMALL, "en-US", "kittest", false).size() == 2);
    CHECK(works_with::keep(sd, SMALL, 3000, &why));

    // A newer one leaves the app's, and is never written over.
    const std::string newer = R"({"schema": 2, "entries": []})";
    CHECK(write_at(copy, newer));
    CHECK(works_with::load(sd, SMALL, "en-US", "kittest", false).size() == 2);
    CHECK(!works_with::keep(sd, SMALL, 4000, &why));
    std::string left;
    CHECK(paths::read_file(copy, left) && left == newer);

    // What the console shows.
    CHECK(works_with::state(list[0], sd, true) == State::NONE);
    CHECK(works_with::state(list[1], sd, false) == State::NONE);
    CHECK(works_with::state(list[1], sd, true) == State::LINKED);
    CHECK(write_at(sd + "/config/boreale/relay-requests.json", R"({"schema": 1, "requests": [{"module": "amod"}]})"));
    CHECK(works_with::state(list[0], sd, false) == State::PRESENT);
    CHECK(write_at(sd + "/config/boreale/relay-grants.json", R"({"schema": 1, "apps": {"amod": {"allowed": false}}})"));
    CHECK(works_with::state(list[0], sd, false) == State::PRESENT);
    CHECK(write_at(sd + "/config/boreale/relay-grants.json", R"({"schema": 1, "apps": {"amod": {"allowed": true}}})"));
    CHECK(works_with::state(list[0], sd, false) == State::LINKED);

    works_with::Entry file = list[0];
    file.module.clear();
    CHECK(works_with::state(file, sd, false) == State::NONE);
    CHECK(write_at(sd + "/switch/a.nro", "x"));
    CHECK(works_with::state(file, sd, false) == State::PRESENT);

    return CHECK_DONE("works_with");
}
