// The parent's decisions about other authors' apps, read back by the agent's
// own reader (boreale-link's bl_grants).
#include "action/linked_apps_logic.hpp"

#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include "bl_grants.h"
#include "check.h"
#include "temp_dir.hpp"
#include "util/paths.hpp"

using namespace linked_apps_logic;

namespace
{
std::string read(const std::string& path)
{
    std::ifstream      in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void write(const std::string& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

struct Agent
{
    std::unique_ptr<BlGrants> grants = std::make_unique<BlGrants>();
    explicit Agent(const std::string& path)
    {
        const std::string text = read(path);
        auto              tokens = std::make_unique<BlJTok[]>(BL_GRANTS_TOKENS);
        CHECK(bl_grants_parse(grants.get(), text.data(), text.size(), tokens.get(), BL_GRANTS_TOKENS) == BlGrantsRead_Ok);
    }
    const BlGrant* find(const char* module) const { return bl_grants_find(grants.get(), module); }
};
}   // namespace

int main()
{
    TempDir           dir("linked_apps");
    const std::string root = dir.path();
    const std::string boreale = root + "/config/boreale";
    const std::string grants = boreale + "/relay-grants.json", requests = boreale + "/relay-requests.json";
    std::string       why;

    // Nothing there.
    State s = load(root);
    CHECK(s.apps.empty() && s.waiting.empty() && !s.newer);
    CHECK(set_allowed(root, "asktime", false, &why) == Saved::Gone);
    CHECK(read(grants).empty());

    CHECK(paths::ensure_dir(boreale));
    write(requests, R"({"schema":1,"requests":[
        {"module":"later","name":"","identity":"unknown","first":20},
        {"module":"asktime","name":"Ask for Time","version":"0.5.0","identity":"hbl","program_id":"010000000000100D","first":10},
        {"module":"Bad Name","identity":"hbl"},
        {"module":"noid","identity":"me"}]})");
    s = load(root);
    CHECK(s.waiting.size() == 2);
    CHECK(s.waiting[0].module == "asktime" && s.waiting[0].name == "Ask for Time" && s.waiting[0].version == "0.5.0");
    CHECK(!s.waiting[0].again);
    CHECK(s.waiting[1].name == "later");
    const Request ask = s.waiting[0];

    CHECK(allow(root, ask, true, false, 1000, &why) == Saved::Ok);
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("asktime");
        CHECK(g && g->allowed && g->publish && !g->orders && bl_grant_has_program(g, "hbl"));
    }
    s = load(root);
    CHECK(s.waiting.size() == 1 && s.apps.size() == 1);
    CHECK(s.apps[0].allowed && s.apps[0].publish && !s.apps[0].orders && s.apps[0].name == "Ask for Time");

    CHECK(set_rights(root, "asktime", false, true, &why) == Saved::Ok);
    CHECK(set_allowed(root, "asktime", false, &why) == Saved::Ok);
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("asktime");
        // Withdrawn: the entry stays, with its identity.
        CHECK(g && !g->allowed && !g->publish && g->orders && bl_grant_has_program(g, "hbl"));
    }
    // A withdrawn app's requests are not asked again.
    CHECK(load(root).waiting.size() == 1);
    CHECK(set_allowed(root, "asktime", true, &why) == Saved::Ok);

    // Hello then Open: the same app under another identity.
    write(requests, R"({"schema":1,"requests":[{"module":"asktime","name":"Ask for Time","identity":"unknown","first":30}]})");
    s = load(root);
    CHECK(s.waiting.size() == 1 && s.waiting[0].again);
    CHECK(allow(root, s.waiting[0], true, true, 2000, &why) == Saved::Ok);
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("asktime");
        CHECK(g && bl_grant_has_program(g, "hbl") && bl_grant_has_program(g, "unknown"));
    }
    CHECK(load(root).waiting.empty());

    // Four identities at most: the oldest goes.
    for (int i = 1; i <= 3; i++) {
        Request r = ask;
        r.identity = "010000000000000" + std::to_string(i);
        CHECK(allow(root, r, true, true, 3000, &why) == Saved::Ok);
    }
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("asktime");
        CHECK(g && g->n_programs == BL_GRANT_PROGRAMS && !bl_grant_has_program(g, "hbl"));
    }

    // Refused at once: kept, with the identity to allow later.
    Request other = ask;
    other.module = "other";
    CHECK(refuse(root, other, &why) == Saved::Ok);
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("other");
        CHECK(g && !g->allowed && bl_grant_has_program(g, "hbl"));
    }

    // Allowed after that refusal: it gets both rights, not none.
    CHECK(set_allowed(root, "other", true, &why) == Saved::Ok);
    {
        const Agent    agent(grants);
        const BlGrant* g = agent.find("other");
        CHECK(g && g->allowed && g->publish && g->orders && bl_grant_has_program(g, "hbl"));
    }

    // Keys this version does not know are kept.
    write(grants, R"({"schema":1,"later":true,"apps":{"asktime":{"allowed":true,"color":"teal"},"draft":{"note":1}}})");
    CHECK(set_allowed(root, "asktime", false, &why) == Saved::Ok);
    CHECK(read(grants).find("\"later\":true") != std::string::npos);
    CHECK(read(grants).find("\"color\":\"teal\"") != std::string::npos);
    CHECK(load(root).apps.size() == 1);   // without `allowed` it is no decision

    // The agent reads 16: the seventeenth is not written.
    write(grants, "{\"schema\":1,\"apps\":{}}");
    for (int i = 0; i < BL_GRANTS_MAX; i++) {
        Request r = ask;
        r.module = "app" + std::to_string(i + 10);
        CHECK(allow(root, r, true, true, 1, &why) == Saved::Ok);
    }
    const std::string full = read(grants);
    Request           extra = ask;
    extra.module = "zzz";
    CHECK(allow(root, extra, true, true, 1, &why) == Saved::Full);
    CHECK(read(grants) == full);

    // A newer file is left alone.
    const std::string newer = R"({"schema":2,"apps":{"asktime":{"allowed":true}}})";
    write(grants, newer);
    CHECK(load(root).newer && load(root).apps.empty());
    CHECK(allow(root, ask, true, true, 1, &why) == Saved::Newer);
    CHECK(set_allowed(root, "asktime", false, &why) == Saved::Newer);
    CHECK(read(grants) == newer);

    // What the apps did: nothing is said without the agent's record.
    write(grants, R"({"schema":1,"apps":{"asktime":{"allowed":true},"quiet":{"allowed":true}}})");
    s = load(root);
    CHECK(!s.recorded && !s.apps[0].has_last);
    const std::string activity = boreale + "/relay-activity.json";
    write(activity, R"({"schema":2,"apps":[]})");
    CHECK(!load(root).recorded);
    write(activity, "cut{");
    CHECK(!load(root).recorded);
    write(activity, R"({"schema":1,"since":500,"later":1,"apps":[{"module":"asktime","last":900,"refused":0,"x":2}]})");
    s = load(root);
    CHECK(s.recorded && s.since == 500);
    CHECK(s.apps[0].module == "asktime" && s.apps[0].has_last && s.apps[0].last == 900);
    CHECK(s.apps[0].has_refused && s.apps[0].refused == 0);
    CHECK(s.apps[1].module == "quiet" && !s.apps[1].has_last && !s.apps[1].has_refused);

    // Its journal: the rotated file first, this app's lines only, newest first.
    CHECK(journal(root, "asktime").empty());
    write(boreale + "/agent.log.1", "09:00:00.000 I relay app=asktime refused: pending\n");
    write(boreale + "/agent.log",
          "10:00:00.000 I relay app=asktime opened: version 0.5.0, identity hbl, protocol 1\n"
          "10:00:01.000 D relay app=asktime publish: asktime/state, 3 B\n"
          "10:00:02.000 I relay app=asktimer closed: 9 published, 9 order(s)\n"
          "10:00:03.000 I link app=asktime closed: 9 published, 9 order(s)\n"
          "10:01:00.000 I relay app=asktime publish state, retained, 34 B: {\"a\":\"x B: y\"}\n"
          "10:01:01.000 I relay app=asktime publish state, 3 B, replaces one not sent, waits: offline: (not text) (after 4 repeat(s))\n"
          "10:01:02.000 I relay app=asktime publish state refused: queue-full\n"
          "10:01:03.000 I relay app=asktime publish refused: bad-topic\n"
          "10:02:00.000 I relay app=asktime order answer/set received, waiting for the app, 14 B: {\"minutes\":15}\n"
          "10:02:01.000 I relay app=asktime order answer/set dropped: no right to orders, 2 B: {}\n"
          "10:02:02.000 I relay app=asktime order answer/set taken by the app\n"
          "10:03:00.000 I relay app=asktime rights changed: publish yes, orders no, 0 not sent and 1 order(s) dropped\n"
          "10:03:01.000 I relay app=asktime backup held: asktime\n"
          "10:03:02.000 I relay app=asktime backup released: asktime, refused\n"
          "10:03:03.000 I relay app=asktime shutdown refused: not one of Boréale's\n"
          "10:05:00.000 I relay app=asktime closed: 4 published, 2 order(s), 1 not sent, 3 order(s) not taken\n"
          "--:--:--.--- I relay app=asktime ended: revoked, 1 published, 0 order(s)\n"
          "10:07:00.000 I relay app=asktime emptied: asktime/a, the app was revoked\n"
          "10:08:00.000 I relay app=asktime something new\n");
    std::vector<JournalEntry> events = journal(root, "asktime");
    REQUIRE(events.size() == 17);
    std::reverse(events.begin(), events.end());
    CHECK(events[0].kind == JournalEntry::Kind::Refused && events[0].reason == "pending" && events[0].time == "09:00");
    CHECK(events[1].kind == JournalEntry::Kind::Opened && events[1].version == "0.5.0" && events[1].time == "10:00");
    CHECK(events[2].kind == JournalEntry::Kind::Published && events[2].topic == "state" && !events[2].waiting);
    CHECK(events[2].content == "{\"a\":\"x B: y\"}");
    CHECK(events[3].waiting && events[3].content == "(not text)" && events[3].repeats == 4);
    CHECK(events[4].kind == JournalEntry::Kind::PublishRefused && events[4].topic == "state" && events[4].reason == "queue-full");
    CHECK(events[5].kind == JournalEntry::Kind::PublishRefused && events[5].topic.empty() && events[5].reason == "bad-topic");
    CHECK(events[6].kind == JournalEntry::Kind::OrderReceived && events[6].topic == "answer/set");
    CHECK(events[6].content == "{\"minutes\":15}");
    CHECK(events[7].kind == JournalEntry::Kind::OrderDropped && events[7].reason == "no right to orders" && events[7].content == "{}");
    CHECK(events[8].kind == JournalEntry::Kind::OrderTaken && events[8].topic == "answer/set");
    CHECK(events[9].kind == JournalEntry::Kind::Rights && events[9].publish && !events[9].orders && events[9].untaken == 1);
    CHECK(events[10].kind == JournalEntry::Kind::BackupHeld && events[11].kind == JournalEntry::Kind::BackupRefused);
    CHECK(events[12].kind == JournalEntry::Kind::ShutdownRefused);
    CHECK(events[13].kind == JournalEntry::Kind::Closed && events[13].published == 4 && events[13].taken == 2);
    CHECK(events[13].unsent == 1 && events[13].untaken == 3);
    CHECK(events[14].kind == JournalEntry::Kind::Ended && events[14].reason == "revoked" && events[14].time.empty());
    CHECK(events[15].kind == JournalEntry::Kind::Emptied && events[15].topic == "asktime/a");
    CHECK(events[16].kind == JournalEntry::Kind::Other && events[16].content == "something new");
    CHECK(journal(root, "asktime", 2).size() == 2);

    return CHECK_DONE("linked_apps_logic: ok");
}
