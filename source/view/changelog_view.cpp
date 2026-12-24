// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/changelog_view.hpp"

#include <algorithm>
#include <ranges>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/text_size.hpp>
#include <aurore/cadran/util/emoji.hpp>
#include <aurore/cadran/view/emoji_label.hpp>

#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/perf.hpp"

namespace changelog_view
{
namespace
{
namespace kit = cadran::kit;
using changelog::Change;
using changelog::Digest;
using changelog::List;
using changelog::Part;

constexpr size_t FIRST = 14;      // the changes built with the screen: more than it shows
constexpr size_t A_FRAME = 5;     // then at each frame
constexpr size_t FEW_PARTS = 3;   // under this, nothing to jump through
constexpr float  GAP = 14;

struct Look
{
    const char* icon;
    const char* color;
};

Look look_of(List list)
{
    switch (list) {
        case List::Notice: return { "alert", "cadran/coral" };
        case List::New: return { "plus", "cadran/teal" };
        case List::Better: return { "sparkle", "cadran/violet" };
        case List::Fixed: return { "tools", "cadran/amber" };
        case List::Behind:
        case List::None: break;
    }
    return { "chevron-right", "cadran/text3" };
}

std::string name_of(const Part& p) { return p.id.empty() ? emoji::drop(p.name) : kit_text::str("changes/part/" + p.id); }

aurore::ScrollingFrame* frame_of(aurore::View* view)
{
    for (; view; view = view->hasParent() ? view->getParent() : nullptr)
        if (auto* frame = dynamic_cast<aurore::ScrollingFrame*>(view)) return frame;
    return nullptr;
}

// How far down the content of `frame` the view is.
float top_in(aurore::ScrollingFrame* frame, aurore::View* view)
{
    float y = 0;
    for (; view->hasParent() && view->getParent() != frame; view = view->getParent()) y += view->getLocalY();
    return y;
}

void scroll_to(aurore::View* section)
{
    aurore::ScrollingFrame* frame = frame_of(section);
    if (!frame) return;
    aurore::Application::giveFocus(section);
    // At the top of the screen, where reading starts: the focus alone only
    // brings a card just into view, at the bottom.
    aurore::View* content = section;
    while (content->getParent() != frame) content = content->getParent();
    const float last = std::max(0.0f, content->getHeight() - frame->getHeight());
    frame->setContentOffsetY(std::clamp(top_in(frame, section) - aurore::dp(GAP), 0.0f, last), true);
}

void sections_in(aurore::Box* box, std::vector<Section*>& out)
{
    for (aurore::View* child : box->getChildren()) {
        if (child->getVisibility() != aurore::Visibility::VISIBLE) continue;
        if (auto* section = dynamic_cast<Section*>(child)) out.push_back(section);
        else if (auto* inner = dynamic_cast<aurore::Box*>(child)) sections_in(inner, out);
    }
}

// The cards on the screen once they are all built.
size_t cards_in(aurore::Box* box)
{
    if (const auto* changes = dynamic_cast<Changes*>(box)) return changes->card_count();
    size_t n = 0;
    for (aurore::View* child : box->getChildren())
        if (auto* inner = dynamic_cast<aurore::Box*>(child)) n += cards_in(inner);
    return n;
}

// The next (or previous) card, from what the screen shows now: false at the ends.
bool step(aurore::ScrollingFrame* frame, bool down)
{
    std::vector<Section*> sections;
    sections_in(frame, sections);
    const float now = frame->getContentOffsetY() + aurore::dp(GAP);
    aurore::View* focus = aurore::Application::getCurrentFocus();
    // From the card in focus when there is one: the last ones never reach the top.
    const auto at = std::ranges::find(sections, focus, [](Section* s) { return static_cast<aurore::View*>(s); });
    if (at != sections.end()) {
        if (down && at + 1 != sections.end()) return scroll_to(at[1]), true;
        if (!down && top_in(frame, *at) < now - 2) return scroll_to(*at), true;   // back to its first line
        if (!down && at != sections.begin()) return scroll_to(at[-1]), true;
        return false;
    }
    if (down) {
        for (Section* s : sections)
            if (top_in(frame, s) > now + 2) return scroll_to(s), true;
    } else {
        for (Section* s : sections | std::views::reverse)
            if (top_in(frame, s) < now - 2) return scroll_to(s), true;
    }
    return false;
}

// "+ New 12": a kind of change, and how many.
aurore::View* count(List list, const char* key, int n)
{
    const Look look = look_of(list);
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setMargins(aurore::dp(4), aurore::dp(26), aurore::dp(4), 0);
    CadranIcon* icon = kit::icon(look.icon, 20, look.color);
    icon->setMarginRight(aurore::dp(8));
    box->addView(icon);
    aurore::Label* figure = kit::display(std::to_string(n), kit::TEXT_LEAD);
    figure->setSingleLine(true);
    figure->setMarginRight(aurore::dp(7));
    box->addView(figure);
    aurore::Label* name = kit::label(kit_text::str(key), kit::TEXT_BODY, "cadran/text2");
    name->setSingleLine(true);
    box->addView(name);
    return box;
}

aurore::Box* counts(const Digest& d)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    kit::wrap(row);
    if (d.fresh) row->addView(count(List::New, "changes/new", d.fresh));
    if (d.better) row->addView(count(List::Better, "changes/better", d.better));
    if (d.fixed) row->addView(count(List::Fixed, "changes/fixed", d.fixed));
    return row;
}

// A card's first line: its icon in a soft square, its name, how many it holds.
aurore::Box* title(const char* icon, const std::string& name, size_t n, const char* color = "cadran/text2")
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(aurore::dp(14), aurore::dp(22), aurore::dp(8), aurore::dp(18));
    auto* square = new aurore::Box(aurore::Axis::ROW);
    square->setDimensions(aurore::dp(36), aurore::dp(36));
    square->setShrink(0);
    square->setAlignItems(aurore::AlignItems::CENTER);
    square->setJustifyContent(aurore::JustifyContent::CENTER);
    square->setThemeColor("backgroundColor", "cadran/surf2");
    square->setCornerRadius(kit::corner(kit::RADIUS_ICON));
    square->setMarginRight(aurore::dp(14));
    square->addView(kit::icon(icon, 20, color));
    row->addView(square);
    aurore::Label* text = kit::display(name, 20);
    text->setGrow(1);
    text->setShrink(1);
    row->addView(text);
    if (n) {
        aurore::Label* figure = kit::label(std::to_string(n), kit::TEXT_BODY, "cadran/text3");
        figure->setSingleLine(true);
        figure->setShrink(0);
        figure->setMarginLeft(aurore::dp(14));
        row->addView(figure);
    }
    return row;
}

// One change: its kind's mark, its words (the lines under the first one stay
// under them), its pull request at the end.
aurore::View* line(const Change& c)
{
    const Look look = look_of(c.list);
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::FLEX_START);
    row->setPadding(aurore::dp(9), aurore::dp(22), aurore::dp(7), aurore::dp(27));
    CadranIcon* mark = kit::icon(look.icon, 18, look.color);
    mark->setShrink(0);
    mark->setMarginTop(aurore::dp(1 + 13 * (text_size::scale() - 1)));   // the middle of the first line, larger too
    mark->setMarginRight(aurore::dp(23));
    row->addView(mark);

    auto* lines = new aurore::Box(aurore::Axis::COLUMN);
    lines->setGrow(1);
    lines->setShrink(1);
    lines->setAlignItems(aurore::AlignItems::STRETCH);
    lines->addView(words(c.text, 18, "cadran/text"));
    for (const std::string& more : c.more) {
        aurore::Label* under = words("– " + more, kit::TEXT_BODY, "cadran/text2");
        under->setMarginTop(aurore::dp(4));
        lines->addView(under);
    }
    row->addView(lines);

    if (!c.ref.empty()) {
        aurore::Label* ref = kit::label(c.ref, kit::TEXT_META, "cadran/text3");
        ref->setSingleLine(true);
        ref->setShrink(0);
        ref->setMarginTop(aurore::dp(2));
        ref->setMarginLeft(aurore::dp(18));
        row->addView(ref);
    }
    return row;
}
}   // namespace

aurore::Label* words(const std::string& text, float size, const char* color)
{
    auto* label = new emoji_label::EmojiLabel();
    label->setText(text);
    label->setFontSize(size);
    label->setThemeColor("textColor", color);
    return label;
}

Section::Section()
{
    this->setAxis(aurore::Axis::COLUMN);
    this->setAlignItems(aurore::AlignItems::STRETCH);
    this->setPaddingBottom(aurore::dp(12));
    this->setMarginBottom(aurore::dp(GAP));
    this->setFocusable(true);
    this->setHideHighlightBackground(true);
    this->setHighlightCornerRadius(kit::corner(kit::RADIUS_CARD));
    this->setAccessibilityRole(aurore::AccessibilityRole::CELL);
}

void Section::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx)
{
    if (aurore::ScrollingFrame* frame = frame_of(this)) {
        if (y > frame->getY() + frame->getHeight() || y + height < frame->getY()) return;
        // Taller than the screen, its outline would cross the header and the footer.
        this->setHideHighlight(height > frame->getHeight());
    }
    cadran::Card::draw(vg, x, y, width, height, style, ctx);
}

aurore::View* head(const Digest& d)
{
    if (d.version.empty()) {
        aurore::Box* row = counts(d);
        row->setMarginBottom(aurore::dp(GAP));
        return row;
    }
    aurore::Box* card = kit::top_card(false);
    card->setMarginBottom(aurore::dp(GAP));
    auto* first = new aurore::Box(aurore::Axis::ROW);
    first->setAlignItems(aurore::AlignItems::BASELINE);
    kit::wrap(first);
    aurore::Label* version = kit::display(d.version, 32);
    version->setSingleLine(true);
    version->setMarginRight(aurore::dp(16));
    first->addView(version);
    if (!d.date.empty()) {
        // In words this year; an older release keeps its year.
        const std::string today = ui::today_date();
        const bool this_year = d.date.size() == 10 && today.compare(0, 4, d.date, 0, 4) == 0;
        aurore::Label* date = kit::label(this_year ? kit::long_date(d.date) : ui::day_text(d.date), kit::TEXT_LEAD, "cadran/text2");
        date->setSingleLine(true);
        first->addView(date);
    }
    card->addView(first);
    aurore::Box* row = counts(d);
    row->setMarginTop(aurore::dp(8));
    card->addView(row);
    return card;
}

Changes::Changes(Digest shown) : aurore::Box(aurore::Axis::COLUMN), digest(std::move(shown))
{
    perf::Timed timed("changelog view: first cards");
    this->setAlignItems(aurore::AlignItems::STRETCH);
    klog::debug("changelog", "{}: {} changes, {} parts, {} to know first, {} behind the scenes",
                digest.version.empty() ? "a release" : digest.version, digest.total(), digest.parts.size(), digest.notice.size(),
                digest.behind_count());

    if (digest.parts.size() >= FEW_PARTS) {
        auto* chips = new aurore::Box(aurore::Axis::ROW);
        kit::wrap(chips);
        chips->setMarginBottom(aurore::dp(GAP - 8));
        for (size_t i = 0; i < digest.parts.size(); i++) {
            auto* chip = new kit::Chip();
            chip->setAlignItems(aurore::AlignItems::CENTER);
            chip->setHeight(aurore::dp(40));
            chip->setPadding(0, aurore::dp(16), 0, aurore::dp(14));
            chip->setMargins(0, aurore::dp(8), aurore::dp(8), 0);
            chip->setCornerRadius(aurore::dp(20));
            chip->setHighlightCornerRadius(aurore::dp(20));
            chip->setThemeColor("backgroundColor", "cadran/surf2");
            chip->setThemeColor("borderColor", "cadran/line");
            chip->setBorderThickness(1);
            chip->setFocusable(true);
            chip->setHideHighlightBackground(true);
            CadranIcon* icon = kit::icon(digest.parts[i].icon.c_str(), 18, "cadran/text2");
            icon->setMarginRight(aurore::dp(8));
            chip->addView(icon);
            aurore::Label* name = kit::label(name_of(digest.parts[i]), kit::TEXT_BODY, "cadran/text");
            name->setSingleLine(true);
            chip->addView(name);
            aurore::Label* n = kit::label(std::to_string(digest.parts[i].changes.size()), kit::TEXT_META, "cadran/text3");
            n->setSingleLine(true);
            n->setMarginLeft(aurore::dp(8));
            chip->addView(n);
            chip->registerClickAction([this, i](aurore::View*) {
                this->jump(i);
                return true;
            });
            chip->addGestureRecognizer(new aurore::TapGestureRecognizer(chip));
            chips->addView(chip);
        }
        this->addView(chips);
    }

    if (!digest.notice.empty()) {
        auto* card = new Section();
        card->setAccent("cadran/coral_line");
        card->addView(title("alert", kit_text::str("changes/notice"), digest.notice.size(), "cadran/coral"));
        for (const Change& c : digest.notice) card->addView(line(c));
        this->addView(card);
    }

    this->parts_box = new aurore::Box(aurore::Axis::COLUMN);
    this->parts_box->setAlignItems(aurore::AlignItems::STRETCH);
    this->addView(this->parts_box);

    if (const int n = digest.behind_count()) {
        auto* fold = new Section();
        aurore::Box* row = title("tools", kit_text::str("changes/behind"), (size_t)n);
        this->chevron = kit::icon("chevron-down", 20, "cadran/text3");
        this->chevron->setMarginLeft(aurore::dp(10));
        row->addView(this->chevron);
        fold->addView(row);
        aurore::Label* what = kit::label(kit_text::str("changes/behind_text"), kit::TEXT_BODY, "cadran/text2");
        what->setMargins(0, aurore::dp(22), aurore::dp(4), aurore::dp(68));
        fold->addView(what);
        fold->registerClickAction([this](aurore::View*) {
            this->open_behind();
            return true;
        });
        fold->addGestureRecognizer(new aurore::TapGestureRecognizer(fold));
        this->addView(fold);
        this->behind_box = new aurore::Box(aurore::Axis::COLUMN);
        this->behind_box->setAlignItems(aurore::AlignItems::STRETCH);
        this->behind_box->setVisibility(aurore::Visibility::GONE);
        this->addView(this->behind_box);
    }

    this->timer.setCallback([this] { this->build(A_FRAME); });
    this->build(FIRST);
    if (this->part < digest.parts.size()) this->timer.start(1);
}

void Changes::build(size_t changes)
{
    perf::Timed timed("changelog view: a few lines");
    const size_t shown = digest.parts.size() + (this->behind_open ? digest.behind.size() : 0);
    while (changes && this->part < shown) {
        const bool  behind = this->part >= digest.parts.size();
        const Part& p      = behind ? digest.behind[this->part - digest.parts.size()] : digest.parts[this->part];
        if (this->change == 0) {
            auto* card = new Section();
            card->addView(title(p.icon.c_str(), name_of(p), p.changes.size()));
            (behind ? this->behind_box : this->parts_box)->addView(card);
            this->cards.push_back(card);
        }
        for (; changes && this->change < p.changes.size(); changes--) this->cards.back()->addView(line(p.changes[this->change++]));
        if (this->change == p.changes.size()) {
            this->part++;
            this->change = 0;
        }
    }
    if (this->part >= shown) this->timer.stop();
}

void Changes::jump(size_t to)
{
    if (this->cards.size() <= to) this->build((size_t)digest.total());   // asked before its turn
    scroll_to(this->cards[to]);
}

void Changes::open_behind()
{
    const bool open = this->behind_box->getVisibility() != aurore::Visibility::VISIBLE;
    this->behind_box->setVisibility(open ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE);
    this->chevron->setIcon(open ? "caret-up" : "chevron-down");
    klog::debug("changelog", "behind the scenes {}", open ? "opened" : "folded");
    if (!open || this->behind_open) return;
    this->behind_open = true;
    this->build(FIRST);
    if (this->part < digest.parts.size() + digest.behind.size()) this->timer.start(1);
}

void install_jumps(aurore::Box* box)
{
    aurore::ScrollingFrame* frame = frame_of(box);
    if (!frame) return;
    const bool some = cards_in(box) >= FEW_PARTS;
    // Again for each filling: an action of the same button takes the place of the one before.
    frame->registerAction(kit_text::str("changes/next"), aurore::BUTTON_RT, [frame](aurore::View*) { return step(frame, true); }, !some,
                          true, aurore::SOUND_FOCUS_CHANGE);
    frame->registerAction(kit_text::str("changes/previous"), aurore::BUTTON_LT, [frame](aurore::View*) { return step(frame, false); }, true,
                          true, aurore::SOUND_FOCUS_CHANGE);
    frame->setActionAvailable(aurore::BUTTON_RT, some);
    frame->setActionAvailable(aurore::BUTTON_LT, some);
}

}   // namespace changelog_view
