// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/lantern_find_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <atomic>
#include <memory>
#include <utility>
#include <vector>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "kit_text.hpp"
#include "lantern_kit/platform.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace lantern_find_flow
{
namespace
{
void choose(const std::vector<lantern_kit::Found>& found, std::function<void(const Picked&)> picked)
{
    std::vector<std::string> names, details, icons;
    for (const lantern_kit::Found& f : found) {
        names.push_back(f.name.empty() ? text::short_url(f.url) : f.name);
        details.push_back(text::short_url(f.url));
        icons.emplace_back("server");
    }
    ui::pick(kit_text::str("server/found_title"), names, 0, [found, picked = std::move(picked)](int i) {
        const lantern_kit::Found& f = found[(size_t)i];
        klog::info("lantern", "server {} of {} picked", i + 1, found.size());
        picked({ f.name, f.url });
    }, false, details, icons);
}
}   // namespace

void find(std::function<void(const Picked&)> picked)
{
    if (ui::refuse_read_only()) return;
    klog::info("lantern", "looking for servers on the network");
    auto            cancel = std::make_shared<std::atomic<bool>>(false);
    aurore::Dialog* dialog = ui::dialog(kit_text::str("server/finding"));
    ui::add_cancel(dialog, [cancel]() { *cancel = true; });
    dialog->open();
    ui::in_background("Lantern servers", [cancel, dialog, picked = std::move(picked)]() {
        std::string                           why;
        const std::vector<lantern_kit::Found> found = lantern_kit::find_servers(&why);
        if (why.empty()) klog::info("lantern", "{} server(s) on the network", found.size());
        else klog::warn("lantern", "the network could not be searched: {}", why);
        aurore::sync([cancel, dialog, picked, found, why]() {
            if (*cancel) {
                klog::info("lantern", "search cancelled");
                return;   // the dialog is closed already
            }
            dialog->close([picked, found, why]() {
                if (!why.empty()) return ui::error(kit_text::str("server/find_failed"), why);
                if (found.empty()) return ui::info(kit_text::str("server/find_none"));
                choose(found, picked);
            });
        });
    });
}

void type(const std::string& url, std::function<void(const server_address::Address&)> typed)
{
    ui::prompt_text(kit_text::str("server/address_header"), url.empty() ? "https://" : url, 1024, [typed = std::move(typed)](const std::string& text) {
        const server_address::Address address = server_address::read(text);
        klog::debug("lantern", "address typed: {}{}", address.url.empty() ? "refused" : address.lan ? "home network" : "Internet",
                    address.plain ? ", without encryption" : "");
        if (address.url.empty()) return ui::error(kit_text::str("server/https_only"));
        if (address.public_plain) return ui::info(kit_text::str("clear/server_public"));
        typed(address);
    });
}

}   // namespace lantern_find_flow

#endif   // the Lantern SDK
