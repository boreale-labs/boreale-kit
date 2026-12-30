// component_logic — what the Components screens say of each component (the
// shared agent, the probe, an app's own module) and what they offer: from what
// is on the SD card, the copy the app carries, and what the last check of its
// releases found. Also that check's answers, kept from one run to the next
// (cache/components.json), so the screen opens on them without the network.
// No UI and no console call: host-tested (tests/component_logic).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <map>
#include <string>
#include <vector>

#include "util/agent_release.hpp"
#include "util/compat.hpp"
#include "util/component.hpp"
#include "util/dev_builds.hpp"
#include "util/sysmodule.hpp"

namespace component_logic
{

// What a check found of a component's releases.
struct Known
{
    bool                read = false;      // `release` says what the latest one is
    bool                none = false;      // nothing is published yet
    component::Manifest release;
    bool                detailed = false;  // `build` is that release as GitHub lists it: its date, notes, page
    dev_builds::Build   build;
    compat::Matrix      compat;            // what goes with what, when it could be read
    bool                has_usable = false;   // `usable` is the newest release this app can take, the latest not being one
    component::Manifest usable;
};

struct Cache
{
    std::string                  checked;   // "YYYY-MM-DD" of the last check that got an answer
    std::map<std::string, Known> found;     // by component::key()
    std::string                  text;      // the file read: the keys this version does not know are written back
    bool                         newer = false;   // a later version's file: read as absent, never written over
};

constexpr int CACHE_SCHEMA = 1;

// `components`: those whose answers are read, each checked against its sheet; one that is malformed is left out.
Cache       decode(const std::string& text, const std::vector<component::Component>& components);
std::string encode(const Cache& cache, const std::vector<component::Component>& components);

// What is known of a component when a screen shows it.
struct Facts
{
    component::Component component;
    std::string          app_version;   // this app's
    sysmodule::State     installed;
    sysmodule::Bundle    carried;     // the copy the app carries
    sysmodule::Bundle    previous;    // the one kept beside it
    Known                known;
    bool                 running = false;           // a module that stays running
    bool                 restart_pending = false;   // in place, but the console still runs the one before it
};

enum class Status
{
    NotInstalled,
    Installed,      // nothing better to say: its releases were never read
    UpToDate,
    Update,         // a newer one is to be had
    TestBuild,      // a build of main or of a pull request, and the app comes with none newer
    Restart,        // it takes effect at the next start of the console
    Incompatible,   // the latest release, or the one installed, cannot be used by this app, and no other is to be had
};

// What the page's main button does.
enum class Main
{
    Check,
    Install,
    Update,
    Restart,
    UpdateApp,
};

// Where the version offered comes from.
enum class From
{
    None,
    Carried,
    Release,
};

// A release this app cannot use, and why.
struct Held
{
    std::string    version;   // "" for none
    compat::Answer why;
};

struct View
{
    Status      status = Status::NotInstalled;
    Main        main = Main::Check;
    From        from = From::None;
    std::string version;            // the one offered, as version_label() names it (Incompatible: the one held)
    component::Manifest release;    // From::Release: its manifest
    // The latest release when this app cannot use it (the one offered is then an
    // older one), or the one installed when this app is behind it.
    Held        held;
    bool        held_installed = false;   // `held` is the one installed
    bool        to_releases = false;   // the one offered is the way back from a test build
    bool        set_aside = false;  // it was left for the one installed (put back, or it did not start)
    // Worth a word nobody asked for (the bell, the colour of a tile): an update
    // that unasked() allows, or a restart to do.
    bool        attention = false;
};
View view(const Facts& f);

// How this app and the version on the SD card go together, as far as what is known
// says: false when nothing does (a test build, a version nobody describes).
bool installed_answer(const Facts& f, compat::Answer* out);
// How this app and the version offered go together.
compat::Answer offered_answer(const Facts& f, const View& v);

// The component's releases, newest first, and whether this app can use each:
// at most `limit`, the one installed always among them. Empty when the document
// that says it was not read.
struct Release
{
    std::string    version;
    compat::Answer answer;
    bool           installed = false;
};
std::vector<Release> releases(const Facts& f, size_t limit);

// Whether a check is due at start-up: once a day, and only when wanted.
bool check_due(const Cache& cache, const std::string& today, bool daily);

// "0.5.0" for a release, "main 9c20e4d", "PR 9c20e4d" or "9c20e4d" for a build
// of another channel; "" when nothing says which version it is.
std::string version_label(const std::string& version, const std::string& channel, const std::string& commit);

// The versions a page shows side by side (on the card, running, kept, offered):
// two of the same label that are not the same file get their commit, short, so
// that they can be told apart. In the order given.
struct Shown
{
    std::string label, sha256, commit;
};
std::vector<std::string> tell_apart(const std::vector<Shown>& shown);

// Whether `b` is the build on the SD card: a release by the checksum of its
// file, another by its commit (a release of the same commit is another build).
bool is_installed(const sysmodule::State& s, const dev_builds::Build& b);

}   // namespace component_logic
