// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/pack_keep_flow.hpp"

#include <mutex>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "action/component_flow.hpp"
#include "app_id.h"
#include "kit_settings.hpp"
#include "ui/ui.hpp"
#include "util/component.hpp"
#include "util/klog.hpp"
#include "util/pack_keep.hpp"
#include "util/paths.hpp"

namespace pack_keep_flow
{

namespace
{
bool is_dir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
}   // namespace

void sync()
{
    const bool on = kit_settings::get().pack_keep;
    // The folders of the app's modules, from the SD card's root.
    std::vector<std::string> modules;
    for (const component_flow::Entry* e : component_flow::entries()) {
        const component::Component& c = component_flow::chosen(*e);
        if (c.place == component::Place::Module) modules.push_back("/" + component::folder_on_card(c));
    }
    klog::verbose("pack_keep", "sync, wanted {}, {} module(s) followed", on, modules.size());
    ui::in_background("pack keep", [on, modules = std::move(modules), root = paths::sd_root()]() {
        // One at a time: two changes of a component in a row read and write the same file.
        static std::mutex one;
        const std::lock_guard<std::mutex> lock(one);
        std::vector<std::string> wanted = pack_keep::own_paths(APP_ID);
        std::string base = root;
        if (!base.empty() && base.back() == '/') base.pop_back();
        // A module that is not installed has nothing to keep: its line goes with it.
        for (const std::string& m : modules) {
            if (is_dir(base + m))
                wanted.push_back(m);
            else
                klog::verbose("pack_keep", "{}: not on the card, not listed", m);
        }
        std::string err;
        const pack_keep::Done done = pack_keep::sync(on, APP_ID, wanted, &err);
        if (done.outcome == pack_keep::Done::Outcome::Failed)
            klog::warn("pack_keep", "the pack installer's list was not updated ({})", err);
        else if (done.outcome == pack_keep::Done::Outcome::Written)
            klog::info("pack_keep", "the pack installer's list: {} line(s) added, {} removed", done.added, done.removed);
        else
            klog::debug("pack_keep", "the pack installer's list: nothing to change (installer on the card: {})", pack_keep::tool_found());
    });
}

}   // namespace pack_keep_flow
