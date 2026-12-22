// export_flow — the format picked, then the list exported (see export_flow.hpp).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/export_flow.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace export_flow
{

namespace
{
// The format asked, the one chosen last selected and remembered.
void pick_format(std::function<void(table_export::Format)> then)
{
    // In table_export::Format's order.
    const std::vector<std::string> labels = { kit_text::str("export/formats/0"), kit_text::str("export/formats/1"),
                                              kit_text::str("export/formats/2"), kit_text::str("export/formats/3") };
    const int last = std::clamp(kit_settings::get().export_format, 0, (int)labels.size() - 1);
    ui::pick(kit_text::str("export/title"), labels, last, [then = std::move(then)](int index) {
        klog::debug("export", "format {} picked", index);
        if (kit_settings::get().export_format != index) {
            kit_settings::get().export_format = index;
            ui::save_config();
        }
        then((table_export::Format)index);
    });
}

// On the write queue: `made` saved, and said.
void save(const char* what, const std::string& stem, table_export::Format format, const Made& made, const std::string& failed)
{
    if (!made.error.empty()) {
        klog::error("export", "{} not read: {}", what, made.error);
        ui::error(failed, made.error);
        return;
    }
    if (made.content.empty()) {
        klog::info("export", "{}: nothing to export", what);
        if (!made.nothing.empty()) ui::notify(made.nothing);
        return;
    }
    std::string err;
    const std::string path = table_export::save_text(made.content, table_export::extension(format), paths::exports_dir(), stem, &err);
    if (path.empty()) ui::error(failed, err);   // the log has it: save_text
    else ui::notify(kit_text::str("export/done", path));
}
}   // namespace

void choose(const char* what, const std::string& stem, std::function<table_export::Table()> make)
{
    pick_format([what, stem, make = std::move(make)](table_export::Format format) {
        const table_export::Table t = make();
        klog::info("export", "{} asked as {}: {} row(s)", what, table_export::extension(format), t.rows.size());
        // Encoded (a PDF, a zip for XLSX) and written off the UI thread.
        ui::write_later(what, [what, stem, format, t, failed = kit_text::str("export/failed")]() {
            save(what, stem, format, Made{ .content = table_export::render(t, format), .nothing = {}, .error = {} }, failed);
        });
    });
}

void choose_made(const char* what, const std::string& stem, std::function<Made(table_export::Format)> make)
{
    pick_format([what, stem, make = std::move(make)](table_export::Format format) {
        klog::info("export", "{} asked as {}", what, table_export::extension(format));
        ui::write_later(what, [what, stem, format, make, failed = kit_text::str("export/failed")]() {
            save(what, stem, format, make(format), failed);
        });
    });
}

}   // namespace export_flow
