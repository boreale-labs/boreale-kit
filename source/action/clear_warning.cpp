// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/clear_warning.hpp"

#include <utility>

#include <aurore.hpp>

#include "bl_net.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/clear_link.hpp"
#include "util/klog.hpp"

namespace clear_warning
{
namespace
{
// The host of "host:port" as clear_link writes it, without the brackets.
std::string host_of(const std::string& endpoint)
{
    if (endpoint.starts_with("[")) return endpoint.substr(1, endpoint.find(']') - 1);
    return endpoint.substr(0, endpoint.rfind(':'));
}

// 1 local, 0 public, -1 not resolved; `then` on the UI thread.
void judge(const std::string& host, std::function<void(int)> then)
{
    ui::in_background("Address", [host, then = std::move(then)]() {
        const int local = bl_net_host_local(host.c_str());
        klog::debug("clear", "host judged: {}", local == 1 ? "local network" : local == 0 ? "public" : "not resolved");
        if (ui::quitting()) return;
        aurore::sync([local, then]() { then(local); });
    });
}
}   // namespace

void server(const std::string& url, std::function<void(bool)> accepted)
{
    const std::string endpoint = clear_link::endpoint(url);
    if (endpoint.empty()) return klog::warn("clear", "no plain address to ask about");
    judge(host_of(endpoint), [url, endpoint, accepted = std::move(accepted)](int local) {
        if (local == 0) {
            klog::info("clear", "plain HTTP not offered: the server is on the Internet");
            return ui::info(kit_text::str("clear/server_public"));
        }
        klog::info("clear", "asking before a server is reached without encryption");
        aurore::Dialog* dialog = ui::dialog(kit_text::str("clear/server_ask", endpoint));
        dialog->addButton(kit_text::str("clear/refuse"), []() { klog::info("clear", "refused"); });
        dialog->addButton(kit_text::str("clear/once"), [url, accepted]() {
            clear_link::accept_once(url);
            accepted(false);
        });
        dialog->addButton(kit_text::str("clear/always_server"), [url, accepted]() {
            clear_link::accept_once(url);   // at once: the file says it from the next read
            accepted(true);
        });
        dialog->open();
    });
}

void broker(const std::string& host, std::function<void()> accepted)
{
    judge(host, [accepted = std::move(accepted)](int local) {
        klog::info("clear", "asking before a broker is used without TLS ({})", local == 0 ? "public" : "local or unknown");
        aurore::Dialog* dialog = ui::dialog(kit_text::str(local == 0 ? "clear/broker_public" : "clear/broker_ask"));
        dialog->addButton(kit_text::str("clear/refuse"), []() { klog::info("clear", "refused"); });
        dialog->addButton(kit_text::str("clear/always"), [accepted]() { accepted(); });
        dialog->open();
    });
}

}   // namespace clear_warning
