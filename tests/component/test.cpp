// Host tests for util/component: the sheets the kit gives (the app, the agent,
// the probe for each console) and one an app writes for a module that acts at
// boot; which artifact is whose; which channels are open, and which ask for a
// warning; the manifest, as boreale-link's builds write it, from before "files",
// and each way it can be wrong.
#include "check.h"

#include <string>

#include "util/component.hpp"

using component::Channel;
using component::Component;
using component::Manifest;

static const std::string SHA_A(64, 'a'), SHA_B(64, 'b'), COMMIT(40, 'c');

// A recovery module as an app describes its own.
static Component rescue()
{
    Component c;
    c.id = "rescue";
    c.workflow = "build.yml";
    c.artifact_head = "kittest";
    c.artifact_tail = "rescue";
    c.file = "kittest-rescue.nsp";
    c.manifest = "kittest-rescue.json";
    c.format = component::Format::Nsp;
    c.max_size = 4 * 1024 * 1024;
    c.contract = 2;
    c.source = "kittest";
    c.place = component::Place::Module;
    c.module = { "rescue", 0x4200000000505247ULL, false, "Test rescue" };
    c.at_boot = true;
    return c;
}

static void test_artifacts()
{
    const Component agent = component::agent(1), sw1 = component::probe(false), sw2 = component::probe(true), boot = rescue();
    struct
    {
        const char*      name;
        const Component* of;
    } const names[] = {
        { "boreale-link-0.3.0-pr101-1f0a059-agent", &agent },
        { "boreale-link-0.3.0-main-2bd4996-agent", &agent },
        { "boreale-probe-0.1.0-pr101-1f0a059-switch", &sw1 },
        { "boreale-probe-0.1.0-pr101-1f0a059-switch2", &sw2 },
        { "kittest-1.4.0-pr92-1f0a059-rescue", &boot },
        { "kittest-1.4.0-pr92-1f0a059-nro", &component::app() },
        { "kittest_release", &component::app() },
        // Nobody's: the names from before, a whole release, the app for the other console, an empty middle.
        { "boreale-link-agent", nullptr },
        { "boreale-probe-switch2", nullptr },
        { "boreale-link-0.4.0-release-2bd4996-release", nullptr },
        { "boreale-probe-0.1.0-release-2bd4996-release", nullptr },
        { "kittest-1.4.0-pr92-1f0a059-switch2-nro", nullptr },
        { "kittest-nro", nullptr },
        { "", nullptr },
    };
    for (const auto& n : names)
        for (const Component* c : { &agent, &sw1, &sw2, &boot, &component::app() })
            if (!CHECK(component::is_artifact(n.name, *c) == (c == n.of))) fprintf(stderr, "  %s / %s\n", n.name, c->id.c_str());
}

// Each console's build takes its own file: a Switch 2 must never put the
// Switch's .nro over itself, nor the reverse.
static void test_app_per_console()
{
    const Component sw1 = component::app_for(false), sw2 = component::app_for(true);
    CHECK(sw1.file == "kittest.nro" && sw2.file == "kittest-switch2.nro");
    CHECK(component::is_artifact("kittest-1.4.0-pr92-1f0a059-nro", sw1) && !component::is_artifact("kittest-1.4.0-pr92-1f0a059-switch2-nro", sw1));
    CHECK(component::is_artifact("kittest-1.4.0-pr92-1f0a059-switch2-nro", sw2) && !component::is_artifact("kittest-1.4.0-pr92-1f0a059-nro", sw2));
    CHECK(!component::is_artifact("kittest_release", sw2));
    // A host build is the Switch's.
    CHECK(component::app().file == sw1.file);
}

static void test_channels()
{
    const Component agent = component::agent(1), probe = component::probe(false);
    Component boot = rescue();
    using component::channel_open;
    // The agent's releases for everyone, the rest for developers.
    CHECK(channel_open(agent, Channel::Release, false) && !channel_open(agent, Channel::Main, false) &&
          !channel_open(agent, Channel::PullRequest, false));
    CHECK(channel_open(agent, Channel::Main, true) && channel_open(agent, Channel::PullRequest, true));
    // The probe, all of it for developers.
    CHECK(!channel_open(probe, Channel::Release, false) && channel_open(probe, Channel::Release, true));
    // The boot module's main and pull requests only once the app opens them, with a warning.
    CHECK(channel_open(boot, Channel::Release, false) && !channel_open(boot, Channel::Main, true) &&
          !channel_open(boot, Channel::PullRequest, true));
    boot.test_builds = true;
    CHECK(channel_open(boot, Channel::Main, true) && channel_open(boot, Channel::PullRequest, true));
    CHECK(!channel_open(boot, Channel::Main, false));
    using component::needs_warning;
    CHECK(needs_warning(boot, Channel::Main) && needs_warning(boot, Channel::PullRequest) && !needs_warning(boot, Channel::Release));
    CHECK(!needs_warning(agent, Channel::Main) && !needs_warning(probe, Channel::PullRequest));
    // What to remove on a PC, written on the screen.
    CHECK(component::folder_on_card(boot) == "atmosphere/contents/4200000000505247");
    CHECK(component::folder_on_card(agent) == "atmosphere/contents/4200000000504741");
    CHECK(component::folder_on_card(probe) == "switch/boreale-probe.nro");
    CHECK(component::folder_on_card(component::app()).empty());
    // The app's list keeps its file.
    CHECK(component::cache_name(component::app()) == "dev_builds.json" && component::cache_name(agent) == "dev_builds_agent.json");
}

static std::string entry(const std::string& platform, const std::string& name, const std::string& size, const std::string& sha)
{
    return R"({"platform": ")" + platform + R"(", "name": ")" + name + R"(", "size": )" + size + R"(, "sha256": ")" + sha + R"("})";
}

static std::string doc(const std::string& name, const std::string& fields, const std::string& files)
{
    return R"({"schema": 1, "name": ")" + name + R"(", "version": "0.3.0", "kit": "k", "commit": ")" + COMMIT + "\"" + fields +
           (files.empty() ? "" : ", \"files\": [" + files + "]") + "}";
}

static void test_manifest()
{
    using component::parse_manifest;
    const Component agent = component::agent(1), sw1 = component::probe(false), sw2 = component::probe(true);
    const std::string top = R"(, "protocol": 1, "sha256": ")" + SHA_A + "\"", nsp = entry("switch", "boreale-link.nsp", "10", SHA_A);
    Manifest m;
    CHECK(parse_manifest(doc("boreale-link", top, nsp), agent, &m));
    CHECK(m.version == "0.3.0" && m.protocol == 1 && m.sha256 == SHA_A && m.size == 10 && m.commit == COMMIT && m.kit == "k");
    // From before "files" and "commit" (0.3.0): no size, no commit.
    CHECK(parse_manifest(R"({"schema": 1, "name": "boreale-link", "version": "0.3.0", "protocol": 1, "sha256": ")" + SHA_A + "\"}", agent, &m));
    CHECK(m.size == 0 && m.commit.empty() && m.sha256 == SHA_A);

    // The probe: one entry per console, no protocol, no digest at the top.
    const std::string one = entry("switch", "boreale-probe.nro", "20", SHA_A), two = entry("switch2", "boreale-probe-switch2.nro", "30", SHA_B);
    CHECK(parse_manifest(doc("boreale-probe", "", one + ", " + two), sw1, &m) && m.size == 20 && m.sha256 == SHA_A && m.protocol == 0);
    CHECK(parse_manifest(doc("boreale-probe", "", one + ", " + two), sw2, &m) && m.size == 30 && m.sha256 == SHA_B);
    CHECK(component::compatible(sw2, m));
    // Not built for this console.
    CHECK(!parse_manifest(doc("boreale-probe", "", one), sw2, &m) && !parse_manifest(doc("boreale-probe", "", two), sw1, &m));

    const std::string bad[] = {
        "", "[]", "not json", "{}",
        doc("boreale-probe", top, nsp),                                                  // another component's
        doc("boreale-link", top, entry("switch", "other.nsp", "10", SHA_A)),            // another file
        doc("boreale-link", top, entry("switch", "boreale-link.nsp", "10", SHA_B)),     // the two digests differ
        doc("boreale-link", top, entry("switch", "boreale-link.nsp", "0", SHA_A)),      // no size
        doc("boreale-link", top, entry("switch", "boreale-link.nsp", "\"10\"", SHA_A)),
        doc("boreale-link", R"(, "protocol": 1)", entry("switch", "boreale-link.nsp", "10", "abc")),
        doc("boreale-link", R"(, "sha256": ")" + SHA_A + "\"", nsp),                    // no contract
        doc("boreale-link", R"(, "protocol": 1)", ""),                                  // no digest at all
        doc("boreale-link", top + ", \"files\": []", ""),
    };
    for (const std::string& text : bad)
        if (!CHECK(!parse_manifest(text, agent, &m))) fprintf(stderr, "  %s\n", text.c_str());
    // A newer schema is as good as absent; a key nobody knows changes nothing.
    std::string text = doc("boreale-link", top + R"(, "later": {"a": [1]})", nsp);
    CHECK(parse_manifest(text, agent, &m));
    text.replace(text.find("\"schema\": 1"), 11, "\"schema\": 2");
    CHECK(!parse_manifest(text, agent, &m));

    m.protocol = 2;
    CHECK(!component::compatible(agent, m) && component::compatible(component::agent(2), m));
}

// The agent's two protocols: the second only counts for an app that speaks it.
static void test_protocols()
{
    using component::parse_manifest;
    using component::Fit;
    const Component one = component::agent(1), both = component::agent(1, 3);
    const std::string top = R"(, "protocol": 1, "sha256": ")" + SHA_A + "\"";
    Manifest m;
    // From before "protocols": the only second one there was.
    CHECK(parse_manifest(doc("boreale-link", top, ""), both, &m) && m.protocol == 1 && m.ipc == 3 && component::compatible(both, m));
    CHECK(parse_manifest(doc("boreale-link", top, ""), one, &m) && m.ipc == 0 && component::compatible(one, m));
    CHECK(!component::compatible(component::agent(1, 4), m));
    CHECK(parse_manifest(doc("boreale-link", top + R"(, "protocols": {"relay": 1, "ipc": 4, "documents": 1})", ""), both, &m) && m.ipc == 4);
    CHECK(!component::compatible(both, m) && component::compatible(one, m) && component::compatible(component::agent(1, 4), m));
    // Said twice and not the same, or the second one missing for who needs it.
    CHECK(!parse_manifest(doc("boreale-link", top + R"(, "protocols": {"relay": 2, "ipc": 3})", ""), one, &m));
    CHECK(!parse_manifest(doc("boreale-link", top + R"(, "protocols": {"relay": 1})", ""), both, &m));
    CHECK(!parse_manifest(doc("boreale-link", top + R"(, "protocols": {"relay": 1, "ipc": "3"})", ""), both, &m));
    CHECK(parse_manifest(doc("boreale-link", top + R"(, "protocols": {"relay": 1})", ""), one, &m));

    CHECK(component::fit(both, 1, 3) == Fit::Yes && component::fit(both, 2, 3) == Fit::AppFirst && component::fit(both, 1, 4) == Fit::AppFirst);
    CHECK(component::fit(both, 1, 2) == Fit::TooOld && component::fit(component::agent(2, 3), 1, 3) == Fit::TooOld);
    CHECK(component::fit(component::agent(2, 3), 1, 4) == Fit::AppFirst);   // ahead in one: the app cannot follow
    CHECK(component::fit(component::probe(false), 0, 0) == Fit::Yes);
}

// What tells a component's caches and notes apart, the probe's two among them.
static void test_names()
{
    const Component sw1 = component::probe(false), sw2 = component::probe(true);
    CHECK(component::key(component::agent(1)) == "agent" && component::key(sw1) == "probe" && component::key(sw2) == "probe-switch2");
    CHECK(component::cache_name(sw1) != component::cache_name(sw2));
    CHECK(component::cache_name(sw2).find("probe-switch2") != std::string::npos);
    // Both may be on the card: neither writes over the other's note.
    CHECK(sw1.sd_file != sw2.sd_file && sw1.sd_note != sw2.sd_note);
}

// What is one console's is not offered on the other, each model in turn.
static void test_console_switch1()
{
    CHECK(component::for_console(component::agent(1), false));
    CHECK(component::for_console(component::probe(false), false));
    CHECK(!component::for_console(component::probe(true), false));
}

static void test_console_switch2()
{
    CHECK(!component::for_console(component::agent(1), true));   // a sysmodule, which a Switch 2 has not
    CHECK(!component::for_console(component::probe(false), true));
    CHECK(component::for_console(component::probe(true), true));
}

int main()
{
    test_console_switch1();
    test_console_switch2();
    test_artifacts();
    test_app_per_console();
    test_names();
    test_channels();
    test_manifest();
    test_protocols();
    return CHECK_DONE("component: the sheets, whose artifact, the channels and the manifest");
}
