// component_install — from a build that was downloaded and checked to the SD
// card. stage() puts it with its version.txt in the shape of a copy the app
// carries (sysmodule::bundled()), whatever channel it came from; a module then
// goes in as any copy does (sysmodule_flow, or sysmodule::install for one that
// acts at boot), a component that is a file of its own through install_file().
// Files only, host-tested (tests/component_install); fetch() (dev_builds'
// download, then stage()) is in component_install_net.cpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <string>

#include "util/component.hpp"
#include "util/dev_builds.hpp"
#include "util/sysmodule.hpp"

namespace component_install
{

// version.txt's channel= for a build of this kind: "release", "main", "pr", or
// "commit" for one found by its commit.
const char* channel_of(dev_builds::Kind kind);

// The version.txt that goes with a copy of `c` taken from `channel`. `date`: when
// it was built (sysmodule: never before its commit), "" when not known.
std::string version_txt(const component::Component& c, const component::Manifest& m, const std::string& channel,
                        const std::string& date = "");

// Moves `file` (checked against `m` already, on the same file system) to
// <dir>/<id>/ with its version.txt, and returns the copy: exefs.nsp for a
// module, the component's own file name otherwise. The file it held before goes.
std::expected<sysmodule::Bundle, std::string> stage(const component::Component& c, const component::Manifest& m,
                                                    const std::string& channel, const std::string& file, const std::string& dir,
                                                    const std::string& date = "");

// The copy of `c` staged in `dir`, its file hashed again: what stage() returned,
// for whoever downloaded it another way (agent_release::download).
std::expected<sysmodule::Bundle, std::string> staged(const component::Component& c, const std::string& dir);

// What is on the SD card, for a module or a file (nothing for the app: it knows
// its own version).
sysmodule::State state(const std::string& sd_root, const component::Component& c);

// A component that is a file (Place::File): copied in its place, checked against
// its SHA-256 first, with the note of what it is; removed with that note.
[[nodiscard]] sysmodule::Applied install_file(const std::string& sd_root, const component::Component& c, const sysmodule::Bundle& b);
[[nodiscard]] sysmodule::Applied remove_file(const std::string& sd_root, const component::Component& c);

// Downloads the build `b` (dev_builds::download: every check there) and stages it
// in `dir`. Blocking. `manifest` (when given) says what the build is, refused
// (dev_builds::OTHER_CONTRACT) or not.
std::expected<sysmodule::Bundle, std::string> fetch(const component::Component& c, const dev_builds::Build& b, const std::string& dir,
                                                    std::function<void(uint64_t done, uint64_t total)> progress = nullptr,
                                                    const std::atomic<bool>* cancel = nullptr,
                                                    component::Manifest* manifest = nullptr);

}   // namespace component_install
