// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/server_card.hpp"

#include <cstdlib>
#include <memory>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <aurore/cadran/util/safe_text.hpp>

#include "core/local_time.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

using server_space::Got;
using server_space::When;

namespace server_card
{

namespace
{
// The three times the words are chosen from, read together.
When when_of(int64_t posix)
{
    u64 now = 0;
    time_local_now(&now, nullptr);
    const TimeRule* rule = time_console_rule();
    return server_space::when(posix, (int64_t)now, (int64_t)local_midnight(rule, now, 0), (int64_t)local_midnight(rule, now, 1));
}

// `posix` on the console's clock, "2026-10-07 14:03:12".
std::string stamp(int64_t posix)
{
    char buf[48];
    time_format_local((u64)posix, buf, sizeof(buf));
    return buf;
}

std::string hour(const std::string& stamp) { return stamp.size() >= 16 ? stamp.substr(11, 5) : stamp; }

std::string day(const std::string& stamp) { return ui::day_text(stamp); }
}   // namespace

aurore::Label* add_label(aurore::Box* box, const std::string& text, float size, const char* color, float top)
{
    aurore::Label* l = cadran::kit::label(text, size, color);
    l->setMarginTop(top);
    box->addView(l);
    return l;
}

aurore::Box* badge(aurore::View* inside, float side, float radius, const char* background)
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setWidth(side);
    box->setHeight(side);
    box->setShrink(0);
    box->setCornerRadius(radius);
    box->setThemeColor("backgroundColor", background);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setJustifyContent(aurore::JustifyContent::CENTER);
    box->addView(inside);
    return box;
}

aurore::Box* logo(const std::vector<uint8_t>& file, const std::string& name, float side)
{
    const float radius = side * 0.23f;
    std::string why;
    if (!file.empty() && !server_space::logo_ok(file, &why)) klog::warn("server", "logo not shown ({} bytes): {}", file.size(), why);
    else if (!file.empty()) {
        auto* picture = new aurore::Image();
        picture->setScalingType(aurore::ImageScalingType::FILL);
        picture->setImageFromMem(file.data(), (int)file.size());
        if (picture->getTexture()) {
            klog::verbose("server", "logo decoded: {} bytes, {} px", file.size(), (int)picture->getOriginalImageWidth());
            picture->setWidth(side);
            picture->setHeight(side);
            picture->setCornerRadius(radius);
            aurore::Box* box = badge(picture, side, radius, "cadran/none");
            return box;
        }
        klog::warn("server", "logo not shown ({} bytes): it does not decode", file.size());
        delete picture;
    }
    return badge(cadran::kit::display(cadran::upper(server_space::initial(name)), side * 0.47f, "cadran/teal"), side, radius, "cadran/teal_soft");
}

void fill_head(aurore::Box* box, aurore::View* mark, const std::string& name, const std::string& line)
{
    box->addView(mark);
    auto* names = new aurore::Box(aurore::Axis::COLUMN);
    names->setWidth(0);
    names->setGrow(1);
    names->setMarginLeft(18);
    aurore::Label* title = cadran::kit::display(name, 28);
    title->setSingleLine(true);
    names->addView(title);
    if (!line.empty()) add_label(names, line, cadran::kit::TEXT_BODY, "cadran/text2", 4)->setSingleLine(true);
    box->addView(names);
}

std::string provided_by(const server_space::Server& s)
{
    const std::string address = s.address == s.name ? "" : s.address;
    if (s.provider.empty()) return address;
    const std::string by = kit_text::str("signin/provided_by", s.provider);
    return address.empty() ? by : address + " · " + by;
}

void fill_head(aurore::Box* box, const server_space::Server& s)
{
    fill_head(box, logo(s.logo, s.name, 60), s.name, provided_by(s));
}

aurore::Box* clear_pill()
{
    aurore::Box* pill = cadran::kit::pill(kit_text::str("clear/pill"), "cadran/amber");
    pill->setMarginBottom(0);
    return pill;
}

aurore::Box* card(const server_space::Server& s)
{
    aurore::Box* box = cadran::kit::top_card(false);
    box->setAxis(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->addView(logo(s.logo, s.name, 120));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(26);
    aurore::Label* name = cadran::kit::display(s.name, 30);
    name->setSingleLine(true);
    words->addView(name);
    if (!s.provider.empty())
        add_label(words, kit_text::str("server/provided_by", s.provider), cadran::kit::TEXT_BODY, "cadran/text2", 6)->setSingleLine(true);
    if (!s.text.empty()) add_label(words, s.text, cadran::kit::TEXT_BODY, "cadran/text", 12);
    if (s.key_checked) {
        aurore::Box* pill = cadran::kit::pill(kit_text::str("server/key_checked"), "cadran/teal_fill");
        pill->setMarginTop(14);
        pill->setMarginBottom(0);
        pill->setAlignSelf(aurore::AlignSelf::FLEX_START);
        words->addView(pill);
    }
    box->addView(words);
    return box;
}

void line(aurore::Box* card, const char* icon, const std::string& title, const std::string& value, float value_max)
{
    auto* cell = new aurore::DetailCell();
    cell->setText(title);
    cell->setDetailText(value);
    cadran::List::row(cell, icon);
    cell->title->setSingleLine(true);
    cell->title->setShrink(1);
    cell->detail->setSingleLine(true);
    // To the left, in a label as wide as its text: Aurore never cuts one aligned to
    // the right (Label::onLayout), which then runs over the title.
    cell->detail->setHorizontalAlign(aurore::HorizontalAlign::LEFT);
    cell->detail->setMaxWidth(value_max);
    card->addView(cell);
}

aurore::Box* action(const Action& what, const std::shared_ptr<bool>& alive)
{
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(14, 18, 14, 18);
    row->setMarginBottom(12);
    if (what.icon) row->addView(cadran::kit::icon(what.icon, 22, what.danger ? "cadran/coral" : "cadran/teal"));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(what.icon ? 14 : 0);
    add_label(words, what.title, cadran::kit::TEXT_LEAD, what.danger ? "cadran/coral" : "cadran/text");
    if (!what.text.empty()) add_label(words, what.text, cadran::kit::TEXT_META, "cadran/text2", 2);
    row->addView(words);
    row->registerClickAction([alive = std::weak_ptr<bool>(alive), run = what.run](aurore::View*) {
        aurore::sync(ui::guarded(alive, run));
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    return row;
}

void add_centred(aurore::Box* card, const std::string& text, float size, const char* color, float top)
{
    aurore::Label* l = add_label(card, text, size, color, top);
    l->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
    l->setAlignSelf(aurore::AlignSelf::STRETCH);
}

aurore::Box* outcome(const Outcome& how, float min_height)
{
    aurore::Box* card = cadran::kit::top_card(false);
    card->setAlignItems(aurore::AlignItems::CENTER);
    card->setJustifyContent(aurore::JustifyContent::CENTER);
    card->setMinHeight(min_height);
    card->addView(badge(cadran::kit::icon(how.icon, 30, how.ink), 68, 34, how.ground));
    add_centred(card, how.title, cadran::kit::TEXT_TITLE, "cadran/text", 18);
    if (!how.text.empty()) add_centred(card, how.text, cadran::kit::TEXT_BODY, "cadran/text2", 12);
    if (!how.reason.empty())
        add_centred(card, kit_text::str("account/suspended_why", safe_text::clean(how.reason, suspension::REASON_BYTES, true)),
                    cadran::kit::TEXT_BODY, "cadran/text", 14);
    if (!how.until.empty()) add_centred(card, how.until, cadran::kit::TEXT_NOTE, "cadran/text2", 8);
    const std::string detail = safe_text::clean(how.detail, 200, false);
    if (!detail.empty()) add_centred(card, detail, cadran::kit::TEXT_META, "cadran/text3", 12);
    return card;
}

Outcome outcome_of(Got got, const std::string& server, const std::string& detail, const suspension::Notice& suspended)
{
    switch (got) {
        case Got::UNREACHABLE:
            return { "server", "cadran/amber", "cadran/amber_surf", kit_text::str("signin/unreachable", server),
                     kit_text::str("signin/unreachable_text"), detail };
        case Got::MAINTENANCE:   // calm: nothing is wrong, and until when is the first thing to know
            return { "tools", "cadran/teal", "cadran/teal_soft", kit_text::str("maintenance/title", server),
                     detail.empty() ? kit_text::str("maintenance/text") : detail, detail.empty() ? "" : kit_text::str("maintenance/text") };
        case Got::SIGNED_OUT:
            return { "lock", "cadran/amber", "cadran/amber_surf", kit_text::str("account/closed"), kit_text::str("account/closed_text"), "" };
        case Got::NOT_ALLOWED:
            return { "lock", "cadran/amber", "cadran/amber_surf", kit_text::str("account/not_allowed"),
                     kit_text::str("account/not_allowed_text"), "" };
        case Got::NOT_OFFERED:
            return { "server", "cadran/amber", "cadran/amber_surf", kit_text::str("account/not_offered"),
                     kit_text::str("account/not_offered_text"), "" };
        case Got::TERMS_HELD:   // not an error: what is asked of the person, and the screen of it leads out
            return { "shield", "cadran/teal", "cadran/teal_soft", kit_text::str("terms/held"), kit_text::str("terms/line_held", server), "" };
        case Got::SUSPENDED:   // someone's decision, not a fault: who, what is closed, what to do
            return { "pause", "cadran/amber", "cadran/amber_surf", kit_text::str("account/suspended"),
                     kit_text::str(suspended.messages ? "account/suspended_text_messages" : "account/suspended_text", server), "",
                     suspended.reason, suspended_until(suspended.until) };
        case Got::TERMS_REFUSED:
            return { "shield", "cadran/amber", "cadran/amber_surf", kit_text::str("terms/use_refused"), kit_text::str("terms/away", server), "" };
        default: break;
    }
    return { "alert", "cadran/coral", "cadran/coral_soft", kit_text::str("account/failed"), "", detail };
}

std::string in_maintenance(const std::string& server, const std::string& detail)
{
    const std::string title = kit_text::str("maintenance/title", server);
    return detail.empty() ? title : title + "\n" + detail;
}

std::string reason_of(Got got, const std::string& server, const std::string& detail)
{
    if (got == Got::UNREACHABLE) return kit_text::str("signin/unreachable", server);
    if (got == Got::TERMS_HELD) return kit_text::str("terms/held");
    if (got == Got::TERMS_REFUSED) return kit_text::str("terms/use_refused");
    if (got == Got::SUSPENDED) return kit_text::str("account/suspended");
    return got == Got::MAINTENANCE ? in_maintenance(server, detail) : detail;
}

std::string ago(int64_t posix)
{
    const When w = when_of(posix);
    switch (w.kind) {
        case When::Kind::UNKNOWN: return "";
        case When::Kind::NOW:     return kit_text::str("account/now");
        case When::Kind::MINUTES: return kit_text::str("account/minutes_ago", w.n);
        case When::Kind::HOURS:   return kit_text::str("account/hours_ago", w.n);
        default:                  return clock(posix);
    }
}

std::string clock(int64_t posix)
{
    const When w = when_of(posix);
    if (w.kind == When::Kind::UNKNOWN) return "";
    const std::string s = stamp(posix);
    if (w.kind == When::Kind::YESTERDAY) return kit_text::str("account/yesterday", hour(s));
    if (w.kind == When::Kind::DATE) return day(s) + ", " + hour(s);
    return hour(s);
}

std::string date(int64_t posix)
{
    return posix > 0 ? day(stamp(posix)) : "";
}

std::string suspended_until(int64_t posix)
{
    return posix > 0 ? kit_text::str("account/suspended_until", ui::moment_text(stamp(posix))) : "";
}

std::string since(int64_t posix)
{
    if (posix <= 0) return "";
    const std::string s = stamp(posix);
    const int         month = std::atoi(s.substr(5, 2).c_str());
    if (month < 1 || month > 12) return "";   // no usable clock
    return kit_text::str("account/since", aurore::getStr("cadran/months/" + std::to_string(month)), s.substr(0, 4));
}

}   // namespace server_card
