// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/sharing_lines.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <aurore/cadran/ui/ui.hpp>

#include "kit_text.hpp"
#include "util/klog.hpp"
#include "view/fact_rows.hpp"
#include "view/server_card.hpp"

using namespace aurore::literals;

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
        case Item::TRANSFERS:  return "bolt";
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
        case Item::TRANSFERS:  return kit_text::str("sharing/transfers");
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

std::string titles(sharing::Items items)
{
    std::string out;
    for (const Item i : sharing::ITEMS)
        if (items.has(i)) out += (out.empty() ? "" : " · ") + title(i);
    return out;
}

std::string text(Item item, const sharing::State& state, bool agreed)
{
    switch (item) {
        case Item::SYSTEM:     return kit_text::str("sharing/system_text");
        case Item::GAMES:      return kit_text::str("sharing/games_text");
        case Item::HOMEBREW:   return kit_text::str("sharing/homebrew_text");
        case Item::PLAY:       return kit_text::str("sharing/play_text");
        case Item::TRANSFERS:  return kit_text::str("sharing/transfers_text");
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

aurore::Box* locked(const char* icon, const std::string& title, const std::string& text, const std::string& why,
                    std::function<void()> act, const std::shared_ptr<bool>& alive)
{
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(10, 16, 10, 16);
    row->setMarginBottom(6);
    row->addView(cadran::kit::icon(icon, 22, "cadran/teal"));
    aurore::Box* box = words();
    box->setMarginLeft(14);
    box->setMarginRight(14);
    server_card::add_label(box, title, cadran::kit::TEXT_BODY, "cadran/text");
    server_card::add_label(box, text, cadran::kit::TEXT_META, "cadran/text2", 2);
    server_card::add_label(box, why, cadran::kit::TEXT_META, "cadran/amber", 2);
    row->addView(box);
    row->addView(cadran::kit::icon("lock", 20, "cadran/amber"));
    row->registerClickAction([alive = std::weak_ptr<bool>(alive), act = std::move(act)](aurore::View*) {
        aurore::sync(ui::guarded(alive, act));
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    return row;
}

std::string wish(sharing::Wish wish)
{
    switch (wish) {
        case sharing::Wish::REQUIRED: return kit_text::str("terms/required_tag");
        case sharing::Wish::PROPOSED: return kit_text::str("terms/proposed_tag");
        case sharing::Wish::OPTIONAL: break;
    }
    return "";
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

namespace
{
using sharing::Speeds;

// "Wi-Fi, signal 1 of 3 · SD card"
std::string where(const Speeds& s)
{
    std::string out;
    if (s.link == Speeds::Link::WIRED) out = kit_text::str("sharing/speeds/wired");
    else if (s.link == Speeds::Link::WIFI)
        out = s.bars < 0 ? kit_text::str("sharing/speeds/wifi") : kit_text::str("sharing/speeds/wifi_signal", s.bars, Speeds::MOST_BARS);
    if (s.storage != Speeds::Storage::UNKNOWN)
        out += (out.empty() ? "" : " · ") + kit_text::str(s.storage == Speeds::Storage::CARD ? "sharing/speeds/card" : "sharing/speeds/internal");
    return out.empty() ? kit_text::str("sharing/speeds/unknown") : out;
}

std::string rate(uint64_t bytes)
{
    std::string text = std::format("{:.1f}", (double)bytes / 1e6);
    if (const size_t dot = text.find('.'); dot != std::string::npos) text.replace(dot, 1, kit_text::str("games/decimal_mark"));
    return kit_text::str("dev_build/speed", text);
}

std::string slowed_by(const Speeds& s)
{
    constexpr std::array<const char*, Speeds::CAUSES> KEYS{ "network", "limited", "busy", "cold", "processing", "writing" };
    std::string out;
    for (size_t i = 0; i < KEYS.size(); i++)
        if (s.slowed_by[i]) out += (out.empty() ? "" : "\n") + kit_text::str(std::string("sharing/speeds/") + KEYS[i], s.slowed_by[i]);
    return out.empty() ? kit_text::str("sharing/speeds/nothing") : out;
}
}   // namespace

void show_speeds(const std::vector<Speeds>& speeds, const std::string& server)
{
    klog::info("sharing", "what is sent of the downloads looked at: {} group(s)", speeds.size());
    auto* body = new aurore::Box(aurore::Axis::COLUMN);
    body->setId("cadran_dialog_body");
    body->setAlignItems(aurore::AlignItems::STRETCH);
    cadran::pad_dialog_body(body, 30, 40, 34);
    body->addView(cadran::dialog_title(title(Item::TRANSFERS)));
    server_card::add_label(body, kit_text::str(speeds.empty() ? "sharing/speeds/none" : "sharing/speeds/about", server), cadran::kit::TEXT_BODY, "cadran/text2", 12);
    for (const Speeds& s : speeds) {
        server_card::add_label(body, where(s), cadran::kit::TEXT_BODY, "cadran/text", 22);
        auto* facts = new aurore::Box(aurore::Axis::COLUMN);
        facts->setAlignItems(aurore::AlignItems::STRETCH);
        fact_rows::add(facts, kit_text::str("sharing/speeds/count"), std::to_string(s.downloads));
        fact_rows::add(facts, kit_text::str("sharing/speeds/rate"), rate(s.rate));
        fact_rows::add(facts, kit_text::str("sharing/speeds/slowed"), slowed_by(s));
        body->addView(facts);
    }
    aurore::Dialog* dialog = ui::box_dialog(body);
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->setCancelable(true);
    cadran::style_dialog(dialog, cadran::Emphasis::NONE);
    dialog->open();
}

}   // namespace sharing_lines
