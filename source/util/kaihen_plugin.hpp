// kaihen_plugin — the shared agent as a kaiHEN plugin on the SD card (Switch 2),
// where there is no Atmosphère to run it as a sysmodule: kaihen/plugins/<name>/
// with <name>.nso and toolbox.json. kaiHEN starts it at its launch unless
// flags/manual.flag is there: set_at_boot(false) writes it. An app carries a copy in its romfs
// (tools/carry_agent.py --switch2). Starting and stopping it is
// util/kaihen_session.hpp.
//
// Several apps may carry it: what is offered is compared as the Switch's
// sysmodules are (sysmodule::offer: version, then the date of the commit), so
// that an app never puts its older copy over a newer one another app installed.
// No UI and no console calls: host-tested (tests/kaihen_plugin).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include "util/sysmodule.hpp"

namespace kaihen_plugin
{

// The folder's name, which kaiHEN lists it under.
inline constexpr const char* AGENT = "boreale-link";
// The notices of what the plugin's cards on the screen are made of, when the copy has them.
inline constexpr const char* LICENSES = "sw2-notify-lib-LICENSES.md";

std::string dir(const std::string& sd_root, const std::string& name);

// The copy the app carries: <bundle_dir>/<name>.nso, toolbox.json and
// version.txt. `nsp` is the .nso's path.
sysmodule::Bundle bundled(const std::string& bundle_dir, const std::string& name);

// What is on the card: installed, sha256, whether kaiHEN starts it (at_boot)
// and what its version.txt says.
sysmodule::State state(const std::string& sd_root, const std::string& name);

// Install, update (the carried copy takes the place of the one there) or
// nothing: up to date, not carried, or what is there is newer.
sysmodule::Offer offer(const sysmodule::State& s, const sysmodule::Bundle& b);

// Copies the carried plugin in (the .nso checked against its SHA-256 before it
// takes the old one's place). A first install is started with kaiHEN; an
// update leaves that choice as it was. False with `error` set when it did not.
bool install(const std::string& sd_root, const std::string& name, const sysmodule::Bundle& b, std::string* error);
// Whether kaiHEN starts it on its own, at its next launch or reload. False with
// `error` set when it did not, or when the plugin is not on the card.
bool set_at_boot(const std::string& sd_root, const std::string& name, bool on, std::string* error);
// Removes the plugin's whole folder.
bool remove(const std::string& sd_root, const std::string& name, std::string* error);

}   // namespace kaihen_plugin
