// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/message_settings_activity.hpp"

#include <format>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/util/safe_text.hpp>

#include "action/message_flow.hpp"
#include "core/local_time.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using message_settings::Settings;
using rich_message::Display;

namespace
{
constexpr Display ALL[] = { Display::LIST, Display::BRIEF, Display::BANNER, Display::POSTER };
constexpr int     FIRST_HOUR = 6, LAST_HOUR = 23;

std::string text_of(Display d)
{
    switch (d) {
        case Display::LIST:   return kit_text::str("messages/show_list");
        case Display::BRIEF:  return kit_text::str("messages/show_brief");
        case Display::BANNER: return kit_text::str("messages/show_banner");
        case Display::POSTER: break;
    }
    return kit_text::str("messages/show_poster");
}
std::string more_of(Display d)
{
    switch (d) {
        case Display::LIST:   return kit_text::str("messages/show_list_text");
        case Display::BRIEF:  return kit_text::str("messages/show_brief_text");
        case Display::BANNER: return kit_text::str("messages/show_banner_text");
        case Display::POSTER: break;
    }
    return kit_text::str("messages/show_poster_text");
}
int64_t posix_now()
{
    u64 now = 0;
    time_local_now(&now, nullptr);
    return (int64_t)now;
}
std::string hour(int minute) { return std::format("{:02}:{:02}", minute / 60, minute % 60); }
}   // namespace

MessageSettingsActivity::MessageSettingsActivity(Service s) : service(std::move(s))
{
    service.name = safe_text::clean(service.name, 128, false);
}

MessageSettingsActivity::~MessageSettingsActivity() = default;

void MessageSettingsActivity::onContentAvailable()
{
    klog::info("messages", "message settings opened: views {}", service.views ? (*service.views ? "on" : "off") : "not asked for");
    root->setPadding(10, 72, 32, 72);   // a screen's margins, as the other screens have
    this->build();
}

void MessageSettingsActivity::build(const std::string& focus)
{
    const Settings&                s = message_flow::settings();
    const message_settings::Server server = s.of(service.server);
    std::vector<std::pair<const char*, const char*>> icons;
    auto* column = new aurore::Box(aurore::Axis::COLUMN);
    column->setAlignItems(aurore::AlignItems::STRETCH);

    const auto header = [column](const std::string& title) {
        auto* h = new aurore::Header();
        h->setTitle(title);
        column->addView(h);
    };
    const auto add = [column, &icons](aurore::DetailCell* cell, const char* id, const char* icon) {
        cell->setId(id);
        column->addView(cell);
        icons.emplace_back(id, icon);
    };
    const auto note = [column](const std::string& text) {
        aurore::Label* l = server_card::add_label(column, text, cadran::kit::TEXT_META, "cadran/text3", 6);
        l->setMarginLeft(16);
        l->setMarginRight(16);
        l->setMarginBottom(12);
    };
    const auto toggle = [this, &add](const char* id, const char* icon, const char* key, bool on, std::function<void(message_settings::Server&, bool)> put) {
        auto* cell = new aurore::BooleanCell();
        cell->init(kit_text::str(key), on, [this, id, put](bool now) {
            klog::info("messages", "setting {}: {}", id, now);
            if (!message_flow::change([key = service.server, put, now](Settings& all) { put(all.servers[key], now); }))
                ui::refuse(kit_text::str("messages/settings_newer"));
            aurore::sync(ui::guarded(this->alive, [this, id]() { this->build(id); }));
        });
        add(cell, id, icon);
    };
    const auto value = [this, &add](const char* id, const char* icon, const char* key, const std::string& now, std::function<void()> run) {
        auto* cell = new aurore::DetailCell();
        cell->setText(kit_text::str(key));
        cell->setDetailText(now);
        cell->registerClickAction([this, run = std::move(run)](aurore::View*) {
            aurore::sync(ui::guarded(this->alive, run));
            return true;
        });
        add(cell, id, icon);
    };

    header(service.name);
    toggle("mst_allowed", "bell", "messages/set_allowed", server.allowed, [](auto& x, bool on) { x.allowed = on; });
    if (server.allowed) {
        value("mst_most", "eye", "messages/set_most", text_of(server.most), [this]() { this->pick_most(); });
        toggle("mst_badge", "tag", "messages/set_badge", server.badge, [](auto& x, bool on) { x.badge = on; });
        toggle("mst_sound", "wave", "messages/set_sound", server.sound, [](auto& x, bool on) { x.sound = on; });
        toggle("mst_important", "alert", "messages/set_important", server.important, [](auto& x, bool on) { x.important = on; });
    } else {
        note(kit_text::str("messages/set_off_note"));
    }
    if (service.views && service.share_views) {
        auto* cell = new aurore::BooleanCell();
        cell->init(kit_text::str("messages/set_views"), *service.views, [this](bool on) { this->ask_views(on); });
        add(cell, "mst_views", "check");
        note(kit_text::str("messages/set_views_note"));
    }
    header(kit_text::str("messages/set_all"));
    value("mst_summary", "calendar", "messages/set_summary",
          s.summary == message_settings::NO_SUMMARY ? kit_text::str("messages/set_no") : kit_text::str("messages/set_from", hour(s.summary)),
          [this]() { this->pick_summary(); });
    const bool quiet = s.quiet(posix_now());
    value("mst_quiet", "moon", "messages/set_quiet",
          kit_text::str(!quiet ? "messages/set_no" : s.quiet_until == message_settings::FOR_EVER ? "messages/quiet_on" : "messages/quiet_tomorrow"),
          [this]() { this->pick_quiet(); });
    note(kit_text::str("messages/set_all_note"));

    cadran::List(column, column).apply(icons);
    const bool mine = ui::has_focus(this) || !aurore::Application::getCurrentFocus();
    ui::batch_layout(root, [this, column]() {
        root->clearViews(true);
        root->addView(column);
    });
    if (!mine) return;
    aurore::View* to = focus.empty() ? nullptr : column->getView(focus);
    if (!to) to = column->getDefaultFocus();
    if (to) aurore::Application::giveFocus(to);
}

void MessageSettingsActivity::pick_most()
{
    std::vector<std::string> names, details;
    const Display            now = message_flow::settings().of(service.server).most;
    int                      at = 0;
    for (Display d : ALL) {
        if (d == now) at = (int)names.size();
        names.push_back(text_of(d));
        details.push_back(more_of(d));
    }
    ui::pick(kit_text::str("messages/set_most"), names, at, ui::guarded(this->alive, [this](int i) {
        klog::info("messages", "shown at most: {}", rich_message::name(ALL[i]));
        if (!message_flow::change([key = service.server, d = ALL[i]](Settings& s) { s.servers[key].most = d; }))
            ui::refuse(kit_text::str("messages/settings_newer"));
        this->build("mst_most");
    }), true, details);
}

void MessageSettingsActivity::pick_summary()
{
    std::vector<std::string> names{ kit_text::str("messages/set_no") };
    const int                now = message_flow::settings().summary;
    int                      at = 0;
    for (int h = FIRST_HOUR; h <= LAST_HOUR; h++) {
        if (now >= h * 60 && now < (h + 1) * 60) at = (int)names.size();
        names.push_back(kit_text::str("messages/set_from", hour(h * 60)));
    }
    ui::pick(kit_text::str("messages/set_summary"), names, at, ui::guarded(this->alive, [this](int i) {
        const int minute = i == 0 ? message_settings::NO_SUMMARY : (FIRST_HOUR + i - 1) * 60;
        klog::info("messages", "summary: {}", minute);
        if (!message_flow::change([minute](Settings& s) { s.summary = minute; })) ui::refuse(kit_text::str("messages/settings_newer"));
        this->build("mst_summary");
    }));
}

void MessageSettingsActivity::pick_quiet()
{
    const int64_t until = message_flow::settings().quiet_until;
    const int64_t now = posix_now();
    const int     at = until == message_settings::FOR_EVER ? 2 : until > now ? 1 : 0;
    ui::pick(kit_text::str("messages/set_quiet"), { kit_text::str("messages/set_no"), kit_text::str("messages/quiet_tomorrow"), kit_text::str("messages/quiet_on") }, at,
             ui::guarded(this->alive, [this, now](int i) {
        const LocalTime t = ui::local_now();
        const int64_t   midnight = now + 86400 - (t.hour * 3600 + t.minute * 60 + t.second);
        const int64_t   to = i == 0 ? 0 : i == 1 ? midnight : message_settings::FOR_EVER;
        klog::info("messages", "do not disturb until {}", to);
        if (!message_flow::change([to](Settings& s) { s.quiet_until = to; })) ui::refuse(kit_text::str("messages/settings_newer"));
        this->build("mst_quiet");
    }));
}

// Named and asked on its own: it is the account's, and the server's people see it.
void MessageSettingsActivity::ask_views(bool on)
{
    const auto back = ui::guarded(this->alive, [this]() { this->build("mst_views"); });
    const auto send = ui::guarded(this->alive, [this, on]() {
        if (std::exchange(this->asking, true)) return;
        klog::info("messages", "saying what was seen: {}", on);
        ui::in_background("Messages seen", [this, weak = ui::Weak(alive), share = service.share_views, on]() {
            std::string why;
            const bool  ok = share(on, &why);
            aurore::sync(ui::guarded(weak, [this, ok, why, on]() {
                this->asking = false;
                if (ok) service.views = on;
                else {
                    klog::warn("messages", "the agreement was not changed: {}", why);
                    ui::error(kit_text::str("messages/set_views_failed"), why);
                }
                this->build("mst_views");
            }));
        });
    });
    if (!on) return send();   // stopping is never held back
    ui::confirm(kit_text::str("messages/views_ask") + "\n\n" + kit_text::str("messages/views_text", service.name), kit_text::str("messages/views_yes"), send, back);
}
