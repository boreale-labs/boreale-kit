// The network half of dev_builds.hpp (the rest stays plain C++ for the host tests).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <functional>
#ifndef __SWITCH__
#include <thread>

#include "sim/sim_net.hpp"
#endif

#include <aurore/cadran/util/text.hpp>

#include "kit_app.hpp"
#include "app_id.h"
#include "core/sim_env.h"
#include "util/dev_builds.hpp"
#include "util/github_auth.hpp"
#include "util/http.hpp"
#include "util/http_cache.hpp"
#include "util/http_logic.hpp"
#include "util/paths.hpp"
#include "util/zip_read.hpp"
#include "util/klog.hpp"
#include "util/worker_threads.hpp"

namespace dev_builds
{

namespace
{
// "https://github.com/o/r" -> "https://api.github.com/repos/o/r"; a component's
// own repository when its sheet names one.
std::string api_url(const component::Component& c)
{
    if (!c.repo.empty()) return github_auth::api_url("repos/" + c.repo);
    const std::string repo = app::repo_url();
    const std::string host = "https://github.com/";
    return github_auth::api_url("repos/" + repo.substr(host.size()));
}

#ifndef __SWITCH__
// The simulated answers' folder ("offline" for none), "" for the network. The
// app's are in the folder itself, another component's in its <id> folder.
std::string sim(const component::Component& c)
{
    const char* folder = sim_net::value(APP_ENV "_SIM_DEV_BUILDS");
    if (!folder) return "";
    const std::string root = folder;
    return c.place == component::Place::Self || root == "offline" ? root : root + "/" + c.id;
}
#endif

// Signed in, for a component whose test builds are open; else as signed out.
std::string token_for(const component::Component& c)
{
    return c.test_builds ? github_auth::token() : "";
}

// GET `path` of the API (or, simulated, the file `name` of the folder).
bool api_get(const component::Component& c, const std::string& path, const char* name, const std::string& token, std::string* body,
             std::string* error, size_t max)
{
#ifndef __SWITCH__
    if (const std::string folder = sim(c); !folder.empty()) {
        // <APP_ENV>_SIM_DEV_BUILDS_DELAY: each answer takes that many ms (the bar shows).
        if (const long long delay = sim_env_int(APP_ENV "_SIM_DEV_BUILDS_DELAY", 0, 0, 60000))
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        return sim_net::get(folder.c_str(), name, body, error);
    }
#endif
    (void)name;
    klog::verbose("dev-builds", "GitHub API {} ({}, {} KB at most, signed in {})", path, name, max / 1024, !token.empty());
    // Conditional: a 304 costs no request of the hourly limit and no bytes.
    bool cached = false;
    const auto began = std::chrono::steady_clock::now();
    auto got = http_cache::get(api_url(c) + path, max, 30, github_auth::api_headers(token), &cached);
    // What each request takes, to see which one the list waits for.
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    if (!got) {
        klog::debug("dev-builds", "GitHub API {} failed after {} ms: {} (HTTP {})", path, ms, got.error().error,
                    got.error().status);
        // A token GitHub no longer takes (revoked): forgotten, the next fetch
        // lists what needs none and asks to sign in again.
        github_auth::forget_if_revoked(got.error().status, token);
        if (error) *error = got.error().error;
        return false;
    }
    klog::debug("dev-builds", "GitHub API {}: {} B in {} ms{}", path, got->body.size(), ms,
                cached ? " (unchanged, kept answer)" : "");
    *body = std::move(got->body);
    return true;
}

// The newest build of the build workflow's runs of commit `sha` of this
// repository (never a fork's run): the runs of that commit, then the artifacts
// of the first one that has any. False when there is none (expired after 90
// days, or never built); `err` says why when GitHub did not answer.
bool build_of_commit(const component::Component& c, const std::string& sha, Kind kind, const std::string& token, Build* out, std::string* err)
{
    std::string body;
    std::vector<Run> runs;
    if (!api_get(c, "/actions/workflows/" + c.workflow + "/runs?per_page=20&head_sha=" + sha, "runs.json", token, &body, err,
                 4 * 1024 * 1024) ||
        !parse_runs(body, &runs)) {
        if (err && err->empty()) *err = "unexpected answer from GitHub";
        return false;
    }
    for (const Run& r : runs) {
        if (r.sha != sha) continue;   // the simulated folder answers any commit
        if (r.head_repo != r.repo) continue;   // a fork's run of the same commit
        std::vector<Artifact> artifacts;
        std::string           run_err;
        if (!api_get(c, "/actions/runs/" + std::to_string(r.id) + "/artifacts?per_page=100", "run_artifacts.json", token,
                     &body, &run_err, 4 * 1024 * 1024) ||
            !parse_artifacts(body, &artifacts, nullptr, c)) {
            // Not answered is not "none": said when no other run has a build.
            if (err && err->empty()) *err = run_err.empty() ? "unexpected answer from GitHub" : run_err;
            continue;
        }
        // The run is this repository's (above), and so is each artifact taken.
        std::erase_if(artifacts, [](const Artifact& a) { return a.head_repo != a.repo; });
        Build b;
        if (!newest_build(artifacts, kind, &b)) continue;
        klog::debug("dev-builds", "run {} of {} gave {} artifact(s), build {}", r.id, sha.substr(0, 7), artifacts.size(), b.version);
        b.ci = r.ci;
        b.title = r.title;
        b.notes = r.message;
        *out = b;
        return true;
    }
    return false;
}

// The open pull requests of this repository: how many are looked up by their
// own commit when the newest artifacts do not reach them (two requests each).
constexpr size_t MAX_PULL_LOOKUPS = 8;
}   // namespace

std::expected<std::vector<Build>, std::string> fetch(bool* needs_login, Progress progress, const component::Component& c,
                                                     std::vector<Pull>* without)
{
    std::vector<Build> builds_found;
    std::vector<Build>* const out = &builds_found;
    const std::string token = token_for(c);
    *needs_login = token.empty() && c.test_builds;
    const auto began = std::chrono::steady_clock::now();
    bool reached = false;
    std::string err;
    // Signed out, the releases are all there is to fetch.
    auto step = [&progress, &token](float done, Step s) {
        if (progress) progress(token.empty() ? (done > 0 ? 1.0f : 0.0f) : done, s);
    };
    step(0.0f, Step::Releases);

    // The requests do not wait for one another: three lanes, one request at a
    // time each (a connection and its handshake apiece, as before), instead
    // of eight in a row. The releases then the pull requests on one thread,
    // the first page of runs on another, the artifacts' pages here; each
    // lane has its own strings, read once the threads are over.
    struct Lane
    {
        std::string body, err;
        bool        ok = false;
    };
    Lane releases, pulls_lane, runs_lane;
    std::vector<Pull> pulls;
    std::vector<Run>  runs;
    WorkerThreads     threads;
    auto lane = [&threads](const char* name, std::function<void()> task) {
        std::string why;
        // No thread to be had: the lane is run here, before the next.
        if (!threads.start(task, &why)) {
            klog::debug("dev-builds", "no thread for the {} lane ({}), run in turn", name, why);
            task();
        }
    };

    // The last releases, newest first (each one's notes come along: a few
    // KB apiece), then, signed in, the open pull requests (they name the
    // branches the artifacts belong to).
    lane("releases", [&]() {
        if (api_get(c, "/releases?per_page=" + std::to_string(MAX_RELEASES), "releases.json", token, &releases.body,
                    &releases.err, 4 * 1024 * 1024)) {
            releases.ok = true;
            std::vector<Build> found;
            parse_releases(releases.body, &found, MAX_RELEASES, c);
            klog::debug("dev-builds", "releases listed: {} kept of {} B", found.size(), releases.body.size());
            *out = std::move(found);
        }
        if (token.empty()) return;
        pulls_lane.ok = api_get(c, "/pulls?state=open&per_page=50", "pulls.json", token, &pulls_lane.body, &pulls_lane.err,
                                4 * 1024 * 1024) &&
                        parse_pulls(pulls_lane.body, &pulls);
        klog::debug("dev-builds", "pull requests listed: {} ({})", pulls.size(), pulls_lane.ok ? "ok" : "not read");
    });

    std::vector<Artifact> artifacts;
    bool                  artifacts_ok = false;
    if (!token.empty()) {
        // How the runs that made the builds ended: the build workflow's
        // newest runs, a page of RUNS_PAGE (the next ones are asked below,
        // only when the builds go back further). Nice to have: no answer, no
        // state. Page one comes along here, the others once the builds are known.
        lane("runs", [&]() {
            std::vector<Run> page;
            runs_lane.ok = api_get(c, "/actions/workflows/" + c.workflow + "/runs?per_page=" + std::to_string(RUNS_PAGE),
                                   "runs.json", token, &runs_lane.body, &runs_lane.err, 4 * 1024 * 1024) &&
                           parse_runs(runs_lane.body, &page);
            runs = std::move(page);
        });
        // The artifacts of the last runs, newest first, 100 a page: the API
        // only filters by an exact name, and a run names its artifacts after
        // its build (is_build_artifact keeps the one holding <app>.nro,
        // about one in six). Five pages are some eighty runs, more than
        // main's last commits and the open pull requests need; a page with
        // fewer than 100 entries is the last one (the simulated folder answers
        // every page with the same file, which is short, so one page).
        std::string body, page_err;
        // The share of each step: the artifacts' pages take most of it.
        for (int page = 1; page <= 5; page++) {
            step(0.15f + 0.1f * (page - 1), Step::Artifacts);
            size_t listed = 0;
            if (!api_get(c, "/actions/artifacts?per_page=100&page=" + std::to_string(page), "artifacts.json", token, &body,
                         &page_err, 4 * 1024 * 1024) ||
                !parse_artifacts(body, &artifacts, &listed, c))
                break;
            artifacts_ok = true;
            klog::debug("dev-builds", "artifacts page {}: {} listed, {} kept so far", page, listed, artifacts.size());
            if (listed < 100) break;
        }
        if (!artifacts_ok && err.empty()) err = page_err;
    }
    // Every thread is over (the destructor waits for them as well): the lanes' strings are ours.
    threads.wait_all(std::chrono::minutes(5));
    if (err.empty()) err = !releases.err.empty() ? releases.err : !pulls_lane.err.empty() ? pulls_lane.err : runs_lane.err;
    reached = releases.ok;

    if (!token.empty()) {
        step(0.65f, Step::Pulls);
        reached |= artifacts_ok || pulls_lane.ok;
        std::vector<Build> builds = combine(artifacts, pulls);
        // The artifacts listed are the newest few hundred: a pull request whose
        // last build is older (the release pull request waits days for its
        // release) is not among them. Each such pull request gets its own
        // commit's build, newest pull request first, a few at most.
        {
            std::vector<Pull> missing;
            for (const Pull& p : pulls) {
                if (p.head_repo != p.repo) continue;   // a fork's: never installed
                bool has = false;
                for (const Build& b : builds) has |= b.kind == Kind::PullRequest && b.pr == p.number;
                if (!has && !p.head_sha.empty()) missing.push_back(p);
            }
            std::sort(missing.begin(), missing.end(), [](const Pull& a, const Pull& b) { return a.number > b.number; });
            if (missing.size() > MAX_PULL_LOOKUPS) missing.resize(MAX_PULL_LOOKUPS);
            for (const Pull& p : missing) {
                Build b;
                std::string why;
                if (!build_of_commit(c, p.head_sha, Kind::PullRequest, token, &b, &why)) {
                    // GitHub answered, and there is none: said, not left out in silence.
                    if (why.empty() && without) without->push_back(p);
                    klog::debug("dev-builds", "#{}: no build of {} found ({})", p.number, p.head_sha.substr(0, 7), why.empty() ? "none left" : why);
                    continue;
                }
                klog::debug("dev-builds", "#{}: build of {} found by its commit", p.number, p.head_sha.substr(0, 7));
                b.pr = p.number;
                b.title = p.title;
                b.notes = p.body;
                b.page = p.page;
                builds.push_back(b);
            }
        }
        step(0.85f, Step::Runs);
        // The builds' own runs: more pages only while the last one read does not go back as far as they do.
        const int64_t oldest = oldest_run_needed(builds);
        bool          enough = runs_lane.ok && runs_reach(runs, RUNS_PAGE, oldest);
        for (int page = 2; runs_lane.ok && !enough && page <= RUNS_PAGES; page++) {
            std::vector<Run> more;
            std::string      more_body, more_err;
            if (!api_get(c, "/actions/workflows/" + c.workflow + "/runs?per_page=" + std::to_string(RUNS_PAGE) + "&page=" +
                             std::to_string(page),
                         "runs.json", token, &more_body, &more_err, 4 * 1024 * 1024) ||
                !parse_runs(more_body, &more))
                break;
            enough = runs_reach(more, RUNS_PAGE, oldest);
            runs.insert(runs.end(), more.begin(), more.end());
        }
        if (runs_lane.ok) apply_runs(&builds, runs);
        klog::debug("dev-builds", "runs read: {}, builds combined: {}", runs.size(), builds.size());
        for (Build& b : builds) out->push_back(std::move(b));
    }
    step(1.0f, Step::Runs);
    klog::debug("dev-builds", "list done: {} build(s), reached GitHub {}, {} ms", out->size(), reached,
                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
    if (!out->empty()) return builds_found;
    return std::unexpected(reached ? std::string("no build found") : err);
}

std::expected<Build, std::string> find(const Query& q, const component::Component& c)
{
    const std::string token = github_auth::token();
    std::string body, err;
    auto fail = [](const std::string& why) { return std::unexpected(why); };
    klog::debug("dev-builds", "find {} (signed in {})", q.pr ? "#" + std::to_string(q.pr) : q.commit, !token.empty());
    if (!c.test_builds) return fail(RELEASES_ONLY);
    if (token.empty()) return fail("sign in to GitHub first");
    Pull pull;
    std::string sha;
    if (q.pr) {
        if (!api_get(c, "/pulls/" + std::to_string(q.pr), ("pull_" + std::to_string(q.pr) + ".json").c_str(), token, &body,
                     &err, 4 * 1024 * 1024))
            return fail(err == "HTTP 404" ? "no pull request #" + std::to_string(q.pr) : err);
        if (!parse_pull(body, &pull)) return fail("unexpected answer from GitHub");
        // Never a fork's build: nobody with write access has reviewed its code.
        if (pull.head_repo != pull.repo) {
            klog::info("dev-builds", "#{} refused: it comes from a fork", q.pr);
            return fail("pull request from a fork");
        }
        sha = pull.head_sha;
    } else {
        if (!api_get(c, "/commits/" + q.commit, "commit.json", token, &body, &err, 4 * 1024 * 1024))
            return fail(err == "HTTP 404" || err == "HTTP 422" ? "no commit " + q.commit : err);
        if (!parse_commit(body, &sha)) return fail("unexpected answer from GitHub");
    }
    // The build workflow's runs of that commit, then the newest one's artifact.
    Build b;
    if (!build_of_commit(c, sha, q.pr ? Kind::PullRequest : Kind::Commit, token, &b, &err)) {
        if (!err.empty()) return fail(err);
    } else {
        if (q.pr) {
            b.pr = pull.number;
            b.title = pull.title;
            b.notes = pull.body;
            b.page = pull.page;
        }
        return b;
    }
    if (c.place != component::Place::Self) return fail(NOT_BUILT);
    return fail("no build of " + (q.pr ? "#" + std::to_string(q.pr) : sha.substr(0, 7)) + " left (artifacts expire after 90 days)");
}

std::expected<Build, std::string> fetch_release(const component::Component& c)
{
    std::string body, err;
    klog::verbose("dev-builds", "fetch the latest release");
    if (!api_get(c, "/releases/latest", "latest.json", token_for(c), &body, &err, 512 * 1024)) return std::unexpected(err);
    Build b;
    if (!parse_release(body, &b, c)) return std::unexpected("no " + c.file + " in the latest release");
    return b;
}

namespace
{
// The manifest of a release, from its own page.
Done manifest_of(const component::Component& c, const Build& b, std::string* text)
{
#ifndef __SWITCH__
    if (!sim(c).empty()) {
        if (!text::starts_with(b.manifest_url, "https://") || !paths::read_file(b.manifest_url.substr(8), *text))
            return std::unexpected("simulated: cannot read " + b.manifest_url);
        return {};
    }
#endif
    auto got = http::get(b.manifest_url, component::MAX_MANIFEST, 30);
    if (!got) {
        klog::warn("dev-builds", "{} not read: {}", c.manifest, got.error().error);
        return std::unexpected(got.error().error);
    }
    *text = std::move(got->body);
    return {};
}

// What a manifest says, when it is about the build `b` and this app can use it.
Done read_manifest(const component::Component& c, const Build& b, const std::string& text, component::Manifest* out)
{
    if (!component::parse_manifest(text, c, out)) {
        klog::warn("dev-builds", "{} unreadable, or not about {} for the {}", c.manifest, c.id, c.platform);
        return std::unexpected("unexpected " + c.manifest);
    }
    klog::debug("dev-builds", "{}: version {}, contract {} (this app's {}), commit {}", c.manifest, out->version, out->protocol,
                c.contract, out->commit.substr(0, 7));
    const auto fits = verify_manifest(c, *out, b);
    if (!fits) klog::warn("dev-builds", "{} refused: {}", c.manifest, fits.error());
    return fits;
}

// The manifest an artifact holds next to its file, taken out to `path` for the
// time of reading it. An artifact always says the size of its file.
bool manifest_in(const component::Component& c, const Build& b, const std::string& zip, const std::string& path,
                 component::Manifest* out, std::string* error)
{
    std::string text;
    const bool  there = zip_read::extract(zip, c.manifest, path, component::MAX_MANIFEST, error) && paths::read_file(path, text);
    std::remove(path.c_str());
    if (!there) {
        if (error->empty()) *error = "cannot read " + c.manifest;
        return false;
    }
    const auto fits = read_manifest(c, b, text, out);
    if (!fits) *error = fits.error();
    return fits.has_value();
}
}   // namespace

Done download(const Build& b, const std::string& path, std::function<void(uint64_t done, uint64_t total)> progress,
              const std::atomic<bool>* cancel, const component::Component& c, component::Manifest* manifest)
{
    klog::debug("dev-builds", "download: {} B, artifact {}, to {}", b.size, b.artifact, path);
    if (b.size > c.max_size) {
        klog::warn("dev-builds", "download refused: {} B is over the {} B limit", b.size, (unsigned long long)c.max_size);
        return std::unexpected("too large for " APP_NAME);
    }
    // Refused before anything is fetched (verify_file would, after).
    if (b.sha256.empty()) return std::unexpected(NO_DIGEST);
    if (b.kind != Kind::Release && !c.test_builds) return std::unexpected(RELEASES_ONLY);
#ifndef __SWITCH__
    const bool simulated = !sim(c).empty();
#else
    constexpr bool simulated = false;
#endif
    if (!simulated && !from_repository(b, c)) {
        klog::warn("dev-builds", "download refused: {} is not from {}", klog::url_label(b.url), c.repo);
        return std::unexpected("not a build of " + c.repo);
    }
    // A release says what it is before its file is fetched; an artifact's
    // manifest is in its zip.
    component::Manifest described;
    if (!c.manifest.empty() && !b.artifact) {
        std::string text;
        if (const auto got = manifest_of(c, b, &text); !got) return got;
        if (const auto fits = read_manifest(c, b, text, &described); !fits) {
            if (manifest) *manifest = described;
            return fits;
        }
    }
    // Why it stopped, written by the steps below.
    std::string why;
    std::string* const error = &why;
    // An artifact arrives as a zip next to the target, <app>.nro is taken out of it.
    const std::string file = b.artifact ? path + ".zip" : path;
    // Received into <file>.part; a download cut short leaves it, with what it
    // is of (<file>.part.json), and the next one of the same build goes on
    // from there.
    const std::string part = file + ".part", meta = part + ".json";
    const std::string identity = b.url + " " + std::to_string(b.size) + " " + b.sha256 + "\n";
    uint64_t resume_from = 0;
    {
        std::string kept;
        FILE* f = std::fopen(part.c_str(), "rb");
        if (f && paths::read_file(meta, kept) && kept == identity && std::fseek(f, 0, SEEK_END) == 0) {
            const long have = std::ftell(f);
            if (have > 0 && (uint64_t)have < b.size) resume_from = (uint64_t)have;
        }
        if (f) std::fclose(f);
        if (!resume_from) std::remove(part.c_str());
        klog::debug("dev-builds", "{} ({} B kept of {})", resume_from ? "resuming a download cut short" : "starting from the beginning", resume_from, b.size);
        std::string werr;
        if (!paths::atomic_write(meta, identity, &werr)) std::remove(meta.c_str());   // only loses the resume
    }
    bool ok;
#ifndef __SWITCH__
    if (simulated) {
        std::string content;
        ok = text::starts_with(b.url, "https://") && paths::read_file(b.url.substr(8), content);
        // A few steps, slow enough for the progress bar to be seen, and
        // for the smoke test to cancel one.
        for (int i = 1; ok && progress && i <= 8; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            if (cancel && cancel->load()) {
                if (error) *error = "cancelled";
                ok = false;
                break;
            }
            progress(content.size() * i / 8, content.size());
        }
        if (ok) {
            FILE* f = std::fopen(part.c_str(), resume_from ? "ab" : "wb");
            const std::string rest = resume_from < content.size() ? content.substr(resume_from) : "";
            ok = f && std::fwrite(rest.data(), 1, rest.size(), f) == rest.size();
            if (f && std::fclose(f) != 0) ok = false;
        }
        if (!ok && error && error->empty()) *error = "simulated: cannot read " + b.url;
    } else
#endif
    {
        std::string link = b.url;
        ok = true;
        if (b.artifact) {
            // The API answers with a short-lived signed link to the zip, on
            // another host: fetched without the token (asked again for a
            // resumed download, the last one has expired).
            // The token only ever goes to the API itself, whatever the list says.
            const bool api = text::starts_with(b.url, github_auth::API_ROOT);
            const std::string token = api ? github_auth::token() : "";
            const auto target = http::redirect(b.url, github_auth::api_headers(token));
            ok = target.has_value();
            if (ok) {
                link = *target;
                klog::debug("dev-builds", "signed link obtained for the artifact (host {})", klog::url_label(link).substr(0, klog::url_label(link).find('/')));
            } else {
                // A token without the Actions permission (an older sign-in) lists the
                // builds but is refused the download (403); a revoked one is
                // refused everything (401), and forgotten.
                const long status = target.error().status;
                github_auth::forget_if_revoked(status, token);
                if (error) {
                    *error = target.error().error;
                    if (status == 401 || status == 403) *error += ": GitHub refused the download, sign out of GitHub and sign in again";
                }
            }
        }
        const auto fetch_part = [&](uint64_t from) {
            const auto done = http::download(link, part, (size_t)b.size + 1, 600, progress, from, cancel);
            if (!done && error) *error = done.error().error;
            return done.has_value();
        };
        if (ok) ok = fetch_part(resume_from);
        // The part kept no longer matches what the server has (416), or the
        // server cannot resume it (libcurl stops before the 200 that starts
        // over is written): from the start, or every later attempt would stop
        // the same way.
        if (!ok && resume_from && error && http_logic::restart_resume(*error) && !(cancel && cancel->load())) {
            klog::info("dev-builds", "the part cannot be resumed ({}): from the start", *error);
            resume_from = 0;
            std::remove(part.c_str());
            ok = fetch_part(0);
        }
    }
    if (!ok) {
        // Cut short: what arrived is kept for the next attempt (nothing: nothing kept).
        FILE* f = std::fopen(part.c_str(), "rb");
        const bool some = f && std::fgetc(f) != EOF;
        if (f) std::fclose(f);
        klog::warn("dev-builds", "download stopped: {} (partial file {})", why, some ? "kept for the next attempt" : "dropped");
        if (!some) {
            std::remove(part.c_str());
            std::remove(meta.c_str());
        }
        return std::unexpected(why);
    }
    // Complete: checked whole, the part kept no more (a bad one would only fail again).
    if (const auto checked = verify_file(part, b.size, b.sha256); !checked) {
        why = checked.error();
        ok = false;
        klog::warn("dev-builds", "the download does not match its size or digest: {}", why);
    } else {
        klog::debug("dev-builds", "size and SHA-256 match");
    }
    std::remove(meta.c_str());
    if (ok) std::remove(file.c_str());   // left by an attempt cut short: FAT rename does not replace it
    if (ok && std::rename(part.c_str(), file.c_str()) != 0) {
        if (error) *error = "cannot rename the download";
        ok = false;
    }
    std::remove(part.c_str());
    if (ok && b.artifact) {
        if (!c.manifest.empty()) ok = manifest_in(c, b, file, path + ".json", &described, error);
        if (ok) ok = zip_read::extract(file, c.file, path, c.max_size, error);
        klog::debug("dev-builds", "zip extract: {}{}", ok ? "ok" : "failed: ", ok ? "" : why);
        // The zip's digest is GitHub's; the file's own is the manifest's.
        if (ok && !c.manifest.empty()) {
            if (const auto same = verify_file(path, described.size, described.sha256); !same) {
                why = c.file + ": " + same.error();
                ok = false;
                klog::warn("dev-builds", "the file does not match its manifest: {}", why);
            }
        }
    }
    if (ok) {
        if (const auto shape = verify_format(path, c.format); !shape) {
            why = shape.error();
            ok = false;
            klog::warn("dev-builds", "{} is not valid: {}", c.file, why);
        } else {
            klog::verbose("dev-builds", "the header of {} is valid", c.file);
        }
    }
    if (b.artifact) std::remove(file.c_str());
    if (!ok) {
        klog::warn("dev-builds", "download failed: {}", why);
        std::remove(path.c_str());
        if (manifest) *manifest = described;
        return std::unexpected(why);
    }
    klog::info("dev-builds", "download complete and verified: {}", path);
    if (manifest) *manifest = described;
    return {};
}

}   // namespace dev_builds
