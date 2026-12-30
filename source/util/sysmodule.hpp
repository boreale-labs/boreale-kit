// sysmodule — an app's optional sysmodules on the SD card, installed, updated,
// put back and removed by the app that carries them (PlayGuard's recovery
// module and the shared agent; any Boréale app that carries the agent). Each one
// lives in atmosphere/contents/<program id>/ (exefs.nsp, flags/boot2.flag to
// start it at boot, toolbox.json for the sysmodule managers, version.txt); the
// app carries a copy of each in its romfs and installs, updates (the previous
// one goes back when the new one does not start, and is kept beside it when it
// does), puts back or removes them.
// version.txt is "key=value" lines: version, commit, sha256 (of the exefs.nsp it
// is about, nothing in it counts for another file), and since the versions are
// compared: source, whose numbers `version` follows (AGENT_SOURCE, or the id of
// the app that built the copy), channel ("release", "main", "pr" or "commit"),
// date (of the commit it was built from, "2026-12-22T09:00:31Z", UTC: what tells
// which of two builds of main came later, nothing else about a commit does; the
// day the build itself was made when only that is known, which is later),
// and left, the SHA-256 of the build this one was put back in place of (on
// purpose, or because that one did not start), which is not proposed again unless
// asked for (unasked()). A reader skips the keys it does not know. One without a
// source is from before: its version is known, not whose it is. Two more lines
// come with a module that is numbered on its own, apart from the app's releases:
// protocol, the contract it has with the app (the manifest's), and takes_over,
// the source whose numbers it followed before. Its number names the module: two
// copies of the same number are the same one, whatever their bytes.
// No UI and no console calls: host-tested (tests/sysmodule) on a fake SD
// card; starting and stopping a module is the app's (its console service).
// The app describes its modules (`Module`); the kit knows the shared agent's
// program id (AGENT_TID).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace sysmodule
{

// The shared agent's program id (in the range homebrew sysmodules use).
inline constexpr uint64_t AGENT_TID = 0x4200000000504741ULL;

// The `source` of an agent numbered by boreale-link's own releases, whichever
// app installed it.
inline constexpr const char* AGENT_SOURCE = "boreale-link";
// The `channel` of a release, and of a build of main: its version is the last
// release's before it, so it comes after that one and before the next.
inline constexpr const char* CHANNEL_RELEASE = "release";
inline constexpr const char* CHANNEL_MAIN = "main";

struct Module
{
    const char* name;      // "agent": the romfs folder and the app's i18n keys
    uint64_t    tid;       // program id
    bool        resident;  // stays running (can be started and stopped now)
    const char* title;     // toolbox.json's name
};

std::string dir(const std::string& sd_root, const Module& m);     // <root>/atmosphere/contents/<tid>

// A copy that can be installed: an exefs.nsp and what its version.txt says.
struct Bundle
{
    bool        present = false;
    std::string nsp;       // its path
    std::string version, commit, sha256;
    std::string source, channel;
    std::string date;           // "" when not known
    bool        back = false;   // previous(): installing it goes back, on purpose
    std::string left;           // version_txt(): see State::left
    int         protocol = 0;   // the contract with the app; 0 when not said
    std::string takes_over;     // not "": numbered on its own, after this source's numbers
};
// The copy the app carries: <bundle_dir>/<name>/exefs.nsp and version.txt. One
// that names no source was built by the app, with its version (APP_ID); one that
// names no channel is a release.
Bundle bundled(const std::string& bundle_dir, const Module& m);

// What is on the SD card.
struct State
{
    bool        installed = false;   // exefs.nsp
    bool        at_boot   = false;   // flags/boot2.flag
    bool        backup    = false;   // exefs.nsp.bak: an update not confirmed yet
    std::string sha256;              // of exefs.nsp, "" when not installed
    std::string version;             // from version.txt ("" when installed by hand)
    std::string source, channel;     // the same ("" too when an app from before them installed it)
    std::string commit;              // the same
    std::string date;                // the same
    std::string left;                // the same: the SHA-256 of the build left for this one, "" when none was
    int         protocol = 0;        // the same: its contract with the app, 0 when not said
    std::string takes_over;          // the same
};
State state(const std::string& sd_root, const Module& m);
// The SHA-256 of a file, for what only says what is there: read and hashed once,
// then again only when its size or its date changed (a screen asks each time it
// appears; a module of a few MB takes more than 100 ms on a console). What is
// about to be installed is read for real, never through here. False when it
// cannot be read. Any thread.
bool file_sha256(const std::string& file, std::string* out);
// Whoever changes such a file calls this, before and after: a copy of the same
// size within the card's 2-second dates would not show.
void forget_files();
// Fills what a version.txt says of the file `s` is about (s.sha256): nothing when
// there is none, or when it is about another file.
void read_note(const std::string& path, State* s);

// The version the last update replaced (exefs.nsp.previous, version.txt.previous),
// as a copy to install: the one in place then becomes the previous one. Not
// present when there is none. Its version, source and channel are "" when they
// were not known.
Bundle previous(const std::string& sd_root, const Module& m);

// Whether a channel is the releases' (one from before the line is): its version
// compares with another of the same source.
bool is_release(const std::string& channel);

// What the screen offers.
enum class Offer
{
    None,      // nothing to do (up to date, or not in this build and not installed)
    Install,   // not installed, the app carries it
    Update,    // installed, and the copy the app carries takes its place
};
// Versions are compared, not checksums: two of the same source by their number
// (the app's own build of the same version counts, its number does not tell two
// builds apart). A build of main takes its place in that line: after the release
// it names, before the next one, and after another of the same version only when
// both say their date and its is later; when nothing proves the carried copy
// newer, what is there stays. Never over a build of a pull request or of a commit
// found by hand, which stays until another is picked, nor over an agent of another
// source, except that the agent's own numbers take over from an app's build. What is on the
// card without a source (from before, or by hand) is not compared: the carried
// copy is offered, once, since installing it writes its source.
Offer offer(const State& s, const Bundle& b);
// Whether the app may propose `b` by itself (at start-up, in the bell): what
// offer() says, but never the build this one was put back in place of. A screen
// opened to choose a version goes on showing it.
bool unasked(const State& s, const Bundle& b);

// Applied, or why not.
using Applied = std::expected<void, std::string>;

// An install that went through.
struct Installed
{
    // Set when the module is in place but toolbox.json or version.txt could
    // not be written (its version then unknown: the install is offered again).
    std::string warning;
};

// Copies the bundled module in: exefs.nsp.new (checked against the bundle's
// SHA-256), the installed one moved to exefs.nsp.bak (its version.txt copied to
// version.txt.bak), the new one in place; toolbox.json and version.txt written;
// boot2.flag created on a first install (an update keeps the choice). With
// `keep_backup` the .bak stays until confirm() or rollback() (the agent: until
// it is seen running); without, it is confirmed at once. Installing previous()
// notes the build it leaves (State::left).
[[nodiscard]] std::expected<Installed, std::string> install(const std::string& sd_root, const Module& m, const Bundle& b,
                                                            bool keep_backup);
// The new module works: the backup becomes the previous version (see previous()),
// in place of the one kept before; the same build installed again keeps that one.
void confirm(const std::string& sd_root, const Module& m);
// Puts exefs.nsp.bak back in place, with its version.txt, where the build that
// did not work is noted (State::left). An error when there is none.
[[nodiscard]] Applied rollback(const std::string& sd_root, const Module& m);

[[nodiscard]] Applied set_at_boot(const std::string& sd_root, const Module& m, bool on);
// Removes the module's whole folder, the previous version with it.
[[nodiscard]] Applied uninstall(const std::string& sd_root, const Module& m);

std::string toolbox_json(const Module& m);
// The version.txt that goes with a copy (no source or channel line when unknown).
std::string version_txt(const Bundle& b);

// Updating a module that stays running (the agent), as steps the caller
// carries out one by one, saying each time whether it went through: asked to
// stop cleanly, stopped, swapped (the previous one kept), started, seen
// answering (the agent: a Hello accepted within 10 s), then the backup is kept as the previous version.
// When the new one does not start or answer, it is stopped, the previous one
// put back and started again.
enum class Step
{
    Shutdown,   // ask it to leave the broker (bl:link's Shutdown)
    Stop,
    Swap,       // install(keep_backup)
    Start,
    Check,      // it answers
    StopNew,    // the new one did not answer: stopped (whether it runs or not)
    Restore,    // rollback()
    Restart,    // the previous one started again
    Confirm,    // confirm()
    Done,       // updated
    RolledBack, // not updated: the previous one is back (and runs again when it ran)
    Failed,     // not updated, and the previous one could not be put back or started
};
Step first_step(bool running);
Step next_step(Step done, bool ok, bool was_running);
const char* step_name(Step s);
bool step_final(Step s);

}   // namespace sysmodule
