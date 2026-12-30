// Host tests for source/util/sysmodule.cpp on fake SD cards: what the app
// carries (a bundle with its version.txt, a damaged one), the state on the
// card (installed by hand, at boot, a backup pending), what the screen
// offers, a first install (boot2.flag, toolbox.json, version.txt), an update
// keeping the previous module until confirmed or put back, whose version a
// module has (`source=`) and which channel it follows (`channel=`), the version
// kept after an update, the build left for another, what an app from before those lines leaves, the boot
// switch, removing a module with everything in its folder, and the update's plan.
#include "check.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "app_id.h"
#include "util/sysmodule.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"
#include "util/title_id.hpp"

using namespace sysmodule;

// Why a call failed; "" when it did not.
template <class T> static std::string error_of(const std::expected<T, std::string>& r) { return r ? "" : r.error(); }

static std::string g_base;
static int g_n = 0;

// Two modules as an app describes them: one acting once at boot, one staying running.
static const Module RESCUE = { "rescue", 0x4200000000505247ULL, false, "Test rescue" };
static const Module AGENT = { "agent", AGENT_TID, true, "Test agent" };

static std::string fresh(const char* what)
{
    std::string root = g_base + "/" + what + std::to_string(g_n++);
    CHECK(paths::ensure_dir(root));
    return root;
}

static void put(const std::string& path, const std::string& content)
{
    CHECK(paths::atomic_write(path, content));
}

static bool is_dir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static std::string read(const std::string& path)
{
    std::string text;
    CHECK(paths::read_file(path, text));
    return text;
}

static std::string sha(const std::string& bytes)
{
    Sha256 h;
    h.update(bytes);
    return h.hex();
}

// A bundle as cmake/bundle_sysmodules.cmake writes it.
static std::string bundle(const std::string& content, const std::string& version, bool damaged = false)
{
    const std::string dir = fresh("romfs");
    put(dir + "/rescue/exefs.nsp", content);
    put(dir + "/rescue/version.txt",
        "version=" + version + "\r\ncommit=abc1234\nsha256=" + sha(damaged ? content + "x" : content) + "\n");
    return dir;
}

static void test_table()
{
    CHECK(RESCUE.tid == 0x4200000000505247ULL && !RESCUE.resident && AGENT_TID == 0x4200000000504741ULL);
    CHECK(AGENT.resident && std::string(AGENT.name) == "agent");
    CHECK(title_id::text(0x4200000000505247ULL) == "4200000000505247");
    CHECK(dir("/", RESCUE) == "/atmosphere/contents/4200000000505247");
    CHECK(dir("sd", RESCUE) == "sd/atmosphere/contents/4200000000505247");
    const std::string tb = toolbox_json(RESCUE);
    CHECK(tb.find("\"tid\": \"4200000000505247\"") != std::string::npos);
    CHECK(tb.find("\"requires_reboot\": true") != std::string::npos);
    CHECK(toolbox_json(AGENT).find("\"requires_reboot\": false") != std::string::npos);
}

static void test_bundle_and_state()
{
    const Module& m = RESCUE;
    const Bundle none = bundled(fresh("empty"), m);
    CHECK(!none.present);
    const Bundle b = bundled(bundle("NSP0 v1", "1.1.0"), m);
    CHECK(b.present && b.version == "1.1.0" && b.commit == "abc1234" && b.sha256 == sha("NSP0 v1"));

    const std::string sd = fresh("sd");
    State s = state(sd, m);
    CHECK(!s.installed && !s.at_boot && !s.backup && s.sha256.empty());
    CHECK(offer(s, b) == Offer::Install);
    CHECK(offer(s, none) == Offer::None);

    // Installed by hand from the release zip: no version.txt.
    put(dir(sd, m) + "/exefs.nsp", "NSP0 v0");
    put(dir(sd, m) + "/flags/boot2.flag", "");
    s = state(sd, m);
    CHECK(s.installed && s.at_boot && s.version.empty() && s.sha256 == sha("NSP0 v0"));
    CHECK(offer(s, b) == Offer::Update);
    CHECK(offer(s, none) == Offer::None);
    // A version.txt about another file says nothing.
    put(dir(sd, m) + "/version.txt", "version=9.9.9\nsha256=" + sha("other") + "\n");
    CHECK(state(sd, m).version.empty());
}

static void test_install_update_rollback()
{
    const Module& m = RESCUE;
    const std::string sd = fresh("sd");
    const Bundle v1 = bundled(bundle("NSP0 v1", "1.1.0"), m);

    // First install: in place, at boot, toolbox.json, version.txt.
    CHECK(install(sd, m, v1, false));
    State s = state(sd, m);
    CHECK(s.installed && s.at_boot && !s.backup && s.sha256 == v1.sha256 && s.version == "1.1.0");
    CHECK(read(dir(sd, m) + "/toolbox.json") == toolbox_json(m));
    CHECK(offer(s, v1) == Offer::None);
    CHECK(!paths::file_exists(dir(sd, m) + "/exefs.nsp.new"));

    // The boot choice survives an update.
    CHECK(set_at_boot(sd, m, false));
    CHECK(!state(sd, m).at_boot);
    CHECK(set_at_boot(sd, m, false));   // already off
    const Bundle v2 = bundled(bundle("NSP0 v2", "1.2.0"), m);
    CHECK(offer(state(sd, m), v2) == Offer::Update);
    CHECK(install(sd, m, v2, true));
    s = state(sd, m);
    CHECK(s.sha256 == v2.sha256 && s.version == "1.2.0" && s.backup && !s.at_boot);
    CHECK(read(dir(sd, m) + "/exefs.nsp.bak") == "NSP0 v1");

    // The new one did not start: the previous one goes back.
    CHECK(rollback(sd, m));
    s = state(sd, m);
    CHECK(s.sha256 == v1.sha256 && !s.backup && s.version == "1.1.0");   // and what it is, with it
    CHECK(!paths::file_exists(dir(sd, m) + "/version.txt.bak"));
    CHECK(!error_of(rollback(sd, m)).empty());   // nothing left to put back

    // Updated again, and confirmed: the backup goes.
    CHECK(install(sd, m, v2, true));
    confirm(sd, m);
    s = state(sd, m);
    CHECK(s.sha256 == v2.sha256 && !s.backup);

    // version.txt cannot be written (a folder with a file in its place): the
    // module is in place all the same, and the failure said.
    const std::string version = dir(sd, m) + "/version.txt";
    std::remove(version.c_str());
    CHECK(paths::ensure_dir(version + "/in_the_way"));
    const auto kept = install(sd, m, v1, false);
    CHECK(kept && kept->warning.contains("version.txt"));
    s = state(sd, m);
    CHECK(s.sha256 == v1.sha256 && s.version.empty());
    CHECK(std::system(("rm -rf '" + version + "'").c_str()) == 0);
    const auto back = install(sd, m, v2, false);
    CHECK(back && back->warning.empty());   // v2 back, as below expects

    // A damaged bundle installs nothing and keeps what is there.
    const Bundle bad = bundled(bundle("NSP0 v3", "1.3.0", true), m);
    CHECK(bad.present);
    CHECK(error_of(install(sd, m, bad, false)).contains("damaged"));
    CHECK(state(sd, m).sha256 == v2.sha256);
    const Bundle absent;
    CHECK(!install(sd, m, absent, false));

    // Removed with everything in its folder.
    put(dir(sd, m) + "/LICENSE.txt", "GPL");
    CHECK(set_at_boot(sd, m, true));
    CHECK(uninstall(sd, m));
    CHECK(!is_dir(dir(sd, m)) && !state(sd, m).installed);
    CHECK(uninstall(sd, m));   // already gone
}

// A copy of the agent whose version.txt says `lines` after its SHA-256.
static Bundle agent_copy(const std::string& content, const std::string& version, const std::string& lines = "")
{
    const std::string dir = fresh("copy");
    put(dir + "/agent/exefs.nsp", content);
    put(dir + "/agent/version.txt", "version=" + version + "\ncommit=abc1234\nsha256=" + sha(content) + "\n" + lines);
    return bundled(dir, AGENT);
}

static const char* const RELEASE = "source=boreale-link\nchannel=release\n";

// A card with `b` installed as this version of the kit does it.
static std::string card_with(const Bundle& b)
{
    const std::string sd = fresh("sd");
    CHECK(install(sd, AGENT, b, false));
    return sd;
}

// The same, as PlayGuard 1.4.0 and 1.5.0 do it: no source, no channel.
static std::string card_from_before(const std::string& content, const std::string& version)
{
    const std::string sd = fresh("sd");
    put(dir(sd, AGENT) + "/exefs.nsp", content);
    put(dir(sd, AGENT) + "/version.txt", "version=" + version + "\ncommit=abc1234\nsha256=" + sha(content) + "\n");
    return sd;
}

static void test_source_and_channel()
{
    // A copy that says nothing was built by the app that carries it.
    const Bundle own = agent_copy("own", "1.4.0");
    CHECK(own.source == APP_ID && own.channel == "release");
    const Bundle release = agent_copy("rel", "0.4.0", RELEASE);
    CHECK(release.source == AGENT_SOURCE && release.channel == "release");

    // Installed, the card says the same.
    State s = state(card_with(own), AGENT);
    CHECK(s.version == "1.4.0" && s.source == APP_ID && s.channel == "release");
    s = state(card_with(agent_copy("main", "0.4.0-main", "source=boreale-link\nchannel=main\n")), AGENT);
    CHECK(s.source == AGENT_SOURCE && s.channel == "main");

    // From before: its version is known, not whose it is.
    s = state(card_from_before("old", "1.4.0"), AGENT);
    CHECK(s.version == "1.4.0" && s.source.empty() && s.channel.empty());

    // Another file put there by hand since: nothing said of the old one is kept.
    const std::string sd = card_with(release);
    put(dir(sd, AGENT) + "/exefs.nsp", "by hand");
    s = state(sd, AGENT);
    CHECK(s.version.empty() && s.source.empty() && s.channel.empty());
}

static Bundle main_copy(const std::string& content, const std::string& version, const std::string& date)
{
    return agent_copy(content, version, "source=boreale-link\nchannel=main\n" + (date.empty() ? "" : "date=" + date + "\n"));
}

// Builds of main: their version is the last release's, so it does not tell two of them apart.
static void test_offer_main()
{
    const Bundle older = main_copy("m1", "0.3.0", "2026-12-21T23:59:59Z"), newer = main_copy("m2", "0.3.0", "2026-12-22T09:00:31Z");
    // The date is kept on the card, and with the version kept beside it.
    const std::string sd = card_with(older);
    CHECK(state(sd, AGENT).date == "2026-12-21T23:59:59Z");
    CHECK(offer(state(sd, AGENT), newer) == Offer::Update && unasked(state(sd, AGENT), newer));
    CHECK(install(sd, AGENT, newer, false));
    CHECK(state(sd, AGENT).date == newer.date && previous(sd, AGENT).date == older.date);
    // Never the other way round, nor another build of the same commit.
    CHECK(offer(state(sd, AGENT), older) == Offer::None);
    CHECK(offer(state(sd, AGENT), main_copy("m2 again", "0.3.0", newer.date)) == Offer::None);
    // Left for the one before it: still offered, said by nobody.
    CHECK(install(sd, AGENT, previous(sd, AGENT), false));
    CHECK(offer(state(sd, AGENT), newer) == Offer::Update && !unasked(state(sd, AGENT), newer));

    // Nothing says which came first: the one there stays.
    for (const char* date : { "", "yesterday", "2026-12-21", "2026-12-21T23:59:59+02:00", "2026-13-41T00:00:00Z" }) {
        CHECK(offer(state(card_with(main_copy("m1", "0.3.0", date)), AGENT), newer) == Offer::None);
        CHECK(offer(state(card_with(older), AGENT), main_copy("m2", "0.3.0", date)) == Offer::None);
    }

    // Against a release: main comes after the one it names, and before the next, whatever the dates.
    const Bundle r3 = agent_copy("r3", "0.3.0", RELEASE), r4 = agent_copy("r4", "0.4.0", RELEASE);
    CHECK(offer(state(card_with(older), AGENT), r4) == Offer::Update);
    CHECK(offer(state(card_with(older), AGENT), r3) == Offer::None);
    CHECK(offer(state(card_with(r4), AGENT), newer) == Offer::None);
    Bundle after = main_copy("m3", "0.3.0", "");
    after.commit = "9c20e4d0123456789abcdef0123456789abcdef0";
    CHECK(offer(state(card_with(r3), AGENT), after) == Offer::Update);
    after.commit = r3.commit + "0123456789";   // that release's own commit
    CHECK(offer(state(card_with(r3), AGENT), after) == Offer::None);
    // Two of main on both sides of a release need no date.
    CHECK(offer(state(card_with(main_copy("m1", "0.3.0", "")), AGENT), main_copy("m4", "0.4.0", "")) == Offer::Update);
    CHECK(offer(state(card_with(main_copy("m4", "0.4.0", older.date)), AGENT), newer) == Offer::None);
    // Another source's numbers do not compare.
    CHECK(offer(state(card_with(older), AGENT), agent_copy("own", "9.0.0")) == Offer::None);
    CHECK(offer(state(card_with(agent_copy("own", "9.0.0", "channel=main\n")), AGENT), newer) == Offer::None);
}

static void test_offer_by_version()
{
    const Bundle r4 = agent_copy("r4", "0.4.0", RELEASE), r5 = agent_copy("r5", "0.5.0", RELEASE);
    // The releases' numbers: only a newer one is an update.
    CHECK(offer(state(card_with(r4), AGENT), r5) == Offer::Update);
    CHECK(offer(state(card_with(r5), AGENT), r4) == Offer::None);
    CHECK(offer(state(card_with(r4), AGENT), agent_copy("r4 again", "0.4.0", RELEASE)) == Offer::None);

    // The app's own build, whatever its number, never takes a release's place.
    const Bundle own = agent_copy("own", "1.4.0");
    CHECK(offer(state(card_with(r4), AGENT), own) == Offer::None);
    // The other way, the releases' numbers take over.
    CHECK(offer(state(card_with(own), AGENT), r4) == Offer::Update);

    // Two apps that each build their own do not send it back and forth.
    const Bundle other = agent_copy("other", "0.0.0", "source=otherapp\n");
    CHECK(offer(state(card_with(other), AGENT), own) == Offer::None);
    CHECK(offer(state(card_with(own), AGENT), other) == Offer::None);

    // The same app: a newer version, or another build of the same one, but not an older one.
    CHECK(offer(state(card_with(own), AGENT), agent_copy("own 2", "1.5.0")) == Offer::Update);
    CHECK(offer(state(card_with(own), AGENT), agent_copy("own rebuilt", "1.4.0")) == Offer::Update);
    CHECK(offer(state(card_with(own), AGENT), agent_copy("own 0", "1.3.0")) == Offer::None);

    // From before, or by hand: not compared, offered once; then the card says whose it is.
    const std::string before = card_from_before("old", "9.9.9");
    CHECK(offer(state(before, AGENT), r4) == Offer::Update && offer(state(before, AGENT), own) == Offer::Update);
    CHECK(install(before, AGENT, r4, false));
    CHECK(offer(state(before, AGENT), r4) == Offer::None && offer(state(before, AGENT), own) == Offer::None);

    // A build of a pull request or of a commit found by hand keeps its place, against any copy.
    for (const char* channel : { "pr", "commit" }) {
        const Bundle dev = agent_copy(channel, "0.3.0", "source=boreale-link\nchannel=" + std::string(channel) + "\n");
        CHECK(offer(state(card_with(dev), AGENT), main_copy("later", "0.3.0", "2026-12-22T09:00:31Z")) == Offer::None);
        CHECK(offer(state(card_with(dev), AGENT), r5) == Offer::None);
        CHECK(offer(state(card_with(dev), AGENT), own) == Offer::None);
    }
}

static void test_previous_kept()
{
    const Bundle v1 = agent_copy("v1", "0.4.0", RELEASE), v2 = agent_copy("v2", "0.5.0", RELEASE);
    const std::string sd = card_with(v1), d = dir(sd, AGENT);
    CHECK(!previous(sd, AGENT).present);   // a first install replaces nothing

    // Not until the new one is known to work.
    CHECK(install(sd, AGENT, v2, true));
    CHECK(!previous(sd, AGENT).present && state(sd, AGENT).backup);
    confirm(sd, AGENT);
    CHECK(!state(sd, AGENT).backup && !paths::file_exists(d + "/version.txt.bak"));
    CHECK(read(d + "/exefs.nsp.previous") == "v1");
    Bundle p = previous(sd, AGENT);
    CHECK(p.present && p.sha256 == v1.sha256 && p.version == "0.4.0" && p.source == AGENT_SOURCE && p.channel == "release");

    // The same build installed again does not push it out.
    CHECK(install(sd, AGENT, v2, true));
    confirm(sd, AGENT);
    CHECK(previous(sd, AGENT).sha256 == v1.sha256 && !state(sd, AGENT).backup);

    // An update that is put back leaves it alone.
    CHECK(install(sd, AGENT, agent_copy("v3", "0.6.0", RELEASE), true));
    CHECK(rollback(sd, AGENT));
    CHECK(state(sd, AGENT).version == "0.5.0" && previous(sd, AGENT).sha256 == v1.sha256);

    // Put back on purpose, as any copy is installed: the two change places.
    CHECK(install(sd, AGENT, p, true));
    confirm(sd, AGENT);
    const State s = state(sd, AGENT);
    CHECK(s.sha256 == v1.sha256 && s.version == "0.4.0" && s.source == AGENT_SOURCE && s.channel == "release");
    CHECK(previous(sd, AGENT).sha256 == v2.sha256 && previous(sd, AGENT).version == "0.5.0");

    // One nothing is known of (by hand) is kept too, and still unknown once back.
    const std::string hand = fresh("sd");
    put(dir(hand, AGENT) + "/exefs.nsp", "by hand");
    CHECK(install(hand, AGENT, v1, false));
    p = previous(hand, AGENT);
    CHECK(p.present && p.sha256 == sha("by hand") && p.version.empty() && p.source.empty());
    CHECK(install(hand, AGENT, p, false));
    CHECK(state(hand, AGENT).sha256 == sha("by hand") && state(hand, AGENT).source.empty());

    // Removing the module removes it.
    CHECK(uninstall(sd, AGENT));
    CHECK(!is_dir(d) && !previous(sd, AGENT).present);
}

// The build left for the one in place: gone back from on purpose, or one that did
// not start. It is not proposed again unasked; a screen still offers it.
static void test_left_build()
{
    const Bundle v1 = agent_copy("v1", "0.4.0", RELEASE), v2 = agent_copy("v2", "0.5.0", RELEASE), v3 = agent_copy("v3", "0.6.0", RELEASE);
    const std::string sd = card_with(v1);
    CHECK(unasked(state(sd, AGENT), v2) && !unasked(state(sd, AGENT), v1) && unasked(State{}, v1));

    CHECK(install(sd, AGENT, v2, false));
    CHECK(state(sd, AGENT).left.empty());
    CHECK(install(sd, AGENT, previous(sd, AGENT), false));
    State s = state(sd, AGENT);
    CHECK(s.version == "0.4.0" && s.commit == v1.commit && s.left == v2.sha256);
    CHECK(offer(s, v2) == Offer::Update && !unasked(s, v2));
    CHECK(unasked(s, v3));   // the version after it

    // The other way round, then a version picked: nothing is left any more.
    CHECK(install(sd, AGENT, previous(sd, AGENT), false));
    CHECK(state(sd, AGENT).left == v1.sha256 && state(sd, AGENT).version == "0.5.0");
    CHECK(install(sd, AGENT, v3, true));
    CHECK(state(sd, AGENT).left.empty());

    // It did not answer: put back, and noted with what the one back is.
    CHECK(rollback(sd, AGENT));
    s = state(sd, AGENT);
    CHECK(s.version == "0.5.0" && s.source == AGENT_SOURCE && s.channel == "release" && s.left == v3.sha256);
    CHECK(offer(s, v3) == Offer::Update && !unasked(s, v3));

    // Over a module nothing is known of: still unknown, the failure noted.
    const std::string hand = fresh("sd");
    put(dir(hand, AGENT) + "/exefs.nsp", "by hand");
    CHECK(install(hand, AGENT, v1, true) && rollback(hand, AGENT));
    s = state(hand, AGENT);
    CHECK(s.version.empty() && s.source.empty() && s.left == v1.sha256 && !unasked(s, v1) && unasked(s, v2));
}

// An app from before the new lines updates a card where this kit kept a version:
// it writes its own exefs.nsp and version.txt and knows nothing of the rest.
static void test_older_app_on_the_same_card()
{
    const Bundle v1 = agent_copy("v1", "0.4.0", RELEASE), v2 = agent_copy("v2", "0.5.0", RELEASE);
    const std::string sd = card_with(v1), d = dir(sd, AGENT);
    CHECK(install(sd, AGENT, v2, false));
    put(d + "/exefs.nsp", "app 1.5.0's");
    put(d + "/version.txt", "version=1.5.0\ncommit=abc1234\nsha256=" + sha("app 1.5.0's") + "\n");
    CHECK(state(sd, AGENT).source.empty() && offer(state(sd, AGENT), v2) == Offer::Update);
    CHECK(previous(sd, AGENT).sha256 == v1.sha256);
    CHECK(install(sd, AGENT, v2, false));
    CHECK(previous(sd, AGENT).sha256 == sha("app 1.5.0's") && previous(sd, AGENT).version == "1.5.0");
}

// Runs the update plan with the steps that fail, and returns the steps taken.
static std::vector<Step> plan(bool running, std::vector<Step> failing)
{
    std::vector<Step> out;
    Step s = first_step(running);
    for (int guard = 0; guard < 20; guard++) {
        out.push_back(s);
        if (step_final(s)) return out;
        bool ok = true;
        for (Step f : failing) ok &= f != s;
        s = next_step(s, ok, running);
    }
    CHECK(!"the update plan does not end");
    return out;
}

static void test_update_plan()
{
    using S = Step;
    // Running: stopped cleanly, swapped, started, answering, confirmed.
    CHECK(plan(true, {}) == std::vector<S>({ S::Shutdown, S::Stop, S::Swap, S::Start, S::Check, S::Confirm, S::Done }));
    // Not running: no stop; started and checked all the same.
    CHECK(plan(false, {}) == std::vector<S>({ S::Swap, S::Start, S::Check, S::Confirm, S::Done }));
    // A clean stop refused: stopped anyway.
    CHECK(plan(true, { S::Shutdown }).back() == S::Done);
    // Cannot be stopped: nothing changed.
    CHECK(plan(true, { S::Stop }) == std::vector<S>({ S::Shutdown, S::Stop, S::Failed }));
    // The swap failed (the previous one still in place): started again.
    CHECK(plan(true, { S::Swap }) == std::vector<S>({ S::Shutdown, S::Stop, S::Swap, S::Restart, S::RolledBack }));
    CHECK(plan(false, { S::Swap }) == std::vector<S>({ S::Swap, S::Failed }));
    // The new one does not answer: stopped, the previous one back and started.
    CHECK(plan(true, { S::Check }) == std::vector<S>({ S::Shutdown, S::Stop, S::Swap, S::Start, S::Check, S::StopNew,
                                                        S::Restore, S::Restart, S::RolledBack }));
    CHECK(plan(true, { S::Start }) == std::vector<S>({ S::Shutdown, S::Stop, S::Swap, S::Start, S::StopNew, S::Restore,
                                                        S::Restart, S::RolledBack }));
    // Not running before: put back, left stopped.
    CHECK(plan(false, { S::Check }) == std::vector<S>({ S::Swap, S::Start, S::Check, S::StopNew, S::Restore, S::RolledBack }));
    // Nothing to put back, or the previous one does not start again.
    CHECK(plan(true, { S::Check, S::Restore }).back() == S::Failed);
    CHECK(plan(true, { S::Check, S::Restart }).back() == S::Failed);
    // StopNew going wrong changes nothing: the files are put back anyway.
    CHECK(plan(true, { S::Check, S::StopNew }).back() == S::RolledBack);
    CHECK(std::string(step_name(S::RolledBack)) == "rolled_back" && step_final(S::Failed) && !step_final(S::Check));
}

// A module numbered on its own: its number names it, whatever its bytes, and it
// takes over from the app's numbers it followed before.
static void test_own_number()
{
    sysmodule::Bundle carried;
    carried.present = true;
    carried.version = "2.0.0";
    carried.sha256 = std::string(64, 'b');
    carried.source = "app-rescue";
    carried.channel = sysmodule::CHANNEL_RELEASE;
    carried.takes_over = "app";
    carried.protocol = 2;
    sysmodule::State there;
    there.installed = true;
    there.sha256 = std::string(64, 'a');
    there.source = "app";
    there.version = "9.0.0";   // the app's number: not compared with the module's
    CHECK(sysmodule::offer(there, carried) == sysmodule::Offer::Update);
    there.source = "app-rescue";
    there.version = "2.0.0";   // rebuilt since, same module
    CHECK(sysmodule::offer(there, carried) == sysmodule::Offer::None);
    there.version = "1.9.0";
    CHECK(sysmodule::offer(there, carried) == sysmodule::Offer::Update);
    there.version = "2.1.0";
    CHECK(sysmodule::offer(there, carried) == sysmodule::Offer::None);
    // An app that only knows its own numbers leaves the module's alone.
    sysmodule::Bundle old = carried;
    old.source = "app";
    old.takes_over.clear();
    CHECK(sysmodule::offer(there, old) == sysmodule::Offer::None);
    const std::string text = sysmodule::version_txt(carried);
    CHECK(text.find("protocol=2\n") != std::string::npos);
    CHECK(text.find("takes_over=app\n") != std::string::npos);
}

int main()
{
    test_own_number();
    char base[] = "/tmp/kit_sysmodule_XXXXXX";
    REQUIRE(mkdtemp(base) != nullptr);
    g_base = base;

    test_table();
    test_bundle_and_state();
    test_install_update_rollback();
    test_source_and_channel();
    test_offer_by_version();
    test_offer_main();
    test_previous_kept();
    test_left_build();
    test_older_app_on_the_same_card();
    test_update_plan();

    const std::string cleanup = std::string("rm -rf '") + base + "'";
    CHECK(std::system(cleanup.c_str()) == 0);
    return CHECK_DONE("sysmodule table, bundle, state, source and channel, offer, install, update, version kept, rollback, removal and update plan assertions passed");
}
