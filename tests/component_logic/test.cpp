// Host tests for action/component_logic: what the Components screens say of a
// component and offer, which release this app can use, the cache of the last check (absent, newer, damaged,
// unknown keys kept), the day's check and how a build is named.
#include "check.h"

#include <string>
#include <vector>

#include "action/component_logic.hpp"
#include "util/json_util.hpp"

using component_logic::Facts;
using component_logic::From;
using component_logic::Main;
using component_logic::Status;
using component_logic::View;
using compat::Word;

static const component::Component AGENT = component::agent(1);
static const component::Component PROBE = component::probe(false);
static const component::Component PROBE2 = component::probe(true);

static const std::string SHA_A(64, 'a'), SHA_B(64, 'b'), SHA_C(64, 'c');
static const std::string COMMIT = "9c20e4d0123456789abcdef0123456789abcdef0";

static Facts on_card(const char* version, const std::string& sha, const char* channel = "release")
{
    Facts f;
    f.component = AGENT;
    f.installed.installed = true;
    f.installed.version = version;
    f.installed.sha256 = sha;
    f.installed.source = sysmodule::AGENT_SOURCE;
    f.installed.channel = channel;
    return f;
}

static component::Manifest manifest(const char* version, const std::string& sha, int protocol = 1)
{
    component::Manifest m;
    m.version = version;
    m.sha256 = sha;
    m.protocol = protocol;
    m.commit = COMMIT;
    m.size = 1000;
    return m;
}

static void releases(Facts* f, const component::Manifest& m)
{
    f->known.read = true;
    f->known.release = m;
}

static sysmodule::Bundle carried(const char* version, const std::string& sha)
{
    sysmodule::Bundle b;
    b.present = true;
    b.version = version;
    b.sha256 = sha;
    b.source = sysmodule::AGENT_SOURCE;
    b.channel = "release";
    return b;
}

// boreale-link's document, for this app: 0.7.0 asks for a version that is not out,
// 0.6.0 for 1.6.0, the others go with this one.
static compat::Matrix matrix(const std::string& tried = "")
{
    const auto agent = [](const std::string& version, int relay, const std::string& app) {
        return R"({"version": ")" + version + R"(", "protocols": {"relay": )" + std::to_string(relay) + R"(, "ipc": 3}, "apps": {"kittest": )" + app + "}}";
    };
    compat::Matrix m;
    CHECK(compat::parse(R"({"schema": 1, "agents": [)" + agent("0.7.0", 3, "null") + "," + agent("0.6.0", 2, "\"1.6.0\"") + "," + agent("0.5.0", 1, "\"1.4.0\"") +
                            "," + agent("0.4.0", 1, "\"1.4.0\"") + "," + agent("0.3.0", 1, "\"1.4.0\"") + "], \"tried\": [" + tried + "]}",
                        "kittest", &m));
    return m;
}

static std::string pair(const char* agent, const char* result)
{
    return std::string(R"({"app": "kittest", "version": "1.5.0", "date": "2026-12-20", "agent": ")") + agent + R"(", "result": ")" + result + "\"}";
}

static void test_view()
{
    // Nothing on the card, nothing known: only a check to do.
    Facts f;
    f.component = AGENT;
    View v = component_logic::view(f);
    CHECK(v.status == Status::NotInstalled && v.main == Main::Check && v.from == From::None && !v.attention);
    // The copy carried is to be had without the network; not installed is no news.
    f.carried = carried("0.4.0", SHA_A);
    v = component_logic::view(f);
    CHECK(v.status == Status::NotInstalled && v.main == Main::Install && v.from == From::Carried && v.version == "0.4.0" && !v.attention);
    // A newer release goes before it.
    releases(&f, manifest("0.5.0", SHA_B));
    v = component_logic::view(f);
    CHECK(v.main == Main::Install && v.from == From::Release && v.version == "0.5.0" && !v.attention);

    // Installed, its releases never read: nothing is claimed.
    f = on_card("0.4.0", SHA_A);
    v = component_logic::view(f);
    CHECK(v.status == Status::Installed && v.main == Main::Check);
    releases(&f, manifest("0.4.0", SHA_A));
    CHECK(component_logic::view(f).status == Status::UpToDate);
    // An update, worth a word.
    releases(&f, manifest("0.5.0", SHA_B));
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.main == Main::Update && v.from == From::Release && v.version == "0.5.0" && v.attention && !v.set_aside);
    // The one that was left for this one: still to be had, but said by nobody.
    f.installed.left = SHA_B;
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.main == Main::Update && v.set_aside && !v.attention);
    // The carried copy that was left: the same.
    f = on_card("0.4.0", SHA_A);
    f.carried = carried("0.5.0", SHA_B);
    CHECK(component_logic::view(f).attention && component_logic::view(f).from == From::Carried);
    f.installed.left = SHA_B;
    CHECK(component_logic::view(f).set_aside && !component_logic::view(f).attention);

    // Another contract: the app first; not news of the component.
    f = on_card("0.4.0", SHA_A);
    releases(&f, manifest("0.6.0", SHA_C, 2));
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.main == Main::UpdateApp && v.version == "0.6.0" && !v.attention && v.from == From::None);
    CHECK(v.held.version == "0.6.0" && v.held.why.word == Word::AppNewer && !v.held_installed);
    // ...but a carried copy that fits is still offered.
    f.carried = carried("0.5.0", SHA_B);
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.from == From::Carried && v.version == "0.5.0");

    // A test build stays until another is picked: the release is a way back, not an update.
    f = on_card("0.4.0", SHA_A, "main");
    f.installed.commit = COMMIT;
    releases(&f, manifest("0.5.0", SHA_B));
    v = component_logic::view(f);
    CHECK(v.status == Status::TestBuild && v.main == Main::Check && v.to_releases && v.from == From::Release && !v.attention);
    f.known = {};
    CHECK(!component_logic::view(f).to_releases);

    // The app comes with a later one of main: an update, named by its commit as once installed.
    f = on_card("0.4.0", SHA_A, "main");
    f.installed.commit = "2702a6640ba358d2793bb2700138a2d3e5e3b810";
    f.installed.date = "2026-12-21T10:00:00Z";
    f.carried = carried("0.4.0", SHA_B);
    f.carried.channel = "main";
    f.carried.commit = COMMIT;
    f.carried.date = "2026-12-22T10:00:00Z";
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.main == Main::Update && v.from == From::Carried && v.version == "main 9c20e4d" && v.attention && !v.to_releases);
    // The release both name is behind them: not offered instead.
    releases(&f, manifest("0.4.0", SHA_C));
    CHECK(component_logic::view(f).from == From::Carried);
    // What was tried with that release says nothing of it.
    f.app_version = "1.5.0";
    f.known.compat = matrix(pair("0.4.0", "works"));
    v = component_logic::view(f);
    CHECK(component_logic::offered_answer(f, v).word != Word::Works);
    f.known.compat = {};
    // Left for the one there: offered, said by nobody.
    f.installed.left = SHA_B;
    CHECK(component_logic::view(f).set_aside && !component_logic::view(f).attention);
    f.installed.left.clear();
    // An earlier one, or one that cannot be placed: what is there stays.
    for (const char* date : { "2026-12-20T10:00:00Z", "" }) {
        f.carried.date = date;
        v = component_logic::view(f);
        CHECK(v.status == Status::TestBuild && v.from != From::Carried && !v.attention);
    }
    // Before the first install, the same name; the release behind it does not go first.
    f.installed = {};
    v = component_logic::view(f);
    CHECK(v.status == Status::NotInstalled && v.main == Main::Install && v.from == From::Carried && v.version == "main 9c20e4d");
    releases(&f, manifest("0.5.0", SHA_C));
    CHECK(component_logic::view(f).from == From::Release && component_logic::view(f).version == "0.5.0");

    // In place, not started yet: before anything else, and worth a word.
    f = on_card("0.5.0", SHA_B);
    f.restart_pending = true;
    releases(&f, manifest("0.6.0", SHA_C));
    v = component_logic::view(f);
    CHECK(v.status == Status::Restart && v.main == Main::Restart && v.attention);
    f.installed.installed = false;
    CHECK(component_logic::view(f).status == Status::NotInstalled);

    // Nothing published.
    f = on_card("0.4.0", SHA_A);
    f.known.none = true;
    CHECK(component_logic::view(f).status == Status::Installed);
}

static void test_compat()
{
    // The latest asks for a newer app; the newest this one can take is offered, and only that one.
    Facts f = on_card("0.4.0", SHA_A);
    f.app_version = "1.5.0";
    releases(&f, manifest("0.6.0", SHA_C, 2));
    f.known.compat = matrix();
    f.known.has_usable = true;
    f.known.usable = manifest("0.5.0", SHA_B);
    View v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.main == Main::Update && v.from == From::Release && v.version == "0.5.0" && v.release.sha256 == SHA_B && v.attention);
    CHECK(v.held.version == "0.6.0" && v.held.why.word == Word::AppVersion && v.held.why.app == "1.6.0" && !v.held_installed);
    CHECK(component_logic::offered_answer(f, v).word == Word::Untried);
    // The one left for this one is not said again, though it is not the latest.
    f.installed.left = SHA_B;
    CHECK(component_logic::view(f).set_aside && !component_logic::view(f).attention);
    // Not installed yet: the same one.
    f.installed = {};
    v = component_logic::view(f);
    CHECK(v.status == Status::NotInstalled && v.main == Main::Install && v.version == "0.5.0" && v.release.sha256 == SHA_B);
    // A carried copy as new as it needs no download.
    f = on_card("0.4.0", SHA_A);
    f.app_version = "1.5.0";
    releases(&f, manifest("0.6.0", SHA_C, 2));
    f.known.compat = matrix();
    f.known.has_usable = true;
    f.known.usable = manifest("0.5.0", SHA_B);
    f.carried = carried("0.5.0", SHA_B);
    CHECK(component_logic::view(f).from == From::Carried);
    f.carried = {};

    // In place already: the app first, with the version to get, and nothing older.
    f.installed.version = "0.5.0";
    f.installed.sha256 = SHA_B;
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.from == From::None && v.main == Main::UpdateApp && v.held.why.app == "1.6.0" && !v.held_installed && !v.attention);
    compat::Answer there;
    CHECK(component_logic::installed_answer(f, &there) && there.word == Word::Untried);
    // The app was updated since the check: what was kept is judged again, and the one there is behind now.
    f.component = component::agent(2);
    f.app_version = "1.6.0";
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && v.version == "0.6.0" && v.release.sha256 == SHA_C && v.held_installed && v.held.why.word == Word::TooOld);
    f.component = AGENT;
    f.app_version = "1.5.0";

    // It asks for a version of the app that is not out: nothing to update to.
    releases(&f, manifest("0.7.0", SHA_C, 3));
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.main == Main::Check && v.held.why.word == Word::AppNotOut);

    // The document could not be read: the one in place stays, and no version is named.
    f.known.compat = {};
    f.known.has_usable = false;
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.from == From::None && v.held.why.word == Word::AppNewer && v.held.why.app.empty());
    CHECK(component_logic::releases(f, 5).empty());
    CHECK(!component_logic::installed_answer(f, &there));
    // Nor the network at all.
    f.known = {};
    v = component_logic::view(f);
    CHECK(v.status == Status::Installed && v.main == Main::Check && v.from == From::None && v.held.version.empty());

    // This app is behind the agent another app installed: never an older one instead.
    f = on_card("0.6.0", SHA_C);
    f.app_version = "1.5.0";
    f.carried = carried("0.5.0", SHA_B);
    releases(&f, manifest("0.6.0", SHA_C, 2));
    v = component_logic::view(f);   // its manifest is enough to know
    CHECK(v.status == Status::Incompatible && v.held_installed && v.held.version == "0.6.0" && v.from == From::None && v.main == Main::UpdateApp);
    f.known.compat = matrix();
    f.known.has_usable = true;
    f.known.usable = manifest("0.5.0", SHA_B);
    CHECK(component_logic::view(f).held.why.app == "1.6.0" && component_logic::view(f).from == From::None);
    // Even with a later one out, which it cannot use either.
    releases(&f, manifest("0.7.0", SHA_A, 3));
    v = component_logic::view(f);
    CHECK(v.held_installed && v.held.version == "0.6.0" && v.main == Main::UpdateApp);
    // The same number from somewhere else is not that release.
    f.installed.source = "kittest";
    CHECK(!component_logic::installed_answer(f, &there));

    // This app is ahead of every agent: too old, there is nothing to update.
    f = on_card("0.5.0", SHA_B);
    f.component = component::agent(4);
    f.app_version = "2.0.0";
    releases(&f, manifest("0.7.0", SHA_C, 3));
    f.known.compat = matrix();
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.main == Main::Check && v.held.version == "0.7.0" && v.held.why.word == Word::TooOld);

    // The same protocols, but tried on a console: it works, or it does not and is not offered.
    f = on_card("0.4.0", SHA_A);
    f.app_version = "1.5.0";
    releases(&f, manifest("0.5.0", SHA_B));
    f.known.compat = matrix(pair("0.5.0", "works"));
    v = component_logic::view(f);
    CHECK(v.status == Status::Update && component_logic::offered_answer(f, v).word == Word::Works);
    f.known.compat = matrix(pair("0.5.0", "fails"));
    v = component_logic::view(f);
    CHECK(v.status == Status::Incompatible && v.from == From::None && v.main == Main::Check && v.held.why.word == Word::Fails);

    // The list: newest first, the one installed kept in it.
    f = on_card("0.3.0", SHA_A);
    f.app_version = "1.5.0";
    releases(&f, manifest("0.7.0", SHA_C, 3));
    f.known.compat = matrix();
    auto list = component_logic::releases(f, 5);
    CHECK(list.size() == 5 && list[0].version == "0.7.0" && list[0].answer.word == Word::AppNotOut && list[1].answer.app == "1.6.0" && list[4].installed);
    list = component_logic::releases(f, 3);
    CHECK(list.size() == 3 && list[1].version == "0.6.0" && list[2].version == "0.3.0" && list[2].installed);
    f.installed = {};
    list = component_logic::releases(f, 3);
    CHECK(list.size() == 3 && list[2].version == "0.5.0" && !list[2].installed);

    // Kept from one run to the next, with the answer.
    const std::vector<component::Component> all = { AGENT };
    component_logic::Cache c;
    c.checked = "2026-12-22";
    c.found["agent"] = f.known;
    c.found["agent"].has_usable = true;
    c.found["agent"].usable = manifest("0.5.0", SHA_B);
    c.found["agent"].usable.ipc = 3;
    component_logic::Cache back = component_logic::decode(component_logic::encode(c, all), all);
    const component_logic::Known& k = back.found["agent"];
    CHECK(k.compat.read && k.compat.agents.size() == 5 && k.compat.agents[1].app == "1.6.0");
    CHECK(k.has_usable && k.usable.version == "0.5.0" && k.usable.sha256 == SHA_B && k.usable.ipc == 3 && k.usable.size == 1000);
    // Not known any more: not left behind in the file.
    back.found["agent"].compat = {};
    back.found["agent"].has_usable = false;
    const std::string text = component_logic::encode(back, all);
    CHECK(text.find("\"compat\"") == std::string::npos && text.find("\"usable\"") == std::string::npos);
}

static dev_builds::Build release_build(const std::string& sha)
{
    dev_builds::Build b;
    b.kind = dev_builds::Kind::Release;
    b.version = "0.5.0";
    b.date = "2026-12-20T10:00:00Z";
    b.url = "https://github.com/boreale-labs/boreale-link/releases/download/v0.5.0/boreale-link.nsp";
    b.size = 1000;
    b.sha256 = sha;
    b.notes = "### Features\n\n* something";
    return b;
}

static void test_cache()
{
    const std::vector<component::Component> all = { AGENT, PROBE, PROBE2 };
    CHECK(component::key(AGENT) == "agent" && component::key(PROBE) == "probe" && component::key(PROBE2) == "probe-switch2");

    component_logic::Cache c;
    c.checked = "2026-12-22";
    component_logic::Known k;
    k.read = true;
    k.release = manifest("0.5.0", SHA_B);
    k.detailed = true;
    k.build = release_build(SHA_B);
    c.found["agent"] = k;
    component_logic::Known none;
    none.none = true;
    c.found["probe"] = none;
    const std::string text = component_logic::encode(c, all);
    component_logic::Cache back = component_logic::decode(text, all);
    CHECK(back.checked == "2026-12-22" && !back.newer && back.found.size() == 2);
    CHECK(back.found["agent"].read && back.found["agent"].release.version == "0.5.0" && back.found["agent"].release.size == 1000);
    CHECK(back.found["agent"].release.commit == COMMIT && back.found["agent"].release.protocol == 1);
    CHECK(back.found["agent"].detailed && back.found["agent"].build.notes == k.build.notes && back.found["agent"].build.date == k.build.date);
    CHECK(back.found["probe"].none && !back.found["probe"].read);

    // Details of another file than the manifest's are not kept with it.
    c.found["agent"].build = release_build(SHA_C);
    back = component_logic::decode(component_logic::encode(c, all), all);
    CHECK(back.found["agent"].read && !back.found["agent"].detailed);

    // Absent or damaged: nothing known, and it may be written.
    CHECK(component_logic::decode("", all).found.empty() && !component_logic::decode("", all).newer);
    CHECK(component_logic::decode("[1]", all).found.empty());
    CHECK(component_logic::decode("{\"schema\":1,\"checked\":\"yesterday\",\"components\":{\"agent\":{\"manifest\":{\"version\":\"x\"}}}}", all).found.empty());
    CHECK(component_logic::decode("{\"schema\":1,\"checked\":\"yesterday\"}", all).checked.empty());
    // A later version's file: absent, and said so.
    back = component_logic::decode("{\"schema\":2,\"checked\":\"2026-12-22\",\"components\":{}}", all);
    CHECK(back.newer && back.checked.empty() && back.found.empty());

    // What this version does not know is written back, and so is what another app's component left.
    back = component_logic::decode("{\"schema\":1,\"future\":7,\"components\":{\"other\":{\"a\":1},\"agent\":{\"none\":true,\"later\":2}}}", all);
    CHECK(back.found["agent"].none);
    back.found["agent"] = k;
    nlohmann::json j;
    CHECK(json_util::parse(component_logic::encode(back, all), &j));
    CHECK(j["future"] == 7 && j["components"]["other"]["a"] == 1 && j["components"]["agent"]["later"] == 2);
    CHECK(!j["components"]["agent"].contains("none") && j["components"]["agent"]["manifest"]["version"] == "0.5.0");

    c.checked = "2026-12-22";
    CHECK(!component_logic::check_due(c, "2026-12-22", true));
    CHECK(component_logic::check_due(c, "2026-12-23", true) && !component_logic::check_due(c, "2026-12-23", false));
}

static void test_names()
{
    CHECK(component_logic::version_label("0.5.0", "release", COMMIT) == "0.5.0");
    CHECK(component_logic::version_label("0.5.0", "", "") == "0.5.0");
    CHECK(component_logic::version_label("0.5.0", "main", COMMIT) == "main 9c20e4d");
    CHECK(component_logic::version_label("0.5.0", "pr", COMMIT) == "PR 9c20e4d");
    CHECK(component_logic::version_label("0.5.0", "commit", COMMIT) == "9c20e4d");
    CHECK(component_logic::version_label("0.5.0", "main", "") == "0.5.0");
    CHECK(component_logic::version_label("", "", "").empty());

    sysmodule::State s = on_card("0.5.0", SHA_B).installed;
    CHECK(component_logic::is_installed(s, release_build(SHA_B)) && !component_logic::is_installed(s, release_build(SHA_C)));
    dev_builds::Build b;
    b.kind = dev_builds::Kind::Main;
    b.commit = "9c20e4d";
    s.commit = COMMIT;
    CHECK(!component_logic::is_installed(s, b));   // the release of that commit, not main's build
    s.channel = "main";
    CHECK(component_logic::is_installed(s, b));
    b.commit = "0000000";
    CHECK(!component_logic::is_installed(s, b));
    s.installed = false;
    CHECK(!component_logic::is_installed(s, release_build(SHA_B)));
}

static void test_tell_apart()
{
    const std::string a(64, 'a'), b(64, 'b');
    const auto        told = component_logic::tell_apart({ { "1.5.0", a, "1111111222" }, { "1.5.0", b, "3333333444" }, { "1.4.0", b, "5555555" }, { "", a, "9999999" } });
    CHECK(told[0] == "1.5.0 (1111111)" && told[1] == "1.5.0 (3333333)" && told[2] == "1.4.0" && told[3].empty());
    // The same file twice, or one whose commit is not known: nothing to add.
    CHECK(component_logic::tell_apart({ { "2.0.0", a, "1111111" }, { "2.0.0", a, "1111111" } })[0] == "2.0.0");
    CHECK(component_logic::tell_apart({ { "2.0.0", a, "" }, { "2.0.0", b, "" } })[1] == "2.0.0");
    CHECK(component_logic::tell_apart({ { "PR 1111111", a, "1111111222" }, { "PR 1111111", b, "1111111222" } })[0] == "PR 1111111");
}

int main()
{
    test_tell_apart();
    test_view();
    test_compat();
    test_cache();
    test_names();
    return CHECK_DONE("component_logic: what is said and offered, the last check's cache, the names");
}
