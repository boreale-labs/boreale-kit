// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/works_with_activity.hpp"

#include <algorithm>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/util/text.hpp>

#include "app_id.h"
#include "kit_text.hpp"
#include "util/klog.hpp"
#include "util/sites.hpp"
#include "view/server_card.hpp"

namespace
{
const char* icon_of(works_with::Kind kind)
{
    switch (kind) {
        case works_with::Kind::COMPANION: return "users";
        case works_with::Kind::APP: return "shelf";
        case works_with::Kind::INTEGRATION: return "home";
    }
    return "globe";
}
}   // namespace

void WorksWithActivity::onContentAvailable()
{
    this->fill();
    if (aurore::View* first = this->list->getDefaultFocus()) aurore::Application::giveFocus(first);
    ui::in_background("Works with", [this, weak = ui::Weak(this->alive)]() {
        if (!works_with_flow::refresh()) return;
        aurore::sync(ui::guarded(weak, [this]() {
            // Another screen over this one keeps its focus.
            const bool here = !aurore::Application::getActivitiesStack().empty() &&
                              aurore::Application::getActivitiesStack().back() == this;
            if (!here) return;
            this->fill();
            if (aurore::View* first = this->list->getDefaultFocus()) aurore::Application::giveFocus(first);
        }));
    });
}

void WorksWithActivity::fill()
{
    const std::vector<works_with_flow::Item> items = works_with_flow::items();
    klog::info("works_with", "screen filled: {} entry(ies), {} shown by the console", items.size(),
               std::ranges::count_if(items, [](const works_with_flow::Item& i) { return i.state != works_with::State::NONE; }));
    ui::batch_layout(this->list, [&]() {
        this->list->clearViews(true);
        this->side->clearViews(true);
        this->add_group(kit_text::str("works_with/others"), items, false);
        this->add_group(kit_text::str("works_with/ours"), items, true);
        // The focus needs one.
        if (this->list->getChildren().empty()) {
            works_with_flow::Item back;
            back.entry.name = kit_text::str("signin/back");
            this->add_line(back);
        }
    });
}

void WorksWithActivity::add_group(const std::string& title, const std::vector<works_with_flow::Item>& items, bool ours)
{
    if (std::ranges::none_of(items, [ours](const works_with_flow::Item& i) { return i.entry.ours == ours; })) return;
    auto* heading = new aurore::Label();
    cadran::kit::set_kicker(heading, title);
    heading->setMarginTop(this->list->getChildren().empty() ? 0 : 14);
    heading->setMarginBottom(10);
    this->list->addView(heading);
    for (const works_with_flow::Item& item : items)
        if (item.entry.ours == ours) this->add_line(item);
}

void WorksWithActivity::add_line(const works_with_flow::Item& item)
{
    const works_with::Entry& e = item.entry;
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(12, 18, 12, 18);
    row->setMarginBottom(10);
    row->addView(cadran::kit::icon(icon_of(e.kind), 22, "cadran/teal"));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(14);
    server_card::add_label(words, e.name, cadran::kit::TEXT_LEAD, "cadran/text");
    if (!e.about.empty()) server_card::add_label(words, e.about, cadran::kit::TEXT_META, "cadran/text2", 2);
    row->addView(words);
    if (item.state != works_with::State::NONE) {
        const bool linked = item.state == works_with::State::LINKED;
        aurore::Box* pill = cadran::kit::pill(kit_text::str(linked ? "works_with/linked" : "works_with/present"), "cadran/teal");
        pill->setMarginLeft(12);
        row->addView(pill);
    }
    row->registerClickAction([entry = e](aurore::View*) {
        aurore::sync([entry]() {
            if (entry.url.empty()) {
                aurore::Application::popActivity();
                return;
            }
            klog::debug("works_with", "code of {} enlarged", entry.url);
            // Its own dialog: the caption is the address without the counter's part.
            aurore::Box* code = cadran::kit::qr(sites::tracked(entry.url, APP_ID), 280, entry.name, text::short_url(entry.url), 560);
            auto*        body = new aurore::Box(aurore::Axis::COLUMN);
            body->setAlignItems(aurore::AlignItems::CENTER);
            body->setPadding(28, 24, 28, 24);
            body->addView(code);
            auto* dialog = new aurore::Dialog(body);
            dialog->addButton(aurore::getStr("hints/ok"), []() {});
            dialog->open();
        });
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    row->getFocusEvent()->subscribe([this, entry = e](aurore::View*) { this->show(entry); });
    this->list->addView(row);
}

void WorksWithActivity::show(const works_with::Entry& entry)
{
    this->side->clearViews(true);
    if (entry.url.empty()) return;
    this->side->addView(
        cadran::kit::qr(sites::tracked(entry.url, APP_ID), 250, entry.name, text::short_url(entry.url), 356));
    const std::string by = entry.ours ? kit_text::str("works_with/ours") : kit_text::str("works_with/by_other", entry.by);
    server_card::add_label(this->side, by, cadran::kit::TEXT_NOTE, entry.ours ? "cadran/text2" : "cadran/amber", 12)
        ->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
    server_card::add_label(this->side, kit_text::str("universe/scan"), cadran::kit::TEXT_META, "cadran/text3", 8)
        ->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
}
