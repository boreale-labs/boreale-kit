// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/sharing_lines.hpp"

#include <algorithm>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/guarded.hpp>

#include "kit_text.hpp"
#include "view/server_card.hpp"

namespace sharing_lines
{
using sharing::Item;

namespace
{
std::string span(int64_t days)
{
    const sharing::Span s = sharing::span_of(days);
    return kit_text::str(s.unit == sharing::Span::Unit::MONTHS ? "sharing/months" : "sharing/days", s.n);
}
}   // namespace

const char* icon(Item item)
{
    switch (item) {
        case Item::SYSTEM:     return "info";
        case Item::GAMES:      return "gamepad";
        case Item::HOMEBREW:   return "code";
        case Item::PLAY:       return "timer";
        case Item::VIEW:       return "eye";
        case Item::STATISTICS: return "activity";
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)
        case Item::MESSAGES:   return "users";
#else
        case Item::MESSAGES:   return "user";   // an app on an older Aurore, which draws no "users"
#endif
        case Item::RANKINGS:   return "list";
        case Item::DOWNLOADS:  return "download";
        case Item::HISTORY:    return "history";
        case Item::SEEN:       return "check";
    }
    return "info";
}

std::string title(Item item)
{
    switch (item) {
        case Item::SYSTEM:     return kit_text::str("sharing/system");
        case Item::GAMES:      return kit_text::str("sharing/games");
        case Item::HOMEBREW:   return kit_text::str("sharing/homebrew");
        case Item::PLAY:       return kit_text::str("sharing/play");
        case Item::VIEW:       return kit_text::str("sharing/view");
        case Item::STATISTICS: return kit_text::str("sharing/statistics");
        case Item::MESSAGES:   return kit_text::str("sharing/messages");
        case Item::RANKINGS:   return kit_text::str("sharing/rankings");
        case Item::DOWNLOADS:  return kit_text::str("sharing/downloads");
        case Item::HISTORY:    return kit_text::str("sharing/history");
        case Item::SEEN:       return kit_text::str("sharing/seen");
    }
    return "";
}

std::string text(Item item, const sharing::State& state, bool agreed)
{
    switch (item) {
        case Item::SYSTEM:     return kit_text::str("sharing/system_text");
        case Item::GAMES:      return kit_text::str("sharing/games_text");
        case Item::HOMEBREW:   return kit_text::str("sharing/homebrew_text");
        case Item::PLAY:       return kit_text::str("sharing/play_text");
        case Item::VIEW:       return kit_text::str("sharing/view_text");
        case Item::STATISTICS: return kit_text::str("sharing/statistics_text");
        case Item::MESSAGES:   return kit_text::str("sharing/messages_text");
        case Item::RANKINGS:
            return kit_text::str(sharing::can_guess(state.accounts) ? "sharing/rankings_guess" : "sharing/rankings_text", state.accounts);
        case Item::DOWNLOADS: return kit_text::str("sharing/downloads_text");
        case Item::HISTORY: {
            const int64_t days = agreed && state.on.has(Item::HISTORY) ? state.days_on : state.days;
            return days < 0 ? kit_text::str("sharing/history_forever") : kit_text::str("sharing/history_text", span(days));
        }
        case Item::SEEN: return kit_text::str("sharing/seen_text");
    }
    return "";
}

std::string before(Item item, const sharing::State& state)
{
    if (item == Item::RANKINGS && state.accounts_before > 0) return kit_text::str("sharing/before", state.accounts_before);
    if (item == Item::HISTORY && state.days_before > 0) return kit_text::str("sharing/before", span(state.days_before));
    return "";
}

namespace
{
aurore::Box* words()
{
    auto* box = new aurore::Box(aurore::Axis::COLUMN);
    box->setAlignItems(aurore::AlignItems::STRETCH);
    box->setWidth(0);
    box->setGrow(1);
    return box;
}
}   // namespace

aurore::Box* told(const char* icon, const std::string& title, const std::string& text, const std::string& before, std::function<void()> act,
                  const std::shared_ptr<bool>& alive)
{
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(8, 16, 8, 16);
    row->setMarginBottom(6);
    row->addView(cadran::kit::icon(icon, 22, "cadran/teal"));
    aurore::Box* box = words();
    box->setMarginLeft(14);
    server_card::add_label(box, title, cadran::kit::TEXT_BODY, "cadran/text");
    server_card::add_label(box, text, cadran::kit::TEXT_META, "cadran/text2", 2);
    if (!before.empty()) server_card::add_label(box, before, cadran::kit::TEXT_META, "cadran/amber", 2);
    row->addView(box);
    row->registerClickAction([alive = std::weak_ptr<bool>(alive), act = std::move(act)](aurore::View*) {
        aurore::sync(ui::guarded(alive, act));
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    return row;
}

aurore::BooleanCell* choice(const char* icon, const std::string& title, const std::string& text, bool on, std::function<void(bool)> set)
{
    auto* cell = new aurore::BooleanCell();
    cell->init(title, on, std::move(set));
    cadran::List::row(cell, icon);
    cell->setHeight(aurore::View::AUTO);
    cell->setMinHeight(64);
    cell->setPaddingTop(10);
    cell->setPaddingBottom(10);
    // Its text under its title, in the title's place.
    aurore::Label* name = cell->title;
    const auto&   children = cell->getChildren();
    const auto    at = std::ranges::find(children, name);
    if (at == children.end()) return cell;
    const size_t place = (size_t)(at - children.begin());
    cell->removeView(name, false);
    aurore::Box* box = words();
    box->setMarginRight(16);
    cell->title->setGrow(0);
    cell->title->setMarginRight(0);
    box->addView(name);
    server_card::add_label(box, text, cadran::kit::TEXT_META, "cadran/text2", 2);
    cell->addView(box, place);
    return cell;
}

}   // namespace sharing_lines
