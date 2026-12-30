// component_flow — the parts of Boréale that are updated apart from the app:
// the shared agent, the console probe (developer mode), and what an app adds of
// its own (PlayGuard's recovery module). The app gives the list (set()); the two
// screens (activity/components_activity.hpp, activity/component_activity.hpp),
// the check of the releases, once a day at start-up when it is wanted or asked
// for, the news in the bell, and every change (install, update, go back, another
// version, remove, restart) are the same in every app. What is said and offered
// is decided in action/component_logic; what is downloaded and checked is
// util/agent_release (a release, no account) and util/component_install (a build
// of main or of a pull request, developer mode).
//
// Only what component_logic calls `attention` is ever said unasked (the bell,
// the colour of a tile): never a version the user went back from, nor one that
// did not start, nor anything over a test build.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "action/component_logic.hpp"
#include "action/dev_build_flow.hpp"
#include "util/component.hpp"
#include "util/listeners.hpp"
#include "util/settings_lines.hpp"

namespace component_flow
{

// The same component for another console (the probe): one sheet each, the first
// chosen being entry.component's.
struct Variant
{
    std::string          name;   // "Switch 2"
    component::Component component;
};

// What the app reads of a component's contract, in words: for the page of a
// version it cannot use. Unset: said in general terms.
struct Contract
{
    std::string                       name;       // "Proof written"
    std::function<std::string(int)>   value;      // "Format 3"
    std::string                       reads;      // "Checks formats 1 and 2"
    std::string                       why;        // what would not work, and what to do first
};

struct Entry
{
    component::Component component;
    const char*          icon = "chip";                 // a Cadran icon
    std::string          title;                         // "Boréale agent"
    std::function<std::string(const std::string& version)> named;   // "Agent 0.5.0", in a sentence ("" unset: title and version)
    std::string          not_installed;                 // "Not installed" ("" : the kit's)
    std::string          about;                         // what it is for: a sentence or two
    std::function<std::string(const std::string& installed)> update_note;   // what updating does (unset: the kit's)
    std::string          restart_note;                  // what the restart does (at_boot; "": the kit's)
    std::string          remove_text;                   // what removing it does ("": the kit's)
    Contract             contract;
    std::vector<Variant> variants;                      // more than one: the page lets choose

    // The copy the app carries (unset: none).
    std::function<sysmodule::Bundle()> carried;
    // In place, but the console still runs the one before it, whose version goes
    // in `active` ("" when not known). Unset: until the app is closed, for a
    // module that runs at boot and was changed.
    std::function<bool(std::string* active)> restart_pending;
    // The file and the commit of that one, to tell it from another of the same
    // number (unset, or "": not known).
    std::function<component_logic::Shown()> active_build;
    // Whether a change may go on now (a PIN to enter…), asked once, before the
    // download: false stops it, the app having said why. Unset: allowed.
    std::function<bool()> allowed;
    // A change worth the app's history: agent_manage_flow::Hooks::record's words.
    std::function<void(const char* what)> record;
};

// The kit's two entries: the agent (the app's agent_manage_flow::hooks() do the
// rest), and the probe for the console it runs on, the other to be chosen.
Entry agent_entry();
Entry probe_entry();

// What the app shows under the list, on the same screen (what its agent checks by
// itself): short settings, made each time the screen reads itself again. One that
// does not apply is not there, nor the title with none left.
struct More
{
    std::string           title;
    settings_lines::Lines lines;
};
void set_more(std::function<More()> make);
More more();

// The app's list, once at start-up and in the order of the screen; again when the
// language changes.
void set(std::vector<Entry> entries);
// Those to show now: one that is for developers only in developer mode.
std::vector<const Entry*> entries();
const Entry* find(const std::string& id);
// Its sheet, the variant chosen.
const component::Component& chosen(const Entry& e);
void choose_variant(const std::string& id, size_t index);

// What is known of it now: the SD card read again (a file read before is not
// hashed twice), the last check's answer. UI thread.
component_logic::Facts facts(const Entry& e);
// The versions on the card, running and kept, in this order, two of the same
// number told apart by their commit ("" where there is none).
std::vector<std::string> told_apart(const Entry& e, const component_logic::Facts& f);
// The version its console runs until it restarts ("" when not known).
std::string active_version(const Entry& e);

// Told (UI thread) after a check and after each change. The screens build their
// lines again: not to be told from within a line's own action (More).
Listeners& changes();

// The screens. `id`: straight to that one's page.
void open();
void open(const std::string& id);

// Checks the releases of every entry shown. Asked for (`quiet` false): says that
// it does and, when nothing answered, why. Quiet: says nothing.
void check(bool quiet);
bool checking();
// "2026-12-22", the last check that got an answer ("" for none).
std::string last_checked();
// At start-up (ui::app_hooks' also_at_start): the bell brought up to date, then
// the day's check when "check every day" is on.
void at_start();

// One line on a component, as the list says it, and its colour's theme key: for
// an app's own tile or line.
std::string summary(const Entry& e, const char** color = nullptr);
// How many have something to say (component_logic::View::attention).
int attention();
// Why the release `version` cannot be used and what to do first, in a sentence
// or two; "" when it can.
std::string why_held(const Entry& e, const std::string& version, const compat::Answer& why);
// The same in a few words, for a line of its own ("Needs PlayGuard 1.6.0"), and
// what is said of one that can be used; the colour's theme key.
std::string answer_text(const compat::Answer& a, const char** color = nullptr);
// Why `m` cannot be used: the contract it has, the app's, its checksum.
std::vector<dev_build_flow::Target::Refusal::Fact> contract_facts(const Entry& e, const component::Manifest& m);
// Its installed version in a few words ("0.5.0", "main 9c20e4d", "unknown version").
std::string version_text(const sysmodule::State& s);

// The changes, each asked from its page. One at a time (a second is told it is
// busy); how it went is said, then changes() told.
void install(const std::string& id);       // the version offered (component_logic::View)
void install_build(const std::string& id, const dev_builds::Build& b);   // one picked in the list
void go_back(const std::string& id);       // to the one kept beside it, once confirmed
void remove(const std::string& id);        // once confirmed
void start_or_stop(const std::string& id);
void set_at_boot(const std::string& id, bool on);
void restart_console();                    // once confirmed
// The builds of it that can be picked (action/dev_build_flow).
void choose_version(const std::string& id);
bool busy();

}   // namespace component_flow
