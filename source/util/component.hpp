// component — what the update engine needs to know of each thing it can put on
// the console: the app itself, the shared agent, a module that acts at boot (an
// app's recovery module), the console probe. One sheet each: the repository and
// the workflow that build it, the artifact and the release files that carry it,
// the manifest that describes a build, where it goes on the SD card and the
// contracts it has with the app. dev_builds (main, pull requests, releases),
// agent_release (the latest release, no account) and component_install (the SD
// card) all take a sheet; none of them knows a component by name.
//
// The kit has the sheets of what every app shares (the app, the agent, the
// probe); an app writes the one of a module of its own.
//
// The manifest (schema 1) is a JSON file next to the build, in its release and in
// its artifact: "name", "version", "protocol" (the contract), "protocols" (the
// agent's: "relay", the same number, and "ipc"), "sha256" (of the one file, for
// the readers from before "files"), "kit", "commit" and "files" (one entry per
// console: "platform", "name", "size", "sha256"). Which releases go together,
// for the agent, is util/compat's. Plain C++, host-tested (tests/component).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>

#include "util/sysmodule.hpp"

namespace component
{

// Where a component goes on the SD card.
enum class Place
{
    Self,     // the running .nro (dev_build_flow, rollback_flow)
    Module,   // a sysmodule's folder (util/sysmodule)
    File,     // a file of its own (util/component_install)
};

// What the file must look like, whatever its digest says.
enum class Format
{
    Nro,   // "NRO0" at 0x10
    Nsp,   // an exefs: "PFS0" at 0
};

struct Component
{
    std::string id;         // "agent": its folder among the copies (a module's name too), its cache's name
    std::string repo;       // "boreale-labs/boreale-link"; "" the app's own (kit_app.hpp)
    std::string workflow;   // the workflow whose runs build it ("ci.yml")
    // Its artifacts are "<artifact_head>-<version>-<ref>-<commit>-<artifact_tail>".
    std::string artifact_head, artifact_tail;
    std::string file;       // its file, in a release and in an artifact ("boreale-link.nsp")
    std::string manifest;   // the manifest's file name ("boreale-link.json"); "" when it has none (the app)
    std::string platform = "switch";   // its entry in the manifest's "files"
    Format      format = Format::Nro;
    uint64_t    max_size = 0;          // a file, or an artifact's zip, larger than this is not one
    // The contract this app has with it (the manifest's "protocol": bl:link's for
    // the agent, the proof's format for a recovery module). 0: none is asked for.
    int         contract = 0;
    // The agent's second contract, with an app that opens a session of its own
    // with it (the manifest's "protocols.ipc": AGENT_PROTOCOL, PlayGuard's).
    // 0: this app has none.
    int         ipc = 0;
    // The document that says which of its releases go with which of the app's
    // (util/compat); "" when there is none.
    std::string compat;
    // Whose numbers its versions follow (version.txt's source=).
    std::string source;
    // Not "": its versions are its own, not its repository's release tags, and
    // go up only when it changes; they followed this source's numbers before.
    std::string takes_over;

    Place             place = Place::Self;
    sysmodule::Module module{ "", 0, false, "" };   // Place::Module
    // Place::File: the file and the note of what it is, from the SD card's root.
    std::string sd_file, sd_note;

    bool developer_only = false;   // shown and installed in developer mode only, a release included
    // Builds of main and of pull requests may be installed (always in developer
    // mode). Off, the engine lists its releases only and refuses anything else.
    bool test_builds = false;
    // It runs while the console starts: a bad build cannot be tried first, and
    // may keep the app that would put the previous one back out of reach.
    bool at_boot = false;
};

// The app as built for one console: "<app>.nro" and its "-nro" artifact for
// the Switch, "<app>-switch2.nro" and "-switch2-nro" for the Switch 2.
Component app_for(bool switch2);
// The running app: the one of the console this build is for (never the other's,
// which would replace the running .nro with one that cannot start).
const Component& app();
// The shared agent, for an app that speaks `relay` (BL_RELAY_PROTOCOL) and, with
// a session of its own, `ipc` (AGENT_PROTOCOL; 0 without one).
Component agent(int relay, int ipc = 0);
// The console probe, for the Switch or for the Switch 2.
Component probe(bool switch2);
// Whether `c` goes on this model of console: what is one's is not offered on
// the other. Not for Place::Self, the app's two builds sharing one sheet.
bool for_console(const Component& c, bool switch2);

// Whether an artifact of this name holds `c`.
bool is_artifact(const std::string& name, const Component& c);

// Which builds a screen may offer.
enum class Channel
{
    Release,
    Main,
    PullRequest,
};
// version.txt's channel=: "release", "main", "pr".
const char* channel_name(Channel channel);
bool channel_open(const Component& c, Channel channel, bool developer_mode);
// Whether installing from `channel` needs the warning and the way back on a PC
// (folder_on_card) said first: a build nobody released, which runs at boot.
bool needs_warning(const Component& c, Channel channel);
// The folder (a module) or the file to remove from the SD card on a PC, from its
// root: "atmosphere/contents/4200000000504741". "" for the app.
std::string folder_on_card(const Component& c);

// Its name in what is kept about it: its id, and the console it is for when
// that is not the Switch ("agent", "probe", "probe-switch2").
std::string key(const Component& c);

// The file that keeps its list of builds, in paths::cache_dir().
std::string cache_name(const Component& c);

// The manifest's "schema" this version reads.
constexpr int MANIFEST_SCHEMA = 1;
constexpr size_t MAX_MANIFEST = 16 * 1024;
// The "ipc" of the agents whose manifest has no "protocols" (0.3.0 and before).
constexpr int IPC_BEFORE_PROTOCOLS = 3;

struct Manifest
{
    std::string version;        // "1.2.0": the release's, or the last one before a build of main or of a pull request
    int         protocol = 0;   // the contract it has; 0 when it names none
    int         ipc = 0;        // the agent's second one ("protocols.ipc"); 0 when it names none
    std::string sha256;         // of the component's file: 64 lower-case hex digits
    std::string kit;            // the boreale-kit commit it was built with (informative)
    std::string commit;         // the commit it was built from, full; "" in the manifests from before it
    uint64_t    size = 0;       // of the component's file; 0 when not said (the same)
};

// Reads the manifest of a build of `c`: false when it is another component's, when
// it has no file for c.platform, when a required field (version, sha256, and
// each protocol `c` has a contract for) is missing or malformed, or when its "schema"
// is newer than MANIFEST_SCHEMA (a missing one is 1). A field it does not know is
// ignored.
bool parse_manifest(const std::string& json, const Component& c, Manifest* out);

// How this app and a build with these contracts go together: they need the same ones.
enum class Fit
{
    Yes,
    AppFirst,   // the build is ahead: the app must be updated before it
    TooOld,     // the build is behind this app
};
Fit fit(const Component& c, int protocol, int ipc);
// Whether this app and a build of this manifest understand each other.
bool compatible(const Component& c, const Manifest& m);

}   // namespace component
