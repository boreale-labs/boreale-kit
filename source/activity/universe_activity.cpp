// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/universe_activity.hpp"

#include <algorithm>
#include <functional>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/prefs.hpp>
#include <aurore/cadran/util/text.hpp>

#include "app_id.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/launcher.hpp"
#include "util/paths.hpp"
#include "view/server_card.hpp"

namespace
{
constexpr const char* SITES_FILE = AURORE_ASSET("boreale/sites.json");

const char* icon_of(const std::string& key)
{
    const bool games   = key == "pulka" || key == "bivouac";
    const bool servers = key == "lantern" || key == "bridge";
    const bool guard   = key == "playguard";
    const bool house   = key == "ha";
    if (games) return "gamepad";
    if (servers) return "server";
    if (guard) return "shield";
    if (house) return "home";
    return "globe";
}
}   // namespace

void UniverseActivity::onContentAvailable()
{
    std::vector<boreale_apps_logic::App> apps = boreale_apps_logic::installed(paths::sd_root());
    std::erase_if(apps, [](const boreale_apps_logic::App& app) { return app.self; });
    std::string text;
    paths::read_file(SITES_FILE, text);
    // The language chosen in the app, else the console's.
    const std::string chosen = ui::prefs().language;
    this->groups = sites::read(text, chosen == "system" ? aurore::Application::getLocale() : chosen);
    klog::info("universe", "opened: {} other homebrew(s), {} group(s) of sites", apps.size(), this->groups.size());
    if (this->groups.empty()) klog::warn("universe", "no sites to list: {} absent or not read", SITES_FILE);

    ui::batch_layout(this->list, [&]() {
        if (!apps.empty()) this->add_heading(kit_text::str("universe/here"));
        for (const boreale_apps_logic::App& app : apps) this->add_homebrew(app);
        for (const sites::Group& group : this->groups) {
            if (!group.title.empty()) this->add_heading(group.title);
            for (const sites::Site& site : group.sites) this->add_site(site);
        }
        // The focus needs one.
        if (this->list->getChildren().empty())
            this->add_line("globe", {}, kit_text::str("signin/back"), []() { aurore::Application::popActivity(); });
    });
    if (aurore::View* first = this->list->getDefaultFocus()) aurore::Application::giveFocus(first);
}

void UniverseActivity::add_heading(const std::string& title)
{
    auto* heading = new aurore::Label();
    cadran::kit::set_kicker(heading, title);
    heading->setMarginTop(this->list->getChildren().empty() ? 0 : 14);
    heading->setMarginBottom(10);
    this->list->addView(heading);
}

void UniverseActivity::add_homebrew(const boreale_apps_logic::App& app)
{
    Shown shown{ app.name, "", "", "" };
    // Its site's words and address, when it has one.
    for (const sites::Group& group : this->groups)
        for (const sites::Site& site : group.sites)
            if (site.key == app.module) shown = { app.name, site.about, site.state, site.url };
    const std::string under = app.version.empty() ? std::string() : kit_text::str("universe/version", app.version);
    this->add_line("gamepad", shown, under, [module = app.module, name = app.name, nro = app.nro]() {
        klog::debug("universe", "homebrew {} pressed (nro '{}', can launch {})", module, nro, launcher::can_launch());
        if (!nro.empty() && launcher::can_launch() && launcher::launch_nro(nro)) {
            aurore::Logger::info("universe: opens {} ({})", module, nro);
            aurore::Application::quit();   // hbloader starts it as soon as the app exits
            return;
        }
        ui::info(kit_text::str("universe/open_manual", name));
    });
}

void UniverseActivity::add_site(const sites::Site& site)
{
    const Shown shown{ site.name, site.about, site.state, site.url };
    this->add_line(icon_of(site.key), shown, site.about, [shown]() {
        klog::debug("universe", "code of {} enlarged", shown.url);
        // Its own dialog: the caption is the address without the counter's part.
        aurore::Box* code = cadran::kit::qr(sites::tracked(shown.url, APP_ID), 280, shown.about.empty() ? shown.name : shown.about,
                                            text::short_url(shown.url), 560);
        auto* body = new aurore::Box(aurore::Axis::COLUMN);
        body->setAlignItems(aurore::AlignItems::CENTER);
        body->setPadding(28, 24, 28, 24);
        body->addView(code);
        auto* dialog = new aurore::Dialog(body);
        dialog->addButton(aurore::getStr("hints/ok"), []() {});
        dialog->open();
    });
}

void UniverseActivity::add_line(const char* icon, const Shown& shown, const std::string& under, std::function<void()> press)
{
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(12, 18, 12, 18);
    row->setMarginBottom(10);
    row->addView(cadran::kit::icon(icon, 22, "cadran/teal"));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(14);
    server_card::add_label(words, shown.name.empty() ? under : shown.name, cadran::kit::TEXT_LEAD, "cadran/text");
    if (!shown.name.empty() && !under.empty()) server_card::add_label(words, under, cadran::kit::TEXT_META, "cadran/text2", 2);
    row->addView(words);
    if (!shown.state.empty()) {
        aurore::Box* pill = cadran::kit::pill(shown.state, "cadran/text3");
        pill->setMarginLeft(12);
        row->addView(pill);
    }
    row->registerClickAction([press = std::move(press)](aurore::View*) {
        aurore::sync(press);
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    row->getFocusEvent()->subscribe([this, shown](aurore::View*) { this->show(shown); });
    this->list->addView(row);
}

void UniverseActivity::show(const Shown& shown)
{
    this->side->clearViews(true);
    if (shown.url.empty()) return;
    aurore::Box* code = cadran::kit::qr(sites::tracked(shown.url, APP_ID), 250, shown.name, text::short_url(shown.url), 356);
    this->side->addView(code);
    server_card::add_label(this->side, kit_text::str("universe/scan"), cadran::kit::TEXT_META, "cadran/text3", 12)
        ->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
}
