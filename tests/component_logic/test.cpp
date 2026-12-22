// Host tests for action/component_logic: what the Components screens say of a
// component and offer, the cache of the last check (absent, newer, damaged,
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

int main()
{
    test_view();
    test_cache();
    test_names();
    CHECK_DONE("component_logic: what is said and offered, the last check's cache, the names");
}
