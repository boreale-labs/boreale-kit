// The network half of component_install.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/component_install.hpp"

#include <cstdio>

#include "util/klog.hpp"
#include "util/paths.hpp"

namespace component_install
{

std::expected<sysmodule::Bundle, std::string> fetch(const component::Component& c, const dev_builds::Build& b, const std::string& dir,
                                                    std::function<void(uint64_t done, uint64_t total)> progress,
                                                    const std::atomic<bool>* cancel, component::Manifest* manifest)
{
    if (c.place == component::Place::Self) return std::unexpected("the app is not staged");
    klog::info("component", "{}: fetching {} ({})", c.id, b.kind == dev_builds::Kind::Release ? b.version : b.commit, channel_of(b.kind));
    if (!paths::ensure_dir(dir)) return std::unexpected("cannot create " + dir);
    // Beside the copy already there, which stays until this one is checked.
    const std::string   file = dir + "/" + c.id + ".new";
    component::Manifest m;
    const auto          got = dev_builds::download(b, file, std::move(progress), cancel, c, &m);
    if (manifest) *manifest = m;
    if (!got) return std::unexpected(got.error());
    auto staged = stage(c, m, channel_of(b.kind), file, dir, b.date);
    if (!staged) {
        klog::warn("component", "{}: not staged: {}", c.id, staged.error());
        std::remove(file.c_str());
    }
    return staged;
}

}   // namespace component_install
