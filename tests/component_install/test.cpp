// Host tests for a component's way from GitHub to a fake SD card, with the
// console's path (no simulated folder) against a fake network that answers by
// address: the agent, the probe for each console and a module that acts at boot
// (an app's own sheet), from a release, from main and from a pull request; then
// each way it can fail (no network, cut short, another size, another digest,
// another file in the zip, no manifest, a manifest about something else, another
// contract, another repository, a fork, builds that are not open), where nothing
// may be staged and the copy already there must stay. Also the list of a
// component's builds (dev_builds::fetch, find) from its own repository and
// workflow, and the latest release without an account (agent_release).
#include "check.h"
#include "fs.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/time.h>

#include "kit_app.hpp"
#include "util/agent_release.hpp"
#include "util/component_install.hpp"
#include "util/dev_builds.hpp"
#include "util/github_auth.hpp"
#include "util/http.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"
#include "util/zip_write.hpp"

using component::Component;
using dev_builds::Build;
using dev_builds::Kind;

namespace app
{
const char* repo_url() { return "https://github.com/o/r"; }
}   // namespace app

// The network: what each address answers; anything else is a 404.
static std::map<std::string, std::string> s_web;
static std::vector<std::string>           s_asked;
static std::string                        s_down;   // every request fails with this
static std::mutex                         s_lock;   // the list's requests run on threads

namespace http
{
static Result<std::string> answer(const std::string& url)
{
    const std::lock_guard<std::mutex> hold(s_lock);
    s_asked.push_back(url);
    if (!s_down.empty()) return std::unexpected(Failure{ s_down, 0 });
    const auto it = s_web.find(url);
    if (it == s_web.end()) return std::unexpected(Failure{ "HTTP 404", 404 });
    return it->second;
}

Result<Reply> get(const std::string& url, size_t max, long, const Headers&)
{
    const auto body = answer(url);
    if (!body) return std::unexpected(body.error());
    if (body->size() > max) return std::unexpected(Failure{ "too large" });
    return Reply{ *body, 200, "" };
}

Result<std::string> redirect(const std::string& url, const Headers&)
{
    if (!s_down.empty()) return std::unexpected(Failure{ s_down });
    return "https://signed.example/" + url;
}

Result<void> download(const std::string& url, const std::string& path, size_t, long, std::function<void(uint64_t, uint64_t)>, uint64_t,
                      const std::atomic<bool>*)
{
    const std::string signed_link = "https://signed.example/";
    const auto        body = answer(url.starts_with(signed_link) ? url.substr(signed_link.size()) : url);
    if (!body) return std::unexpected(body.error());
    fs::write(path, *body);
    return {};
}
}   // namespace http

static std::string sha(const std::string& s)
{
    Sha256 h;
    h.update(s);
    return h.hex();
}

static const std::string COMMIT = std::string("1f0a059") + std::string(33, 'd');

// A module of the app's own that acts at boot, its test builds open.
static Component rescue()
{
    Component c;
    c.id = "rescue";
    c.repo = "o/app";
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
    c.test_builds = true;
    c.at_boot = true;
    return c;
}

static std::vector<Component> all()
{
    return { component::agent(1), component::probe(false), component::probe(true), rescue() };
}

static std::string content_for(const Component& c, const std::string& what)
{
    std::string s = what + std::string(600, 'x');
    if (c.format == component::Format::Nsp) s.replace(0, 4, "PFS0");
    else s.replace(0x10, 4, "NRO0");
    return s;
}

// The parts of a published build, each of which a test may change.
struct Made
{
    std::string name, version = "0.3.0", commit = COMMIT, platform, file, content;
    int         protocol = 0;
    std::string manifest_text;   // instead of the one made of the rest
    bool        with_manifest = true, with_file = true;

    std::string manifest() const
    {
        if (!manifest_text.empty()) return manifest_text;
        return R"({"schema": 1, "name": ")" + name + R"(", "version": ")" + version + "\"" +
               (protocol ? ", \"protocol\": " + std::to_string(protocol) : "") + R"(, "commit": ")" + commit +
               R"(", "files": [{"platform": ")" + platform + R"(", "name": ")" + file + R"(", "size": )" + std::to_string(content.size()) +
               R"(, "sha256": ")" + sha(content) + R"("}]})";
    }
};

static Made made(const Component& c, const std::string& what)
{
    Made m;
    m.name = c.manifest.substr(0, c.manifest.size() - 5);
    m.platform = c.platform;
    m.file = c.file;
    m.content = content_for(c, what);
    m.protocol = c.contract;
    return m;
}

// Puts it on the fake GitHub, as an artifact (main, a pull request) or a release.
static Build publish(const Component& c, Kind kind, const Made& m)
{
    Build b;
    b.kind = kind;
    b.date = "2026-12-22T09:00:31Z";
    if (kind == Kind::Release) {
        const std::string base = "https://github.com/" + c.repo + "/releases/download/v" + m.version + "/";
        b.version = m.version;
        b.url = base + c.file;
        b.manifest_url = base + c.manifest;
        s_web[b.url] = m.content;
        if (m.with_manifest) s_web[b.manifest_url] = m.manifest();
        b.size = m.content.size();
        b.sha256 = sha(m.content);
        return b;
    }
    std::tm now = {};
    now.tm_year = 126;
    now.tm_mon = 11;
    now.tm_mday = 22;
    std::vector<std::pair<std::string, std::string>> files = { { "SHA256SUMS.txt", "x" } };
    if (m.with_manifest) files.push_back({ c.manifest, m.manifest() });
    if (m.with_file) files.push_back({ c.file, m.content });
    const std::string zip = zip_write::stored(now, files);
    b.artifact = true;
    b.pr = kind == Kind::PullRequest ? 101 : 0;
    b.commit = COMMIT.substr(0, 7);
    b.url = "https://api.github.com/repos/" + c.repo + "/actions/artifacts/7/zip";
    b.size = zip.size();
    b.sha256 = sha(zip);
    s_web[b.url] = zip;
    return b;
}

static const std::string DIR = "staged";

static std::string error_of(const Component& c, const Build& b)
{
    const auto r = component_install::fetch(c, b, DIR);
    return r ? "" : r.error();
}

static void reset()
{
    s_web.clear();
    s_asked.clear();
    s_down.clear();
    REQUIRE(std::system("rm -rf staged sd") == 0);
    std::string err;
    REQUIRE(github_auth::save_token("ghu_abc", &err));
}

// Installs a staged copy the way its place asks for.
static bool install(const Component& c, const sysmodule::Bundle& b)
{
    if (c.place == component::Place::File) return component_install::install_file("sd", c, b).has_value();
    return sysmodule::install("sd", c.module, b, false).has_value();
}

static void test_each_component_and_channel()
{
    for (const Component& c : all()) {
        reset();
        for (const Kind kind : { Kind::Release, Kind::Main, Kind::PullRequest, Kind::Commit }) {
            const std::string channel = component_install::channel_of(kind);
            const Made        m = made(c, c.id + " " + channel);
            const Build       b = publish(c, kind, m);
            const auto        copy = component_install::fetch(c, b, DIR);
            if (!CHECK(copy.has_value())) {
                fprintf(stderr, "  %s %s: %s\n", c.id.c_str(), channel.c_str(), copy.error().c_str());
                continue;
            }
            CHECK(copy->present && copy->version == "0.3.0" && copy->commit == COMMIT && copy->source == c.source && copy->channel == channel);
            CHECK(fs::content_of(copy->nsp) == m.content);
            CHECK(!paths::file_exists(DIR + "/" + c.id + ".new"));
            const auto there = component_install::staged(c, DIR);
            CHECK(there && there->present && there->nsp == copy->nsp && there->sha256 == copy->sha256 && there->version == "0.3.0" &&
                  there->commit == COMMIT && there->channel == channel && there->source == c.source);
            // A module's is read back as the copy an app carries.
            if (c.place == component::Place::Module) {
                const sysmodule::Bundle again = sysmodule::bundled(DIR, c.module);
                CHECK(again.present && again.sha256 == copy->sha256 && again.channel == channel && again.source == c.source);
            }
            CHECK(install(c, *copy));
            const sysmodule::State s = component_install::state("sd", c);
            CHECK(s.installed && s.sha256 == sha(m.content) && s.version == "0.3.0" && s.channel == channel && s.commit == COMMIT);
            // When it was built: what places it among other builds of main.
            CHECK(!b.date.empty() && copy->date == b.date && there && there->date == b.date && s.date == b.date);
        }
    }
    CHECK(std::string(component_install::channel_of(Kind::PullRequest)) == "pr" && std::string(component_install::channel_of(Kind::Commit)) == "commit");
}

// Every failure, for every component: said, and what was staged before stays.
static void test_failures()
{
    using Change = std::function<void(Made*, Build*)>;
    struct Case
    {
        const char* what;
        Change      before;   // to what is published
        Change      after;    // to the build as it is listed
        const char* expect;   // in the error
    };
    const Change none = [](Made*, Build*) {};
    const Case cases[] = {
        { "offline", none, [](Made*, Build*) { s_down = "no connection"; }, "no connection" },
        { "gone", none, [](Made*, Build* b) { s_web.erase(b->url); }, "HTTP 404" },
        { "cut short", none, [](Made*, Build* b) { s_web[b->url].resize(100); }, "size 100 instead of" },
        { "damaged", none, [](Made*, Build* b) { s_web[b->url][60] ^= 1; }, "SHA-256 does not match" },
        { "no digest", none, [](Made*, Build* b) { b->sha256.clear(); }, "no SHA-256" },
        { "too large", none, [](Made*, Build* b) { b->size = 65 * 1024 * 1024; }, "too large" },
        { "no manifest", [](Made* m, Build*) { m->with_manifest = false; }, none, "" },
        { "a manifest that is none", [](Made* m, Build*) { m->manifest_text = "<html>"; }, none, "unexpected" },
        { "another component's", [](Made* m, Build*) { m->name = "something-else"; }, none, "unexpected" },
        { "for another console", [](Made* m, Build*) { m->platform = "3ds"; }, none, "unexpected" },
        { "another shape of file",
          [](Made* m, Build*) {
              m->content[0] = '?';
              m->content[0x10] = '?';
          },
          none, "not an N" },
        { "another repository", none,
          [](Made*, Build* b) {
              const size_t at = b->url.find("/repos/") != std::string::npos ? b->url.find("/repos/") + 7 : 19;
              b->url.replace(at, b->url.find('/', b->url.find('/', at) + 1) - at, "evil/fork");
              s_web[b->url] = "x";
          },
          "not a build of" },
    };
    for (const Component& c : all())
        for (const Kind kind : { Kind::Release, Kind::Main, Kind::PullRequest })
            for (const Case& k : cases) {
                reset();
                const Made good = made(c, "the one before");
                REQUIRE(component_install::fetch(c, publish(c, kind, good), DIR));
                Made  m = made(c, "the new one");
                m.version = "0.4.0";
                Build b;
                k.before(&m, &b);
                b = publish(c, kind, m);
                k.after(&m, &b);
                const std::string error = error_of(c, b);
                if (!CHECK(!error.empty() && error.find(k.expect) != std::string::npos))
                    fprintf(stderr, "  %s, %s, %s: \"%s\"\n", c.id.c_str(), component_install::channel_of(kind), k.what, error.c_str());
                const std::string kept = DIR + "/" + c.id + "/" + (c.place == component::Place::Module ? "exefs.nsp" : c.file);
                CHECK(fs::content_of(kept) == good.content);
                CHECK(fs::content_of(DIR + "/" + c.id + "/version.txt").find(sha(good.content)) != std::string::npos);
                CHECK(!paths::file_exists(DIR + "/" + c.id + ".new") && !paths::file_exists(DIR + "/" + c.id + ".new.json"));
            }
}

// What only an artifact, or only a release, can get wrong.
static void test_mismatches()
{
    for (const Component& c : all()) {
        reset();
        Made m = made(c, "a");
        m.with_file = false;
        CHECK(!error_of(c, publish(c, Kind::Main, m)).empty());
        // The manifest of another commit than the run's.
        m = made(c, "a");
        m.commit = std::string(40, 'e');
        CHECK(error_of(c, publish(c, Kind::PullRequest, m)).find("another commit") != std::string::npos);
        m.commit = "";
        CHECK(error_of(c, publish(c, Kind::Main, m)).find("another commit") != std::string::npos);
        // A file the manifest does not describe, though the zip is the one GitHub announced.
        m = made(c, "a");
        m.manifest_text = m.manifest();
        m.content[500] = '!';
        CHECK(error_of(c, publish(c, Kind::Main, m)) == c.file + ": SHA-256 does not match");
        // A release whose manifest is about another version, or another file: not even fetched.
        for (const bool other_version : { true, false }) {
            m = made(c, "a");
            m.manifest_text = m.manifest();
            if (other_version) m.version = "0.4.0";
            else m.content[500] = '!';
            const Build b = publish(c, Kind::Release, m);
            s_asked.clear();
            CHECK(error_of(c, b).find("is about") != std::string::npos);
            CHECK(s_asked.size() == 1 && s_asked[0] == b.manifest_url);
        }
    }
    // Another contract, for those that have one.
    for (Component c : all()) {
        if (!c.contract) continue;
        for (const Kind kind : { Kind::Release, Kind::Main, Kind::PullRequest }) {
            reset();
            Made m = made(c, "a");
            m.protocol = c.contract + 1;
            // Refused, and what it is said all the same: its page names both contracts.
            component::Manifest what;
            const auto refused = component_install::fetch(c, publish(c, kind, m), DIR, nullptr, nullptr, &what);
            CHECK(!refused && refused.error() == dev_builds::OTHER_CONTRACT);
            CHECK(what.protocol == c.contract + 1 && what.version == "0.3.0" && what.sha256 == sha(m.content));
            CHECK(!paths::file_exists(DIR + "/" + c.id + "/exefs.nsp"));
        }
    }
    // A module whose test builds are not open: its releases only, and nothing asked.
    reset();
    Component closed = rescue();
    closed.test_builds = false;
    for (const Kind kind : { Kind::Main, Kind::PullRequest, Kind::Commit }) {
        const Build b = publish(closed, kind, made(closed, "a"));
        CHECK(error_of(closed, b) == dev_builds::RELEASES_ONLY);
    }
    CHECK(s_asked.empty());
    CHECK(error_of(closed, publish(closed, Kind::Release, made(closed, "a"))).empty());
    // The app is not one of them.
    CHECK(!error_of(component::app(), Build{}).empty());
}

static std::string artifact_json(const std::string& name, const std::string& branch, const std::string& commit, int run, int head_repo = 1,
                                 const std::string& repo = "boreale-link")
{
    return R"({"name": ")" + name + R"(", "size_in_bytes": 10, "expired": false, "created_at": "2026-12-22T01:0)" + std::to_string(run % 10) +
           R"(:00Z", "expires_at": "2027-03-22T01:00:00Z", "digest": "sha256:)" + std::string(64, 'a') +
           R"(", "archive_download_url": "https://api.github.com/repos/boreale-labs/)" + repo + "/actions/artifacts/" + std::to_string(run) +
           R"(/zip", "workflow_run": {"id": )" + std::to_string(run) + R"(, "repository_id": 1, "head_repository_id": )" +
           std::to_string(head_repo) + R"(, "head_branch": ")" + branch + R"(", "head_sha": ")" + commit + R"("}})";
}

static std::string pull_json(int number, const std::string& branch, const std::string& commit, int head_repo = 1)
{
    return R"({"number": )" + std::to_string(number) + R"(, "title": "feat(probe): x", "html_url": "https://github.com/boreale-labs/boreale-link/pull/)" +
           std::to_string(number) + R"(", "head": {"ref": ")" + branch + R"(", "sha": ")" + commit + R"(", "repo": {"id": )" +
           std::to_string(head_repo) + R"(}}, "base": {"repo": {"id": 1}}})";
}

static std::string run_json(int id, const std::string& commit, int head_repo = 1)
{
    return R"({"id": )" + std::to_string(id) + R"(, "head_sha": ")" + commit + R"(", "status": "completed", "conclusion": "success",
        "display_title": "feat: x", "repository": {"id": 1}, "head_repository": {"id": )" + std::to_string(head_repo) + "}}";
}

static std::string asset(const std::string& tag, const std::string& name, const std::string& repo = "boreale-link")
{
    return R"({"name": ")" + name + R"(", "size": 10, "updated_at": "2026-12-22T00:00:00Z", "digest": "sha256:)" + std::string(64, 'a') +
           R"(", "browser_download_url": "https://github.com/boreale-labs/)" + repo + "/releases/download/" + tag + "/" + name + R"("})";
}

static std::string release_json(const std::string& tag, const std::string& assets)
{
    return R"({"tag_name": ")" + tag + R"(", "prerelease": false, "draft": false, "body": "", "assets": [)" + assets + "]}";
}

static void test_list()
{
    reset();
    const std::string API = "https://api.github.com/repos/boreale-labs/boreale-link";
    const std::string A(40, 'a'), B(40, 'b'), C(40, 'c'), D(40, 'd');
    const std::string v3 = asset("v0.3.0", "boreale-link.nsp") + "," + asset("v0.3.0", "boreale-link.json");
    const std::string v4 = asset("v0.4.0", "boreale-link.nsp") + "," + asset("v0.4.0", "boreale-link.json");
    // 0.2.0 has a file and no manifest: it could not be checked, it is left out.
    s_web[API + "/releases?per_page=20"] =
        "[" + release_json("v0.4.0", v4) + "," + release_json("v0.3.0", v3) + "," + release_json("v0.2.0", asset("v0.2.0", "boreale-link.nsp")) + "]";
    s_web[API + "/releases/latest"] = release_json("v0.4.0", v4);
    // 5 and 6 have a build, 7 is a fork's.
    s_web[API + "/pulls?state=open&per_page=50"] =
        "[" + pull_json(5, "feat/both", B) + "," + pull_json(6, "feat/agent", C) + "," + pull_json(7, "main", D, 2) + "]";
    const std::string of5 = artifact_json("boreale-link-0.4.0-pr5-bbbbbbb-agent", "feat/both", B, 5);
    const std::string of6 = artifact_json("boreale-link-0.4.0-pr6-ccccccc-agent", "feat/agent", C, 6);
    const std::string of7 = artifact_json("boreale-link-0.4.0-pr7-ddddddd-agent", "main", D, 7, 2);
    s_web[API + "/actions/artifacts?per_page=100&page=1"] =
        "{\"artifacts\": [" + of7 + "," + of6 + "," + of5 + "," + artifact_json("boreale-link-0.4.0-main-aaaaaaa-agent", "main", A, 4) + "]}";
    s_web[API + "/actions/workflows/ci.yml/runs?per_page=34"] =
        "{\"workflow_runs\": [" + run_json(7, D, 2) + "," + run_json(6, C) + "," + run_json(5, B) + "," + run_json(4, A) + "]}";
    s_web[API + "/actions/workflows/ci.yml/runs?per_page=20&head_sha=" + C] = "{\"workflow_runs\": [" + run_json(6, C) + "]}";
    s_web[API + "/actions/runs/6/artifacts?per_page=100"] = "{\"artifacts\": [" + of6 + "]}";

    const auto count = [](const std::vector<Build>& builds, Kind kind) {
        return std::count_if(builds.begin(), builds.end(), [kind](const Build& b) { return b.kind == kind; });
    };
    bool                          needs_login = true;
    std::vector<dev_builds::Pull> without;
    auto listed = dev_builds::fetch(&needs_login, nullptr, component::agent(1), &without);
    if (CHECK(listed.has_value())) {
        CHECK(!needs_login && without.empty());
        CHECK(count(*listed, Kind::Release) == 2 && count(*listed, Kind::Main) == 1 && count(*listed, Kind::PullRequest) == 2);
        for (const Build& b : *listed) {
            CHECK(dev_builds::from_repository(b, component::agent(1)));
            CHECK(b.pr != 7 && b.commit != "ddddddd");   // never a fork's
            CHECK(b.kind == Kind::Release ? b.manifest_url.ends_with("/boreale-link.json") : b.ci == dev_builds::Ci::Passed);
        }
        // Kept on the card and read back as it was.
        dev_builds::Cache cache, back;
        cache.builds = *listed;
        cache.fetched_at = 1;
        CHECK(dev_builds::decode_cache(dev_builds::encode_cache(cache), &back) && back.builds.size() == listed->size());
        if (!back.builds.empty()) CHECK(back.builds[0].manifest_url == (*listed)[0].manifest_url);
    }
    // The probe for the Switch 2, from its own repository: one release, and pull
    // request 6 (documentation only) with no build.
    const std::string PROBE = "https://api.github.com/repos/boreale-labs/boreale-probe", REPO = "boreale-probe";
    const std::string p4 = asset("v0.4.0", "boreale-probe.nro", REPO) + "," + asset("v0.4.0", "boreale-probe-switch2.nro", REPO) + "," +
                           asset("v0.4.0", "boreale-probe.json", REPO);
    s_web[PROBE + "/releases?per_page=20"] = "[" + release_json("v0.4.0", p4) + "]";
    s_web[PROBE + "/releases/latest"]      = release_json("v0.4.0", p4);
    s_web[PROBE + "/pulls?state=open&per_page=50"] = "[" + pull_json(5, "feat/both", B) + "," + pull_json(6, "docs/guide", C) + "]";
    s_web[PROBE + "/actions/artifacts?per_page=100&page=1"] =
        "{\"artifacts\": [" + artifact_json("boreale-probe-0.4.0-pr5-bbbbbbb-switch", "feat/both", B, 5, 1, REPO) + "," +
        artifact_json("boreale-probe-0.4.0-pr5-bbbbbbb-switch2", "feat/both", B, 5, 1, REPO) + "]}";
    s_web[PROBE + "/actions/workflows/ci.yml/runs?per_page=34"] =
        "{\"workflow_runs\": [" + run_json(6, C) + "," + run_json(5, B) + "]}";
    s_web[PROBE + "/actions/workflows/ci.yml/runs?per_page=20&head_sha=" + C] = "{\"workflow_runs\": [" + run_json(6, C) + "]}";
    s_web[PROBE + "/actions/runs/6/artifacts?per_page=100"] = "{\"artifacts\": []}";
    const Component sw2 = component::probe(true);
    listed = dev_builds::fetch(&needs_login, nullptr, sw2, &without);
    if (CHECK(listed.has_value())) {
        CHECK(count(*listed, Kind::Release) == 1 && count(*listed, Kind::Main) == 0 && count(*listed, Kind::PullRequest) == 1);
        CHECK(without.size() == 1 && without[0].number == 6);
    }
    // Asked for by its number, or by its commit: the same answer.
    s_web[API + "/pulls/6"] = pull_json(6, "feat/agent", C);
    s_web[API + "/commits/ccccccc"] = "{\"sha\": \"" + C + "\"}";
    s_web[PROBE + "/pulls/6"] = pull_json(6, "docs/guide", C);
    s_web[PROBE + "/commits/ccccccc"] = s_web[API + "/commits/ccccccc"];
    dev_builds::Query q;
    for (const char* text : { "#6", "ccccccc" }) {
        REQUIRE(dev_builds::parse_query(text, &q));
        auto found = dev_builds::find(q, sw2);
        CHECK(!found && found.error() == dev_builds::NOT_BUILT);
        found = dev_builds::find(q, component::agent(1));
        CHECK(found && found->commit == "ccccccc");
    }
    // GitHub not answering for the run is not "not built".
    s_web.erase(PROBE + "/actions/runs/6/artifacts?per_page=100");
    auto found = dev_builds::find(q, sw2);
    CHECK(!found && found.error() == "HTTP 404");
    without.clear();
    listed = dev_builds::fetch(&needs_login, nullptr, sw2, &without);
    CHECK(listed && without.empty());
    // A fork's pull request, asked for.
    s_web[API + "/pulls/7"] = pull_json(7, "main", D, 2);
    REQUIRE(dev_builds::parse_query("7", &q));
    found = dev_builds::find(q, component::agent(1));
    CHECK(!found && found.error() == "pull request from a fork");

    // The latest release: the file of each, by its sheet.
    auto latest = dev_builds::fetch_release(sw2);
    CHECK(latest && latest->version == "0.4.0" && latest->url.ends_with("/boreale-probe-switch2.nro"));
    s_web[PROBE + "/releases/latest"] = release_json("v0.3.0", asset("v0.3.0", "boreale-probe.json", REPO));
    latest = dev_builds::fetch_release(sw2);
    CHECK(!latest && latest.error() == "no boreale-probe-switch2.nro in the latest release");

    // Signed out: the releases. A component whose test builds are not open: the
    // releases too, and no sign-in asked for.
    Component closed = component::agent(1);
    closed.test_builds = false;
    listed = dev_builds::fetch(&needs_login, nullptr, closed);
    CHECK(listed && listed->size() == 2 && !needs_login);
    CHECK(dev_builds::find(q, closed).error() == dev_builds::RELEASES_ONLY);
    github_auth::forget_token();
    listed = dev_builds::fetch(&needs_login, nullptr, component::agent(1));
    CHECK(listed && listed->size() == 2 && needs_login);
}

// The latest release without an account.
static void test_latest_release()
{
    using agent_release::Verdict;
    for (const Component& c : all()) {
        reset();
        github_auth::forget_token();
        // Nothing published, no network, a page that is no manifest.
        CHECK(agent_release::check(c, {}, {}).verdict == Verdict::NoRelease);
        s_down = "no connection";
        CHECK(agent_release::check(c, {}, {}).verdict == Verdict::Unknown && agent_release::check(c, {}, {}).error == "no connection");
        s_down.clear();
        const std::string latest = agent_release::manifest_url(c);
        s_web[latest] = "<html>";
        CHECK(agent_release::check(c, {}, {}).error == "unexpected " + c.manifest);

        const Made m = made(c, "released");
        publish(c, Kind::Release, m);
        s_web[latest] = m.manifest();
        const agent_release::Check found = agent_release::check(c, component_install::state("sd", c), {});
        CHECK(found.verdict == Verdict::Newer && agent_release::unasked({}, found));
        const std::string url = agent_release::file_url(c, "0.3.0");
        // Cut short, damaged, gone: nothing staged.
        s_web[url] = m.content.substr(1);
        CHECK(agent_release::download(c, found.release, DIR) == "the download does not have its size");
        s_web[url] = m.content;
        s_web[url][300] = '!';
        CHECK(agent_release::download(c, found.release, DIR) == "the download does not match its checksum");
        s_web.erase(url);
        CHECK(agent_release::download(c, found.release, DIR) == "HTTP 404");
        CHECK(!paths::file_exists(DIR + "/" + c.id + "/version.txt"));
        s_web[url] = m.content;
        CHECK(agent_release::download(c, found.release, DIR).empty());
        const std::string note = fs::content_of(DIR + "/" + c.id + "/version.txt");
        const auto staged = component_install::staged(c, DIR);
        CHECK(staged && staged->version == "0.3.0" && staged->sha256 == sha(m.content) && staged->channel == "release");
        CHECK(!paths::file_exists(DIR + "/" + c.id + ".new"));
        // Cancelled: said so by the network, and what was staged before stays.
        s_down = "cancelled";
        CHECK(agent_release::download(c, found.release, DIR) == "cancelled" && component_install::staged(c, DIR));
        s_down.clear();
        // Changed since: no longer what its note describes.
        fs::write(staged->nsp, "other");
        CHECK(!component_install::staged(c, DIR));
        // What GitHub lists of it: nothing, that release, then a later one.
        Build listed;
        CHECK(!agent_release::details(c, found.release, &listed));
        const std::string tag = "v0.3.0", base = "https://github.com/" + c.repo + "/releases/download/";
        const auto of = [&](const std::string& t, const std::string& digest) {
            return R"({"tag_name": ")" + t + R"(", "prerelease": false, "draft": false, "body": "- new", "published_at": "2026-12-21T09:00:00Z", "assets": [{"name": ")" +
                   c.file + R"(", "size": 600, "updated_at": "2026-12-21T09:00:00Z", "digest": "sha256:)" + digest + R"(", "browser_download_url": ")" + base + t + "/" + c.file +
                   R"("}, {"name": ")" + c.manifest + R"(", "size": 10, "updated_at": "2026-12-21T09:00:00Z", "digest": "sha256:)" + digest +
                   R"(", "browser_download_url": ")" + base + t + "/" + c.manifest + R"("}]})";
        };
        const std::string api = "https://api.github.com/repos/" + c.repo + "/releases/latest";
        s_web[api] = of(tag, sha(m.content));
        CHECK(agent_release::details(c, found.release, &listed) && listed.version == "0.3.0" && listed.size == 600 && listed.notes == "- new");
        s_web[api] = of("v0.4.0", sha(m.content));
        CHECK(!agent_release::details(c, found.release, &listed));
        s_web[api] = of(tag, std::string(64, 'a'));
        CHECK(!agent_release::details(c, found.release, &listed));
        CHECK(note == "version=0.3.0\ncommit=" + COMMIT + "\nsha256=" + sha(m.content) + "\nsource=" + c.source + "\nchannel=release\n");
        if (c.contract) {
            agent_release::Manifest other = found.release;
            other.protocol++;
            CHECK(agent_release::download(c, other, DIR) == dev_builds::OTHER_CONTRACT);
        }
    }
}

// The latest release is not for this app: the newest that is, once its own manifest agrees.
static void test_usable()
{
    using agent_release::Verdict;
    const Component   c = component::agent(1, 3);
    const std::string latest = agent_release::manifest_url(c), older = agent_release::manifest_url(c, "0.5.0");
    CHECK(older == "https://github.com/boreale-labs/boreale-link/releases/download/v0.5.0/boreale-link.json");
    const auto manifest = [](const char* version, int relay, int ipc) {
        return std::string(R"({"schema": 1, "name": "boreale-link", "version": ")") + version + R"(", "protocol": )" + std::to_string(relay) +
               R"(, "protocols": {"relay": )" + std::to_string(relay) + R"(, "ipc": )" + std::to_string(ipc) + R"(}, "sha256": ")" + sha(version) + "\"}";
    };
    const std::string doc = R"({"schema": 1, "agents": [
        {"version": "0.6.0", "protocols": {"relay": 1, "ipc": 4}, "apps": {"kittest": "1.6.0"}},
        {"version": "0.5.0", "protocols": {"relay": 1, "ipc": 3}, "apps": {"kittest": "1.4.0"}}]})";
    const auto check = [&c]() { return agent_release::check(c, {}, {}, "1.5.0"); };

    reset();
    s_web[latest] = manifest("0.6.0", 1, 4);
    s_web[c.compat] = doc;
    s_web[older] = manifest("0.5.0", 1, 3);
    agent_release::Check r = check();
    CHECK(r.verdict == Verdict::Incompatible && r.release.version == "0.6.0" && r.release.ipc == 4 && r.compat.read);
    CHECK(r.has_usable && r.usable.version == "0.5.0" && r.usable.sha256 == sha("0.5.0"));
    // Its manifest has the last word, and must be there.
    s_web[older] = manifest("0.5.0", 1, 4);
    CHECK(!check().has_usable);
    s_web[older] = manifest("0.4.0", 1, 3);
    CHECK(!check().has_usable);
    s_web.erase(older);
    CHECK(!check().has_usable && check().verdict == Verdict::Incompatible);
    // The document gone, damaged or from later: the answer on the latest stands, nothing else is claimed.
    for (const char* text : { "", "<html>", R"({"schema": 2, "agents": []})" }) {
        s_web[older] = manifest("0.5.0", 1, 3);
        s_web[c.compat] = text;
        r = check();
        CHECK(r.verdict == Verdict::Incompatible && !r.compat.read && !r.has_usable && r.error.empty());
    }
    s_web.erase(c.compat);
    CHECK(check().verdict == Verdict::Incompatible && !check().compat.read);
    // The latest is for this app: no other manifest is asked for.
    s_web[c.compat] = doc;
    s_web[latest] = manifest("0.5.0", 1, 3);
    s_asked.clear();
    r = check();
    CHECK(r.verdict == Verdict::Newer && !r.has_usable && r.compat.read && s_asked.size() == 2);
    // No answer at all: nothing asked after it.
    s_web.clear();
    s_asked.clear();
    CHECK(check().verdict != Verdict::Incompatible && s_asked.back() == latest);
}

// The desktop's stand-ins, by component.
static void test_simulated()
{
    reset();
    const Component agent = component::agent(1), probe = component::probe(false);
    setenv("KITTEST_SIM_AGENT_RELEASE", "1.2.0", 1);
    const auto found = agent_release::check(agent, {}, {});
    CHECK(found.verdict == agent_release::Verdict::Newer && agent_release::download(agent, found.release, DIR).empty());
    const auto also = agent_release::check(probe, {}, {});
    CHECK(also.verdict == agent_release::Verdict::Newer && agent_release::download(probe, also.release, DIR).empty());
    // Another protocol, then a compat document: its first agent is the latest.
    setenv("KITTEST_SIM_AGENT_RELEASE", "1.2.0:2", 1);
    auto held = agent_release::check(agent, {}, {});
    CHECK(held.verdict == agent_release::Verdict::Incompatible && held.release.protocol == 2 && !held.compat.read);
    fs::write("sim/compat.json", R"({"schema": 1, "agents": [{"version": "0.6.0", "protocols": {"relay": 2, "ipc": 3}, "apps": {"kittest": null}},
        {"version": "0.5.0", "protocols": {"relay": 1, "ipc": 3}, "apps": {"kittest": "1.4.0"}}]})");
    setenv("KITTEST_SIM_AGENT_RELEASE", "sim/compat.json", 1);
    held = agent_release::check(agent, {}, {});
    CHECK(held.verdict == agent_release::Verdict::Incompatible && held.release.version == "0.6.0" && held.compat.agents.front().none);
    CHECK(held.has_usable && held.usable.version == "0.5.0" && agent_release::download(agent, held.usable, DIR).empty());
    setenv("KITTEST_SIM_AGENT_RELEASE", "none", 1);
    CHECK(agent_release::check(agent, {}, {}).verdict == agent_release::Verdict::NoRelease);
    setenv("KITTEST_SIM_AGENT_RELEASE", "offline", 1);
    CHECK(agent_release::check(probe, {}, {}).verdict == agent_release::Verdict::Unknown);
    unsetenv("KITTEST_SIM_AGENT_RELEASE");

    // Its files in the <id> folder of the simulated one.
    fs::write("sim/agent/releases.json", "[" + release_json("v0.3.0", asset("v0.3.0", "boreale-link.nsp") + "," + asset("v0.3.0", "boreale-link.json")) + "]");
    const Made m = made(agent, "simulated");
    fs::write("sim/files/boreale-link.nsp", m.content);
    fs::write("sim/files/boreale-link.json", m.manifest());
    setenv("KITTEST_SIM_DEV_BUILDS", "sim", 1);
    bool needs_login = false;
    auto listed = dev_builds::fetch(&needs_login, nullptr, agent);
    CHECK(listed && listed->size() == 1);
    CHECK(!dev_builds::fetch(&needs_login, nullptr, probe));
    Build b = publish(agent, Kind::Release, m);
    b.url = "https://sim/files/boreale-link.nsp";
    b.manifest_url = "https://sim/files/boreale-link.json";
    CHECK(component_install::fetch(agent, b, DIR).has_value());
    CHECK(s_asked.empty());
    unsetenv("KITTEST_SIM_DEV_BUILDS");
}

static void test_file_on_card()
{
    reset();
    const Component probe = component::probe(true);
    CHECK(!component_install::state("sd", probe).installed);
    auto copy = component_install::fetch(probe, publish(probe, Kind::Main, made(probe, "one")), DIR);
    REQUIRE(copy.has_value());
    CHECK(component_install::install_file("sd", probe, *copy));
    CHECK(paths::file_exists("sd/switch/boreale-probe-switch2.nro") && component_install::state("sd", probe).channel == "main");
    // Replaced by hand since: there, and nothing known of it.
    fs::write("sd/switch/boreale-probe-switch2.nro", "by hand");
    CHECK(component_install::state("sd", probe).installed && component_install::state("sd", probe).version.empty());
    // A copy damaged since it was staged does not go in.
    fs::write(copy->nsp, "damaged");
    CHECK(!component_install::install_file("sd", probe, *copy) && fs::content_of("sd/switch/boreale-probe-switch2.nro") == "by hand");
    CHECK(!component_install::install_file("sd", probe, {}) && !component_install::install_file("sd", component::agent(1), *copy));
    // What is installed is known without the file read again, until it changes.
    std::string first, again;
    fs::write("sd/file.bin", "one");
    CHECK(sysmodule::file_sha256("sd/file.bin", &first) && first == sha("one"));
    struct stat before{};
    CHECK(::stat("sd/file.bin", &before) == 0);
    const auto same_date = [&before]() {   // another content of the same size and date: only a read would tell
        fs::write("sd/file.bin", "two");
        const struct timeval at[2] = { { before.st_mtime, 0 }, { before.st_mtime, 0 } };
        return ::utimes("sd/file.bin", at) == 0;
    };
    CHECK(same_date() && sysmodule::file_sha256("sd/file.bin", &again) && again == first);
    sysmodule::forget_files();
    CHECK(sysmodule::file_sha256("sd/file.bin", &again) && again == sha("two"));
    fs::write("sd/file.bin", "three");
    CHECK(sysmodule::file_sha256("sd/file.bin", &again) && again == sha("three"));
    CHECK(!sysmodule::file_sha256("sd/none.bin", &again));
    // Removed, with its note; again, nothing to do.
    CHECK(component_install::remove_file("sd", probe) && component_install::remove_file("sd", probe));
    CHECK(!component_install::state("sd", probe).installed && !paths::file_exists("sd/config/boreale/probe/version.txt"));
    CHECK(!component_install::remove_file("sd", component::agent(1)));
}

int main()
{
    TempDir tmp("component_install", TempDir::Enter);
    REQUIRE(paths::ensure_dir(paths::data_dir()));
    for (const char* name : { "KITTEST_SIM_DEV_BUILDS", "KITTEST_SIM_AGENT_RELEASE" }) unsetenv(name);

    test_each_component_and_channel();
    test_failures();
    test_mismatches();
    test_list();
    test_latest_release();
    test_usable();
    test_simulated();
    test_file_on_card();

    tmp.remove();
    return CHECK_DONE("component_install: each component from each channel to the card, and each failure");
}
