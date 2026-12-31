// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/registry_flow.hpp"

#include "action/link_seal_flow.hpp"
#include "action/shared_bell_logic.hpp"
#include "kit_app.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace registry_flow
{

void write(const std::string& version, int publish)
{
    const std::string nro = app::self_path(), file = shared_bell_logic::app_file(paths::sd_root());
    klog::debug("registry", "version {}, publish {}", version, publish);
    ui::write_later("Boréale registry", [version, nro, publish, file]() {
        std::string before;
        // A file that could not be read is not a missing one: writing over it would erase it.
        if (!paths::read_file(file, before) && paths::exists_or_pending(file)) {
            klog::warn("registry", "{} could not be read, left as it is", file);
            return;
        }
        const std::string text = shared_bell_logic::app_text(version, nro, before, publish, true);
        if (text.empty()) {
            klog::verbose("registry", "{} unchanged ({} bytes)", file, before.size());
            return;
        }
        std::string why = "cannot make its folder";
        if (!paths::ensure_dir(file.substr(0, file.rfind('/'))) || !paths::atomic_write(file, text, &why))
            klog::error("registry", "{} not saved: {}", file, why);
        else
            klog::info("registry", "{} written ({} -> {} bytes)", file, before.size(), text.size());
    }, file);
}

void start(const std::string& version, int publish)
{
    write(version, publish);
    ui::settle_writes(shared_bell_logic::app_file(paths::sd_root()));
    link_seal_flow::settle();
}

}   // namespace registry_flow
