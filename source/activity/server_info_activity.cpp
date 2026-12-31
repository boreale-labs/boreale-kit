// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/server_info_activity.hpp"

#include <algorithm>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using server_space::Got;

ServerInfoActivity::ServerInfoActivity(Service s) : service(std::move(s)) { server_space::sanitize(&service.server); }

void ServerInfoActivity::onContentAvailable()
{
    klog::info("server", "server screen opened: logo {}, key checked {}", !service.server.logo.empty(), service.server.key_checked);
    ui::set_visible(head, false);   // the card says it all
    this->fill();
    this->load();
}

void ServerInfoActivity::load()
{
    if (!service.load || this->loading) return;
    this->loading = true;
    klog::debug("server", "asking the server who it is");
    ui::in_background("Server", [this, weak = ui::Weak(alive), load = service.load]() {
        Reply reply = load();
        server_space::sanitize(&reply.server);
        aurore::sync(ui::guarded(weak, [this, reply = std::move(reply)]() {
            this->loading = false;
            this->last    = reply.got;
            this->detail  = reply.detail;
            this->suspended = reply.suspension;
            if (reply.got == Got::OK) klog::debug("server", "server's page up to date");
            else klog::warn("server", "server not read again: {}", server_space::name(reply.got));
            // Never less than what was known.
            if (reply.got == Got::OK && !reply.server.name.empty()) service.server = reply.server;
            this->fill();
        }));
    });
}

void ServerInfoActivity::add_detail(aurore::Box* card, const std::string& title, const std::string& value, const char* icon)
{
    if (!value.empty()) server_card::line(card, icon, title, value, 520);
}

void ServerInfoActivity::fill()
{
    const server_space::Server& s = service.server;
    // A new answer rebuilds the lines: the focus stays on the one it was on.
    size_t focus = 0;
    for (size_t i = 0; i < side->getChildren().size(); i++)
        if (side->getChildren()[i] == aurore::Application::getCurrentFocus()) focus = i;

    ui::batch_layout(main, [&]() {
        main->clearViews(true);
        main->addView(server_card::card(s));
        if (this->last != Got::OK) {
            const server_card::Outcome how = server_card::outcome_of(this->last, s.name, this->detail, this->suspended);
            server_card::add_label(main, how.title + " · " + kit_text::str("server/stale"), cadran::kit::TEXT_NOTE, "cadran/amber", 12);
            if (!how.reason.empty())
                server_card::add_label(main, kit_text::str("account/suspended_why", how.reason), cadran::kit::TEXT_NOTE, "cadran/text", 6);
            if (!how.until.empty()) server_card::add_label(main, how.until, cadran::kit::TEXT_META, "cadran/text3", 4);
        }
        auto* details = new cadran::Card();
        details->setMarginTop(18);
        this->add_detail(details, kit_text::str("server/address"), s.address, "globe");
        this->add_detail(details, kit_text::str("server/software"), s.software, "server");
        this->add_detail(details, kit_text::str("server/key"), s.key, "key");
        main->addView(details);
    });

    side->clearViews(true);
    const auto add = [this](const server_card::Action& a) { side->addView(server_card::action(a, this->alive)); };
    if (service.open_account) add({ "user", kit_text::str("account/title"), kit_text::str("server/account_text"), service.open_account });
    if (service.open_messages)
        add({ "bell", kit_text::str("messages/title"),
              service.unread > 0 ? kit_text::str("messages/unread", service.unread) : kit_text::str("server/messages_text"), service.open_messages });
    if (!s.website.empty())
        add({ "phone", kit_text::str("server/website"), kit_text::str("server/website_text"),
              [url = s.website]() { ui::qr_dialog(kit_text::str("server/website_scan"), url); } });
    if (this->last != Got::OK)
        add({ "refresh", kit_text::str("signin/retry"), "", [this]() { this->load(); } });
    if (side->getChildren().empty())   // the focus needs one
        add({ nullptr, kit_text::str("signin/back"), "", []() { aurore::Application::popActivity(); } });
    aurore::Application::giveFocus(side->getChildren()[std::min(focus, side->getChildren().size() - 1)]);
}
