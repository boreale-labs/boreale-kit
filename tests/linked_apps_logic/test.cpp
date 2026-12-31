// The parent's decisions about other authors' apps, read back by the agent's
// own reader (boreale-link's bl_grants).
#include "action/linked_apps_logic.hpp"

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

    return CHECK_DONE("linked_apps_logic: ok");
}
