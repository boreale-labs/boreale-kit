// dev_build_flow — Help & diagnostics › Developer › Install another build: lists the last
// releases, the last commits of main and the open pull requests
// (util/dev_builds.hpp), downloads the one picked, checks it, puts it in
// place of the running .nro and restarts the app on it through hbloader.
// The list is kept (memory and cache/dev_builds.json) and shown at once for
// ten minutes; Ⓧ fetches it again, a bar on the screen showing the way.
// Find a build looks for the build of any pull request or commit. Its
// screens: activity/dev_builds_activity.hpp (the list) and
// activity/dev_build_activity.hpp (one build, before it is installed).
// A component's page opens the same two screens on that component's builds
// (action/component_flow: a Target says what differs).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "util/component.hpp"
#include "util/dev_builds.hpp"

namespace dev_build_flow
{

// The running .nro from the SD card root ("/switch/<id>/<id>.nro"),
// and as a path for the C library; "" when unknown (not started through
// hbloader).
std::string nro_sd_path();
std::string nro_file();

// What the two screens are about: the app, or the component whose page opened them.
struct Target
{
    component::Component component = component::app();
    std::string          name;   // "Boréale agent"; "" for the app
    std::string          note;   // under the list: what installing from it does
    // Whether a build is the one installed; the version installed, when it is a release's ("" if not).
    std::function<bool(const dev_builds::Build&)>        installed;
    std::function<std::string()>                         version;
    std::function<std::string(const dev_builds::Build&)> replaces;   // on a build's page: what installing it does
    // The build kept from before (its name in `label`), and going back to it, once asked.
    std::function<bool(std::string* label)> previous;
    std::function<void()>                   go_back;
    std::function<void(const dev_builds::Build&)> install;   // already chosen on its page
    // What the page says of a build refused for its contract (its manifest): a
    // component's only, an app has no contract with itself.
    struct Refusal
    {
        struct Fact
        {
            std::string name, value;
            const char* color = "cadran/text";
        };
        std::string       title;   // the page's headline
        std::vector<Fact> facts;
        std::string       text;    // what would happen, and what to do first
        bool              app_first = true;   // the button updates the app; false: there is nothing to update it for
    };
    std::function<Refusal(const dev_builds::Build&, const component::Manifest&)> refusal;
};
// The one the screens show now.
const Target& target();

// The app's builds. `force`: fetch the list even when the one kept is fresh.
void open(bool force = false);
// A component's.
void open(const Target& about, bool force = false);

// Fetches the list again, without a word when a list or a download is
// already under way (the list's screen, while a build's checks run).
void refresh();
// Fetches it again because it was asked (Ⓧ).
void fetch_again();

// For the list's screen:
// Whether `b` is the installed build. The app's: a release by its version (when this
// one is a release build), a commit of main or of a pull request by its commit.
bool installed(const dev_builds::Build& b);
// "Release 1.2.0", "· pre-release" after it for one.
std::string release_text(const dev_builds::Build& b);
// Now, in POSIX seconds (on desktop, PLAYSHELF_SIM_NOW when set).
int64_t now();
// How long ago `iso` was: "just now", "12 min ago", "5 h ago", "3 d ago" ("" when malformed).
std::string age_text(const std::string& iso);
// A commit's or a pull request's subject without its Conventional Commits
// prefix ("chore(main): release 1.3.0" -> "Release 1.3.0"); its commit
// when it has none.
std::string subject(const dev_builds::Build& b);
// "Release 1.2.0", "main · abc1234 · 2026-10-09 12:03", "PR #38 · Subject · abc1234"…
std::string label(const dev_builds::Build& b);
// The installed build in `all` (a commit of main or of a pull request), or null.
const dev_builds::Build* running_build(const std::vector<dev_builds::Build>& all);
// "List checked 3 min ago." ("List checked just now." under a minute), for `cache`.
std::string checked_text(const dev_builds::Cache& cache);
// Shows `b` (its date, checks and notes) with Install, which asks for the PIN
// when one is set, then installs it.
// `newer`: it came after the running build.
void choose(const dev_builds::Build& b, bool newer = false);
// Why a build could not be listed, found or installed, `error` in the user's
// language when it is one of dev_builds' refusals (no digest, another contract…).
std::string error_text(const std::string& error);
// Installs `b`, shown on its page (target().install).
void install_shown(const dev_builds::Build& b);
// The app's: asks for the PIN when one is set, then installs `b` (already
// confirmed: the update screen's Update in place).
void install_now(const dev_builds::Build& b);
// Signs in to GitHub, then lists the builds again.
void sign_in();
// Asks to go back to the build kept from before (the app's: rollback_flow, then
// the PIN when one is set, then goes back to it).
void go_back();
// Find a build: asks for a pull request's number or a commit, looks for its
// build, then shows it (choose()).
void find();

}   // namespace dev_build_flow
