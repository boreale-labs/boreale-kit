// Host tests for source/util/pack_keep.cpp: the app's lines in the list a pack
// installer keeps (/config/aio-switch-updater/preserve.txt). Written only when
// such an installer is on the SD card, at the end of the file, every byte of
// the user's left as it is; never twice; taken out when the setting is off or
// a path is no longer given, unless another app still asks for the line; a line
// the user wrote is never removed; the note of a newer version stops everything.
#include "check.h"
#include "temp_dir.hpp"
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include <aurore/extern/nlohmann/json.hpp>

#include "util/pack_keep.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

using pack_keep::Done;
using Paths = std::vector<std::string>;

static const std::string AGENT  = "/atmosphere/contents/4200000000504741";
static const std::string RESCUE = "/atmosphere/contents/4200000000505247";

static std::string full(const std::string& sd_path)
{
    return paths::sd_root() + sd_path;
}

static void make_dir(const std::string& sd_path)
{
    CHECK(std::system(("mkdir -p '" + full(sd_path) + "'").c_str()) == 0);
}

static void put(const std::string& sd_path, const std::string& text)
{
    std::ofstream f(full(sd_path), std::ios::binary | std::ios::trunc);
    f << text;
    CHECK(f.good());
}

static std::string list()
{
    std::string text;
    return paths::read_file(full(pack_keep::sd_path()), text) ? text : "<none>";
}

static nlohmann::json note()
{
    std::string text;
    if (!paths::read_file(shared_json::path("pack-keep"), text)) return {};
    return nlohmann::json::parse(text, nullptr, false);
}

static void pure()
{
    CHECK(pack_keep::sd_path() == "/config/aio-switch-updater/preserve.txt");
    CHECK((pack_keep::own_paths() == Paths{ "/config/boreale", "/switch/boreale" }));

    // As the readers compare: either slash, single, none at the end, any case.
    CHECK(pack_keep::canonical("/Atmosphere\\contents//0100ABCD/") == "/atmosphere/contents/0100abcd");
    CHECK(pack_keep::canonical("/") == "/");

    // The same path, a folder that holds it; not a name that only starts alike,
    // not a path without its first slash (the installer would not match it).
    CHECK(pack_keep::covered("/atmosphere/contents/4200000000504741\n", AGENT));
    CHECK(pack_keep::covered("/ATMOSPHERE/contents/\r\n", AGENT));
    CHECK(pack_keep::covered("/atmosphere/contents/4200000000504741/flags\n", AGENT) == false);
    CHECK(pack_keep::covered("/atmosphere/contents/42000000005047\n", AGENT) == false);
    CHECK(pack_keep::covered("atmosphere/contents/4200000000504741\n", AGENT) == false);
    CHECK(pack_keep::covered("", AGENT) == false);
    CHECK(pack_keep::covered("\n\n", AGENT) == false);

    // Added at the end, the user's bytes untouched, the file's line ends kept.
    auto e = pack_keep::edit("/switch/mine\n", { AGENT, RESCUE }, {});
    CHECK(e.changed && e.text == "/switch/mine\n" + AGENT + "\n" + RESCUE + "\n");
    CHECK((e.added == Paths{ AGENT, RESCUE }) && e.removed.empty());
    e = pack_keep::edit("/switch/mine\r\n/Other  \r\n", { AGENT }, {});
    CHECK(e.text == "/switch/mine\r\n/Other  \r\n" + AGENT + "\r\n");
    // A last line without an end gets one first, so two paths never join.
    e = pack_keep::edit("/switch/mine", { AGENT }, {});
    CHECK(e.text == "/switch/mine\n" + AGENT + "\n");
    e = pack_keep::edit("/switch/mine\r\n/last", { AGENT }, {});
    CHECK(e.text == "/switch/mine\r\n/last\r\n" + AGENT + "\r\n");
    // Never twice, whatever the user's spelling; nothing for a folder kept whole.
    e = pack_keep::edit(AGENT + "\n", { AGENT }, {});
    CHECK(!e.changed && e.added.empty());
    e = pack_keep::edit("/Atmosphere/Contents/4200000000504741/\n", { AGENT }, {});
    CHECK(!e.changed);
    e = pack_keep::edit("/atmosphere/contents\n", { AGENT, RESCUE }, {});
    CHECK(!e.changed);
    // No empty line, no path that is not one from the root, ever.
    e = pack_keep::edit("", { "", "relative/path", "/a\n/b", AGENT }, {});
    CHECK(e.text == AGENT + "\n" && (e.added == Paths{ AGENT }));

    // Taken out: that exact line only, its end with it; the rest as it was.
    e = pack_keep::edit("/switch/mine\r\n" + AGENT + "\r\n\r\n# note\r\n" + RESCUE + "\r\n", {}, { AGENT });
    CHECK(e.changed && e.text == "/switch/mine\r\n\r\n# note\r\n" + RESCUE + "\r\n");
    CHECK((e.removed == Paths{ AGENT }));
    e = pack_keep::edit("/Atmosphere/Contents/4200000000504741\n", {}, { AGENT });
    CHECK(!e.changed);   // the user's spelling is the user's line
    e = pack_keep::edit(AGENT + "\n", {}, { AGENT });
    CHECK(e.changed && e.text.empty());
    // Out and in at once.
    e = pack_keep::edit(AGENT + "\n/switch/mine\n", { RESCUE }, { AGENT });
    CHECK(e.text == "/switch/mine\n" + RESCUE + "\n");
}

int main()
{
    TempDir tmp("pack_keep", TempDir::Enter);   // paths::sd_root() is ./kittest_data/sd on the host
    pure();

    const Paths guard = { "/config/boreale", "/config/playguard", AGENT, RESCUE };
    const Paths shelf = { "/config/boreale", "/config/pulka", AGENT };
    std::string err;

    // No such installer on the SD card: nothing is made, not even its folder.
    Done d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged && err.empty());
    CHECK(!pack_keep::tool_found());
    CHECK(list() == "<none>" && note().is_null());
    d = pack_keep::sync(false, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged && list() == "<none>" && note().is_null());

    // Its .nro alone counts, as its folder does.
    make_dir("/switch");
    put("/switch/OQB-updater.nro", "NRO");
    CHECK(pack_keep::tool_found());
    CHECK(std::remove(full("/switch/OQB-updater.nro").c_str()) == 0);
    make_dir("/config/aio-switch-updater");
    CHECK(pack_keep::tool_found());

    // No file yet: made with the app's lines, noted as the app's.
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.added == 4 && d.removed == 0);
    CHECK(list() == "/config/boreale\n/config/playguard\n" + AGENT + "\n" + RESCUE + "\n");
    nlohmann::json n = note();
    CHECK(n.value("schema", 0) == 1);
    CHECK(n["lines"][AGENT] == nlohmann::json::array({ "playguard" }));
    CHECK(n["lines"].size() == 4);
    // Again: nothing to do.
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged);

    // A second app: only what is not there yet, and its name beside the first's.
    d = pack_keep::sync(true, "pulka", shelf, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.added == 1);
    CHECK(list() == "/config/boreale\n/config/playguard\n" + AGENT + "\n" + RESCUE + "\n/config/pulka\n");
    n = note();
    CHECK(n["lines"][AGENT] == nlohmann::json::array({ "playguard", "pulka" }));
    CHECK(n["lines"]["/config/pulka"] == nlohmann::json::array({ "pulka" }));

    // The first one off: its own lines go, the shared ones stay for the other.
    d = pack_keep::sync(false, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.removed == 2);
    CHECK(list() == "/config/boreale\n" + AGENT + "\n/config/pulka\n");
    n = note();
    CHECK(n["lines"][AGENT] == nlohmann::json::array({ "pulka" }));
    CHECK(!n["lines"].contains(RESCUE));
    // The other off too: no line left, no file left.
    d = pack_keep::sync(false, "pulka", shelf, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.removed == 3);
    CHECK(list() == "<none>");
    CHECK(note()["lines"].empty());

    // The user's file: their lines stay byte for byte, theirs are never noted
    // nor removed, even one that says what the app would have written.
    const std::string theirs = "/atmosphere/contents/0100000000001000\r\n" + RESCUE + "\r\n/SaltySD/plugins";
    put(pack_keep::sd_path(), theirs);
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.added == 3);
    CHECK(list() == theirs + "\r\n/config/boreale\r\n/config/playguard\r\n" + AGENT + "\r\n");
    CHECK(!note()["lines"].contains(RESCUE));
    d = pack_keep::sync(false, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.removed == 3);
    CHECK(list() == theirs + "\r\n");   // the line end the app gave their last line stays

    // A module removed: its line goes, the others stay.
    put(pack_keep::sd_path(), "/switch/mine\n");
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.added == 4);
    d = pack_keep::sync(true, "playguard", { "/config/boreale", "/config/playguard", AGENT }, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.removed == 1 && d.added == 0);
    CHECK(list() == "/switch/mine\n/config/boreale\n/config/playguard\n" + AGENT + "\n");

    // The user took one of the app's lines out by hand: put back while it is asked for.
    put(pack_keep::sd_path(), "/switch/mine\n/config/boreale\n/config/playguard\n");
    d = pack_keep::sync(true, "playguard", { "/config/boreale", "/config/playguard", AGENT }, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.added == 1);
    CHECK(list() == "/switch/mine\n/config/boreale\n/config/playguard\n" + AGENT + "\n");

    // A write stopped before its last step: the ".tmp" is the file.
    CHECK(std::rename(full(pack_keep::sd_path()).c_str(), (full(pack_keep::sd_path()) + ".tmp").c_str()) == 0);
    d = pack_keep::sync(true, "playguard", { "/config/boreale", "/config/playguard", AGENT }, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged);
    CHECK(paths::file_exists(full(pack_keep::sd_path())));
    CHECK(list() == "/switch/mine\n/config/boreale\n/config/playguard\n" + AGENT + "\n");

    // The installer gone from the card: nothing is written, the app's name leaves the note.
    CHECK(std::system(("rm -r '" + full("/config/aio-switch-updater") + "'").c_str()) == 0);
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged);
    CHECK(list() == "<none>" && note()["lines"].empty());

    // What is not a list the app can read is never written over.
    make_dir("/config/aio-switch-updater/preserve.txt");
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Failed && !err.empty());
    CHECK(note()["lines"].empty());
    CHECK(std::system(("rmdir '" + full(pack_keep::sd_path()) + "'").c_str()) == 0);

    // A note a newer version wrote: read as none, never written over, the list left alone.
    const std::string newer = "{\n  \"schema\": 2,\n  \"lines\": {},\n  \"later\": true\n}\n";
    put("/config/boreale/pack-keep.json", newer);
    put(pack_keep::sd_path(), "/switch/mine\n");
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged);
    CHECK(list() == "/switch/mine\n");
    std::string kept;
    CHECK(paths::read_file(shared_json::path("pack-keep"), kept) && kept == newer);

    // A key this version does not know is kept.
    put("/config/boreale/pack-keep.json", "{\"schema\":1,\"lines\":{},\"since\":\"2026\"}");
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Written && d.added == 4);
    CHECK(note().value("since", "") == "2026");

    // A damaged note: put aside, a new one written; the lines already there are
    // then the user's for good (kept, which is the safe side).
    put("/config/boreale/pack-keep.json", "{ not json");
    d = pack_keep::sync(true, "playguard", guard, &err);
    CHECK(d.outcome == Done::Outcome::Unchanged);
    CHECK(note().value("schema", 0) == 1 && note()["lines"].empty());
    d = pack_keep::sync(false, "playguard", guard, &err);
    CHECK(list() == "/switch/mine\n/config/boreale\n/config/playguard\n" + AGENT + "\n" + RESCUE + "\n");

    // An earlier build's lines for its own folders (before the apps shared
    // one): taken out for the shared ones, the user's stay.
    {
        put("/config/boreale/pack-keep.json", "{\"schema\":1,\"lines\":{}}");
        put(pack_keep::sd_path(), "/switch/mine\n");
        d = pack_keep::sync(true, "playguard", { "/config/boreale", "/config/playguard", "/switch/playguard" }, &err);
        CHECK(d.added == 3);
        d = pack_keep::sync(true, "playguard", pack_keep::own_paths(), &err);
        CHECK(d.outcome == Done::Outcome::Written && d.added == 1 && d.removed == 2);
        CHECK(list() == "/switch/mine\n/config/boreale\n/switch/boreale\n");
    }

    return CHECK_DONE("pack_keep: all checks passed");
}
