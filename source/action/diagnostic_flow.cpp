// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/diagnostic_flow.hpp"
#include "kit_text.hpp"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include <aurore.hpp>

#include "ui/ui.hpp"
#include "util/diagnostics.hpp"
#include "util/klog.hpp"

namespace diagnostic_flow
{

namespace
{
bool s_building = false;
// Those who asked while one was being built: they get the same report.
std::vector<std::function<void(const std::string&)>> s_waiting;
}

void build(std::function<void(const std::string&)> done)
{
    if (s_building) {
        klog::debug("diagnostic", "report: one is already being built, {} other(s) waiting", s_waiting.size());
        if (done) s_waiting.push_back(std::move(done));
        return;
    }
    s_building = true;
    // The app's lines and some of its sections touch what only the UI thread may.
    const auto snap = std::make_shared<const diagnostic::Snapshot>(diagnostic::snapshot());
    klog::debug("diagnostic", "report: building in the background ({} line(s), {} section(s) from the app, {} of them left to make)",
                snap->header_lines.size(), snap->sections.size(),
                std::ranges::count_if(snap->sections, [](const diagnostic::Part& p) { return p.make != nullptr; }));
    ui::notify(kit_text::str("dev/report_building"));
    if (done) s_waiting.push_back(std::move(done));
    ui::in_background("diagnostic report", [snap]() {
        std::string report = diagnostic::build_report(*snap);
        aurore::sync([report = std::move(report)]() {
            s_building = false;
            klog::verbose("diagnostic", "report: built, {} byte(s), {} caller(s)", report.size(), s_waiting.size());
            auto waiting = std::move(s_waiting);
            s_waiting.clear();
            for (const auto& waiter : waiting) waiter(report);
        });
    });
}

}   // namespace diagnostic_flow
