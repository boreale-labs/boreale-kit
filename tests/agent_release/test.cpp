// Host tests for util/agent_release: the manifest of boreale-link's release (a
// newer schema or a missing field is refused, a field it does not know is
// ignored), the decision, and the version.txt of a copy taken from a release.
#include "check.h"

#include <string>

#include "util/agent_release.hpp"

using agent_release::Manifest;
using agent_release::Verdict;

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
    CHECK(agent_release::parse_manifest(doc("1.2.0", "1", SHA_A), &m));
    CHECK(m.version == "1.2.0" && m.protocol == 1 && m.sha256 == SHA_A && m.kit == "abc123");

    // No schema is schema 1; a field this version does not know changes nothing.
    CHECK(agent_release::parse_manifest(doc("1.2.0", "1", SHA_A, ", \"future\": [1, 2]", ""), &m));
    CHECK(agent_release::parse_manifest(doc("1.2.0", "1", SHA_A, ", \"future\": {\"a\": 1}"), &m));

    // A newer schema is read as absent, without a crash.
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "1", SHA_A, "", "\"schema\": 2, "), &m));

    // A required field missing or malformed.
    CHECK(!agent_release::parse_manifest("", &m));
    CHECK(!agent_release::parse_manifest("[]", &m));
    CHECK(!agent_release::parse_manifest("{\"schema\": 1}", &m));
    CHECK(!agent_release::parse_manifest(doc("one", "1", SHA_A), &m));
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "0", SHA_A), &m));
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "\"1\"", SHA_A), &m));
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "1", "abcd"), &m));
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "1", std::string(64, 'G')), &m));
    CHECK(!agent_release::parse_manifest(doc("1.2.0", "1", std::string(64, 'A')), &m));   // upper case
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
    CHECK(decide(1, none, nothing, r) == Verdict::Newer);
    // Newer than what is on the card.
    CHECK(decide(1, card(SHA_B, "1.1.0"), nothing, r) == Verdict::Newer);
    // The same build on the card, whatever its version file says.
    CHECK(decide(1, card(SHA_A, "", "", ""), nothing, r) == Verdict::UpToDate);
    CHECK(decide(1, card(SHA_A, "0.0.1"), carried("0.0.1"), r) == Verdict::UpToDate);
    // As new as the card's, or older.
    CHECK(decide(1, card(SHA_B, "1.2.0"), nothing, r) == Verdict::UpToDate);
    CHECK(decide(1, card(SHA_B, "1.3.0"), nothing, r) == Verdict::UpToDate);
    // As new as the copy this build carries: the carried one is offered by the update already.
    CHECK(decide(1, card(SHA_B, "1.0.0"), carried("1.2.0"), r) == Verdict::UpToDate);
    CHECK(decide(1, none, carried("1.2.0"), r) == Verdict::UpToDate);
    CHECK(decide(1, none, carried("1.1.0"), r) == Verdict::Newer);

    // An app's version is not the agent's: 1.4.0 from before (no source), an app's
    // own build on the card or carried, all above the release's number.
    r.version = "0.3.0";
    CHECK(decide(1, card(SHA_B, "1.4.0", "", ""), nothing, r) == Verdict::Newer);
    CHECK(decide(1, card(SHA_B, "1.4.0", "playguard"), carried("1.4.0", "playguard"), r) == Verdict::Newer);
    CHECK(decide(1, none, carried("1.4.0", "playguard"), r) == Verdict::Newer);
    // Once the release is in place, that is settled.
    CHECK(decide(1, card(SHA_A, "0.3.0"), carried("1.4.0", "playguard"), r) == Verdict::UpToDate);
    // A build of main asked for the releases: that is the way back to them,
    // the carried copy being no longer offered over it.
    CHECK(decide(1, card(SHA_B, "0.4.0-main", sysmodule::AGENT_SOURCE, "main"), nothing, r) == Verdict::Newer);
    CHECK(decide(1, card(SHA_B, "0.4.0-main", sysmodule::AGENT_SOURCE, "main"), carried("0.3.0"), r) == Verdict::Newer);
    r.version = "1.2.0";

    // Another protocol than this build's: newer, but not for it.
    r.protocol = 2;
    CHECK(decide(1, card(SHA_B, "1.1.0"), nothing, r) == Verdict::Incompatible);
    CHECK(decide(1, card(SHA_B, "1.4.0", "", ""), nothing, r) == Verdict::Incompatible);
    // …and a release that is not newer is up to date whatever it speaks.
    CHECK(decide(1, card(SHA_B, "1.2.0"), nothing, r) == Verdict::UpToDate);
}

static void test_files()
{
    Manifest r;
    r.version = "1.2.0";
    r.protocol = 1;
    r.sha256 = SHA_A;
    r.kit = "abc123";
    CHECK(agent_release::version_txt(r) == std::string("version=1.2.0\ncommit=abc123\nsha256=") + SHA_A +
                                             "\nsource=boreale-link\nchannel=release\n");
    CHECK(agent_release::manifest_url() == "https://github.com/boreale-labs/boreale-link/releases/latest/download/boreale-link.json");
    CHECK(agent_release::nsp_url("1.2.0") == "https://github.com/boreale-labs/boreale-link/releases/download/v1.2.0/boreale-link.nsp");
}

int main()
{
    test_parse();
    test_decide();
    test_files();
    CHECK_DONE("agent_release: the manifest read, the decision, the files of a copy from a release");
}
