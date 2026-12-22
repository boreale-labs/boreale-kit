// agent_release — a component's latest release, asked for without an account:
// the shared agent's, or that of any other component whose
// sheet (util/component.hpp) is given (the probe, an app's recovery module). The
// manifest next to the release's file (`boreale-link.json`) says its version, its
// contract with the app and its SHA-256. Deciding whether the release is worth
// installing is plain C++ (host-tested, tests/agent_release); the network half is
// agent_release_net.cpp. What is taken from a release goes in the shape
// sysmodule::bundled() reads (<dir>/<id>/exefs.nsp and version.txt), so it
// installs like the copy an app carries.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

#include "util/compat.hpp"
#include "util/component.hpp"
#include "util/dev_builds.hpp"
#include "util/sysmodule.hpp"

namespace agent_release
{

using Manifest = component::Manifest;

enum class Verdict
{
    Unknown,        // could not tell (offline, a manifest that cannot be read)
    NoRelease,      // nothing published yet
    UpToDate,       // what is installed, or carried and offered, is as new as the release, or the same build
    Newer,          // the release is to be had, and it has this build's contract
    Incompatible,   // newer, but it has another contract than this build's
};

// `installed`: what is on the SD card; `carried`: the copy this build carries.
// Only a version that follows the component's releases (its source, and no other
// channel) is compared with one: an agent an app built itself has the app's
// version, one from before has a version of unknown source, and one of main or of
// a pull request is not a release. For all of these the release is Newer: asked
// for, it is the way (back) to the releases.
Verdict decide(const component::Component& c, const sysmodule::State& installed, const sysmodule::Bundle& carried,
               const Manifest& release);

// <repository>/releases/latest/download/<manifest>, and the file of a version.
// For a component of another repository than the app's (its sheet names it).
std::string manifest_url(const component::Component& c);
std::string manifest_url(const component::Component& c, const std::string& version);   // of that release
std::string file_url(const component::Component& c, const std::string& version);

// The network half (agent_release_net.cpp). Both block: call them from a worker.
struct Check
{
    Verdict     verdict = Verdict::Unknown;
    Manifest    release;   // what the latest release is, when it could be read
    std::string error;     // why it could not be told (Unknown), in English
    // What goes with what (a component whose sheet has `compat`); not read when
    // that document could not be.
    compat::Matrix compat;
    // The newest release this app can take when the latest is not one: its own
    // manifest, read and compatible. The verdict stays the latest one's.
    bool           has_usable = false;
    Manifest       usable;
};
// Whether the app may propose this release by itself: newer, over nothing that was
// picked on purpose (a build of main or of a pull request stays until another is
// picked), and not the build that was left for the one installed
// (sysmodule::State::left). Asked for, a Newer release is always to be had.
bool unasked(const sysmodule::State& installed, const Check& check);

// Fetches the latest release's manifest and decides (see decide()), then what
// goes with what and, when the latest cannot be taken by this app (`running`, its
// version), the newest that can. The desktop simulation reads
// <APP>_SIM_AGENT_RELEASE, for every component: "1.2.0" (a release of that
// version, with the app's contract), "1.2.0:2" (with the contract 2), a file ending
// in ".json" (a compat document: its first agent is the latest release, each one
// has the protocols it says), "none" (no release published) or "offline".
Check check(const component::Component& c, const sysmodule::State& installed, const sysmodule::Bundle& carried,
            const std::string& running = "");
// Fetches the file of `release`, checks it against the manifest (size, SHA-256) and
// puts it in `dir`/<id>/ (component_install::stage): where sysmodule::bundled()
// reads a copy. "" when it went through, else why not, in English. `progress` (when
// set) gets the bytes received and the total, from the calling thread; `cancel`
// (when given), set by another thread, stops it ("cancelled").
std::string download(const component::Component& c, const Manifest& release, const std::string& dir,
                     std::function<void(uint64_t done, uint64_t total)> progress = nullptr,
                     const std::atomic<bool>* cancel = nullptr);
// What GitHub says of that release (its date, size, notes and page): false when it
// does not answer, or already answers another release than `release`.
bool details(const component::Component& c, const Manifest& release, dev_builds::Build* out);

}   // namespace agent_release
