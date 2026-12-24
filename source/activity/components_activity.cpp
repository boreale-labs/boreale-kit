// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/components_activity.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/component_flow.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace
{
void section(aurore::Box* column, const std::string& title)
{
    auto* h = new aurore::Header();
    h->setTitle(title);
    h->setMarginBottom(8);
    if (!column->getChildren().empty()) h->setMarginTop(24);
    column->addView(h);
}
}   // namespace

ComponentsActivity::~ComponentsActivity()
{
    if (listening) component_flow::changes().unlisten(listening);
}

void ComponentsActivity::onContentAvailable()
{
    klog::info("component", "components screen opened");
    listening = component_flow::changes().listen([this]() { this->fill(); });
    this->fill();
    // Never checked yet: asked now, so the screen has something to say.
    if (component_flow::last_checked().empty()) component_flow::check(true);
}

// Back from a component's page, or from the console's sleep.
void ComponentsActivity::onResume()
{
    this->fill();
}

void ComponentsActivity::fill()
{
    // The lines are built again: the focus stays on the one it was on.
    std::string focus;
    aurore::View* focused = aurore::Application::getCurrentFocus();
    for (aurore::View* v = focused; v; v = v->getParent())
        if (v->getParent() == nullptr || !v->getId().empty()) {
            focus = v->getId();
            break;
        }
    const bool ours = ui::has_focus(this);

    auto* column = new aurore::Box(aurore::Axis::COLUMN);
    column->setAlignItems(aurore::AlignItems::STRETCH);
    std::vector<std::pair<std::string, std::string>> icons;   // the ids outlive apply()
    const auto line = [&](const component_flow::Entry& e) {
        auto*       cell = new aurore::DetailCell();
        const char* color = nullptr;
        const std::string id = "cps_" + e.component.id;
        cell->setId(id);
        cell->setText(e.title);
        cell->setDetailText(component_flow::summary(e, &color));
        cell->setDetailTextColor(aurore::Application::getTheme()[color]);
        cell->setOpens(true);
        cell->registerClickAction([which = e.component.id](aurore::View*) {
            component_flow::open(which);
            return true;
        });
        column->addView(cell);
        icons.emplace_back(id, e.icon);
    };
    const std::vector<const component_flow::Entry*> all = component_flow::entries();
    for (const bool developer : { false, true }) {
        bool first = true;
        for (const component_flow::Entry* e : all) {
            if (e->component.developer_only != developer) continue;
            if (std::exchange(first, false)) section(column, kit_text::str(developer ? "component/section_developer" : "component/section_modules"));
            line(*e);
        }
    }

    component_flow::More                 adds = component_flow::more();
    std::unique_ptr<settings_rows::Rows> added;
    if (settings_lines::shown(adds.lines) > 0) {
        section(column, adds.title);
        added = std::make_unique<settings_rows::Rows>(column, std::move(adds.lines));
        for (const auto& [id, icon] : added->icons()) icons.emplace_back(id, icon);
    }

    section(column, kit_text::str("component/section_check"));
    auto* check = new aurore::DetailCell();
    check->setId("cps_check");
    check->setText(kit_text::str("component/check_now"));
    const std::string last = component_flow::last_checked();
    check->setDetailText(component_flow::checking() ? kit_text::str("component/checking")
                         : last.empty()             ? kit_text::str("component/never")
                                                    : kit_text::str("component/last", ui::day_text(last)));
    check->registerClickAction([](aurore::View*) {
        component_flow::check(false);
        return true;
    });
    column->addView(check);
    auto* daily = new aurore::BooleanCell();
    daily->setId("cps_daily");
    daily->init(kit_text::str("component/daily"), kit_settings::get().update_daily, [](bool on) {
        klog::info("component", "check every day: {} -> {}", kit_settings::get().update_daily, on);
        kit_settings::get().update_daily = on;
        ui::save_config();
    });
    column->addView(daily);
    icons.emplace_back("cps_check", "refresh");
    icons.emplace_back("cps_daily", "calendar");

    ui::batch_layout(body, [&]() {
        body->clearViews(true);
        this->more = std::move(added);   // the earlier ones' cells are gone
        body->addView(column);
        cadran::List list(this->getContentView(), column);
        std::vector<std::pair<const char*, const char*>> named;
        for (const auto& [id, icon] : icons) named.emplace_back(id.c_str(), icon.c_str());
        list.apply(named);
        list.sync();
    });
    if (!ours && focused) return;
    aurore::View* back = focus.empty() ? nullptr : column->getView(focus);
    aurore::Application::giveFocus(back ? back : column->getDefaultFocus());
}
