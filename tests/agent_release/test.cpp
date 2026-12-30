// Host tests for util/agent_release: the manifest of boreale-link's release (a
// newer schema or a missing field is refused, a field it does not know is
// ignored), the decision, and the version.txt of a copy taken from a release.
#include "check.h"

#include <string>

#include "util/agent_release.hpp"
#include "util/component_install.hpp"

using agent_release::Manifest;
using agent_release::Verdict;

static const component::Component AGENT = component::agent(1);

static const char* SHA_A = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
static const char* SHA_C = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
static const char* SHA_B = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";

static std::string doc(const std::string& version, const std::string& protocol, const std::string& sha,
                       const std::string& extra = "", const std::string& schema = "\"schema\": 1, ")
{
    return "{" + schema + "\"name\": \"boreale-link\", \"version\": \"" + version + "\", \"protocol\": " + protocol +
           ", \"tid\": \"0x4200000000504741\", \"sha256\": \"" + sha + "\", \"kit\": \"abc123\"" + extra + "}";
}

static void test_parse()
{
    Manifest m;
    CHECK(component::parse_manifest(doc("1.2.0", "1", SHA_A), AGENT, &m));
    CHECK(m.version == "1.2.0" && m.protocol == 1 && m.sha256 == SHA_A && m.kit == "abc123");

    // No schema is schema 1; a field this version does not know changes nothing.
    CHECK(component::parse_manifest(doc("1.2.0", "1", SHA_A, ", \"future\": [1, 2]", ""), AGENT, &m));
    CHECK(component::parse_manifest(doc("1.2.0", "1", SHA_A, ", \"future\": {\"a\": 1}"), AGENT, &m));

    // A newer schema is read as absent, without a crash.
    CHECK(!component::parse_manifest(doc("1.2.0", "1", SHA_A, "", "\"schema\": 2, "), AGENT, &m));

    // A required field missing or malformed.
    CHECK(!component::parse_manifest("", AGENT, &m));
    CHECK(!component::parse_manifest("[]", AGENT, &m));
    CHECK(!component::parse_manifest("{\"schema\": 1}", AGENT, &m));
    CHECK(!component::parse_manifest(doc("one", "1", SHA_A), AGENT, &m));
    CHECK(!component::parse_manifest(doc("1.2.0", "0", SHA_A), AGENT, &m));
    CHECK(!component::parse_manifest(doc("1.2.0", "\"1\"", SHA_A), AGENT, &m));
    CHECK(!component::parse_manifest(doc("1.2.0", "1", "abcd"), AGENT, &m));
    CHECK(!component::parse_manifest(doc("1.2.0", "1", std::string(64, 'G')), AGENT, &m));
    CHECK(!component::parse_manifest(doc("1.2.0", "1", std::string(64, 'A')), AGENT, &m));   // upper case
}

// What is on the card: a build with the releases' version, unless said otherwise.
static sysmodule::State card(const char* sha, const char* version, const char* source = sysmodule::AGENT_SOURCE,
                             const char* channel = "release")
{
    sysmodule::State s;
    s.installed = true;
    s.sha256 = sha;
    s.version = version;
    s.source = source;
    s.channel = channel;
    return s;
}

// The copy the app carries.
static sysmodule::Bundle carried(const char* version, const char* source = sysmodule::AGENT_SOURCE)
{
    sysmodule::Bundle b;
    b.present = true;
    b.sha256 = SHA_C;
    b.version = version;
    b.source = source;
    b.channel = "release";
    return b;
}

static void test_decide()
{
    using agent_release::decide;
    const sysmodule::State none;
    const sysmodule::Bundle nothing;
    Manifest r;
    r.version = "1.2.0";
    r.protocol = 1;
    r.sha256 = SHA_A;

    // Nothing installed, nothing carried: the release is the one.
    CHECK(decide(AGENT, none, nothing, r) == Verdict::Newer);
    // Newer than what is on the card.
    CHECK(decide(AGENT, card(SHA_B, "1.1.0"), nothing, r) == Verdict::Newer);
    // The same build on the card, whatever its version file says.
    CHECK(decide(AGENT, card(SHA_A, "", "", ""), nothing, r) == Verdict::UpToDate);
    CHECK(decide(AGENT, card(SHA_A, "0.0.1"), carried("0.0.1"), r) == Verdict::UpToDate);
    // As new as the card's, or older.
    CHECK(decide(AGENT, card(SHA_B, "1.2.0"), nothing, r) == Verdict::UpToDate);
    CHECK(decide(AGENT, card(SHA_B, "1.3.0"), nothing, r) == Verdict::UpToDate);
    // As new as the copy this build carries: the carried one is offered by the update already.
    CHECK(decide(AGENT, card(SHA_B, "1.0.0"), carried("1.2.0"), r) == Verdict::UpToDate);
    CHECK(decide(AGENT, none, carried("1.2.0"), r) == Verdict::UpToDate);
    CHECK(decide(AGENT, none, carried("1.1.0"), r) == Verdict::Newer);

    // An app's version is not the agent's: 1.4.0 from before (no source), an app's
    // own build on the card or carried, all above the release's number.
    r.version = "0.3.0";
    CHECK(decide(AGENT, card(SHA_B, "1.4.0", "", ""), nothing, r) == Verdict::Newer);
    CHECK(decide(AGENT, card(SHA_B, "1.4.0", "playguard"), carried("1.4.0", "playguard"), r) == Verdict::Newer);
    CHECK(decide(AGENT, none, carried("1.4.0", "playguard"), r) == Verdict::Newer);
    // Once the release is in place, that is settled.
    CHECK(decide(AGENT, card(SHA_A, "0.3.0"), carried("1.4.0", "playguard"), r) == Verdict::UpToDate);
    // A build of main asked for the releases: that is the way back to them,
    // the carried copy being no longer offered over it.
    CHECK(decide(AGENT, card(SHA_B, "0.4.0-main", sysmodule::AGENT_SOURCE, "main"), nothing, r) == Verdict::Newer);
    CHECK(decide(AGENT, card(SHA_B, "0.4.0-main", sysmodule::AGENT_SOURCE, "main"), carried("0.3.0"), r) == Verdict::Newer);
    r.version = "1.2.0";

    // Another protocol than this build's: newer, but not for it.
    r.protocol = 2;
    CHECK(decide(AGENT, card(SHA_B, "1.1.0"), nothing, r) == Verdict::Incompatible);
    CHECK(decide(AGENT, card(SHA_B, "1.4.0", "", ""), nothing, r) == Verdict::Incompatible);
    // …and a release that is not newer is up to date whatever it speaks.
    CHECK(decide(AGENT, card(SHA_B, "1.2.0"), nothing, r) == Verdict::UpToDate);
}

// What the app may propose by itself.
static void test_unasked()
{
    agent_release::Check c;
    c.verdict = Verdict::Newer;
    c.release.version = "1.2.0";
    c.release.sha256 = SHA_A;
    CHECK(agent_release::unasked({}, c));
    sysmodule::State s = card(SHA_B, "1.1.0");
    CHECK(agent_release::unasked(s, c));
    // The user went back from it, or it did not start: only when asked for.
    s.left = SHA_A;
    CHECK(!agent_release::unasked(s, c));
    // The release after it is another matter.
    c.release.sha256 = SHA_C;
    CHECK(agent_release::unasked(s, c));
    // A build picked on purpose stays.
    for (const char* channel : { "main", "pr", "commit" }) CHECK(!agent_release::unasked(card(SHA_B, "1.1.0", "boreale-link", channel), c));
    for (const Verdict v : { Verdict::Unknown, Verdict::NoRelease, Verdict::UpToDate, Verdict::Incompatible }) {
        c.verdict = v;
        CHECK(!agent_release::unasked(card(SHA_B, "1.1.0"), c));
    }
}

// Another component than the agent: the probe has no contract, a module of the
// app's own has the app's numbers, on the card and in the copy it carries.
static void test_other_components()
{
    using agent_release::decide;
    Manifest r;
    r.version = "1.5.0";
    r.sha256 = SHA_A;
    const component::Component probe = component::probe(true);
    CHECK(decide(probe, {}, {}, r) == Verdict::Newer);   // it names no protocol, none is asked for
    CHECK(decide(probe, card(SHA_B, "1.5.0", "boreale-probe"), {}, r) == Verdict::UpToDate);
    CHECK(agent_release::file_url(probe, "1.5.0") ==
          "https://github.com/boreale-labs/boreale-probe/releases/download/v1.5.0/boreale-probe-switch2.nro");
    CHECK(agent_release::manifest_url(probe) == "https://github.com/boreale-labs/boreale-probe/releases/latest/download/boreale-probe.json");

    component::Component rescue = component::agent(2);
    rescue.source = "playguard";
    r.protocol = 2;
    CHECK(decide(rescue, card(SHA_B, "1.4.0", "playguard"), {}, r) == Verdict::Newer);
    CHECK(decide(rescue, card(SHA_B, "1.5.0", "playguard"), {}, r) == Verdict::UpToDate);
    CHECK(decide(rescue, card(SHA_B, "1.4.0", "playguard"), carried("1.5.0", "playguard"), r) == Verdict::UpToDate);
    r.protocol = 3;   // its proof in another format
    CHECK(decide(rescue, card(SHA_B, "1.4.0", "playguard"), {}, r) == Verdict::Incompatible);
}

static void test_files()
{
    Manifest r;
    r.version = "1.2.0";
    r.protocol = 1;
    r.sha256 = SHA_A;
    r.kit = "abc123";
    CHECK(component_install::version_txt(AGENT, r, "release") == std::string("version=1.2.0\ncommit=abc123\nsha256=") + SHA_A +
                                             "\nsource=boreale-link\nchannel=release\n");
    // When it was built, for the builds a version does not tell apart.
    CHECK(component_install::version_txt(AGENT, r, "main", "2026-12-22T09:00:31Z").ends_with("\nchannel=main\ndate=2026-12-22T09:00:31Z\n"));
    CHECK(agent_release::manifest_url(AGENT) == "https://github.com/boreale-labs/boreale-link/releases/latest/download/boreale-link.json");
    CHECK(agent_release::file_url(AGENT, "1.2.0") == "https://github.com/boreale-labs/boreale-link/releases/download/v1.2.0/boreale-link.nsp");
}

int main()
{
    test_parse();
    test_decide();
    test_unasked();
    test_other_components();
    test_files();
    return CHECK_DONE("agent_release: the manifest read, the decision, the files of a copy from a release");
}
