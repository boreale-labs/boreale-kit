// The update check made for all the Boréale homebrews (see updates_for_all.hpp).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/updates_for_all.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#include "action/boreale_apps_logic.hpp"
#include "action/shared_bell_logic.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace updates_for_all
{

namespace
{
std::atomic<bool> s_running{ false };

void run(const update::Result& own)
{
    const std::string file = boreale_apps_logic::updates_file(paths::sd_root());
    std::string text;
    paths::read_file(file, text);
    const auto now = (int64_t)std::time(nullptr);
    if (!boreale_apps_logic::updates_due(text, now)) {
        klog::debug("updates", "all-apps check not due ({} bytes in {})", text.size(), file);
        return;
    }
    klog::info("updates", "checking the newest releases of the installed Boreale apps");
    const auto began = std::chrono::steady_clock::now();
    std::vector<std::pair<std::string, std::string>> latest;
    if (own.verdict != update::Verdict::Unknown && own.verdict != update::Verdict::NoRelease)
        latest.emplace_back(shared_bell_logic::MODULE, own.latest.version);
    else
        klog::debug("updates", "own release not known (verdict {})", (int)own.verdict);
    for (const boreale_apps_logic::App& app : boreale_apps_logic::installed(paths::sd_root())) {
        if (app.self || app.repo.empty()) {
            klog::verbose("updates", "app {}: skipped ({})", app.module, app.self ? "self" : "no repository");
            continue;
        }
        const std::string version = update::latest_of(app.repo);
        klog::debug("updates", "app {}: latest '{}', installed '{}'", app.module, version.empty() ? "unknown" : version, app.version);
        if (!version.empty()) latest.emplace_back(app.module, version);
    }
    // Offline: were it kept, no homebrew would ask again for a day.
    if (latest.empty() && own.verdict == update::Verdict::Unknown) {
        klog::warn("updates", "all-apps check not kept: no server answered");
        return;
    }
    const std::string out = boreale_apps_logic::updates_text(text, latest, now);
    if (out.empty()) {
        klog::debug("updates", "{} left as it is: written by a newer version", file);
        return;
    }
    std::string why;
    if (!paths::ensure_dir(file.substr(0, file.rfind('/'))) || !paths::atomic_write(file, out, &why)) {
        klog::error("updates", "{} not written: {}", file, why.empty() ? "no folder" : why);
        return;
    }
    klog::info("updates", "newest releases of {} app(s) kept for all in {} ms", latest.size(),
               std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
}
}   // namespace

void check(const update::Result& own)
{
    if (s_running.exchange(true)) {
        klog::debug("updates", "all-apps check already under way");
        return;
    }
    run(own);
    s_running = false;
}

}   // namespace updates_for_all
