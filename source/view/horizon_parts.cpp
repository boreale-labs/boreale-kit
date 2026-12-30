// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/horizon.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/horizon_parts.hpp"

#include <set>
#include <string_view>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/mosaic.hpp>
#include <aurore/cadran/view/tab_badge.hpp>
#include <aurore/core/touch/tap_gesture.hpp>

#include "action/message_flow.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/section_row.hpp"

namespace mosaic = cadran::mosaic;

namespace horizon_parts
{

namespace
{
constexpr float GAP  = 14;               // between two actions
constexpr float EDGE = 8;                // over a message
constexpr float TALL = 92, TIGHT = 9;    // one with a picture, and its paddings then

// A key of the dark theme, whatever the theme is: "kit/night/" and the key.
constexpr std::string_view NIGHT = "kit/night/";
constexpr const char*      INKS[] = { "textColor", "color", "backgroundColor" };

std::set<std::string, std::less<>>& night_keys()
{
    static std::set<std::string, std::less<>> keys;
    return keys;
}

void add_night(const std::string& key)
{
    aurore::Theme& dark = aurore::Theme::getDarkTheme();
    if (!dark.hasColor(key)) return;
    const NVGcolor    color = dark[key];
    const std::string name  = std::string(NIGHT) + key;
    aurore::Theme::getLightTheme().addColor(name, color);
    dark.addColor(name, color);
}

void ink(aurore::View* view, bool on)
{
    for (const char* property : INKS) {
        const std::string key = view->getThemeColor(property);
        if (key.empty() || key.starts_with(NIGHT) == on) continue;
        if (on && night_keys().insert(key).second) add_night(key);
        view->setThemeColor(property, on ? std::string(NIGHT) + key : key.substr(NIGHT.size()));
    }
    if (auto* box = dynamic_cast<aurore::Box*>(view))
        for (aurore::View* child : box->getChildren()) ink(child, on);
}

// Whether a view, or something in it, wears the night.
bool wears_night(aurore::View* view)
{
    for (const char* property : INKS)
        if (view->getThemeColor(property).starts_with(NIGHT)) return true;
    auto* box = dynamic_cast<aurore::Box*>(view);
    if (!box) return false;
    for (aurore::View* child : box->getChildren())
        if (wears_night(child)) return true;
    return false;
}

// The ring of the focus is drawn over the screens, out of the view's own theme.
void light_the_focus()
{
    static aurore::HookToken painter;
    static bool done = false;
    if (std::exchange(done, true)) return;
    painter = aurore::Application::hooks().highlight_painter.subscribe([](aurore::View* view, aurore::FrameContext* ctx) -> std::optional<bool> {
        if (night_keys().empty() || aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK || !wears_night(view)) return std::nullopt;
        const aurore::Theme before = ctx->theme;
        ctx->theme = aurore::Theme::getDarkTheme();
        view->frameHighlight(ctx);
        ctx->theme = before;
        return true;
    });
}
}   // namespace

// ---- Actions

Actions::Actions() : aurore::Box(aurore::Axis::ROW)
{
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setGap(aurore::dp(GAP));
}

void Actions::add(aurore::View* view)
{
    view->setShrink(0);
    this->addView(view);
}

void Actions::reset()
{
    this->clearViews();
    this->optional.clear();
    this->gone  = 0;
    this->asked = false;
    this->alive = std::make_shared<bool>(true);
}

void Actions::may_go(std::vector<aurore::View*> views)
{
    if (!views.empty()) this->optional.push_back(std::move(views));
}

void Actions::again()
{
    while (this->gone > 0)
        for (aurore::View* view : this->optional[--this->gone]) view->setVisibility(aurore::Visibility::VISIBLE);
    this->invalidate();
}

void Actions::onLayout()
{
    aurore::Box::onLayout();
    if (this->gone >= this->optional.size() || this->asked || !this->over()) return;
    this->asked = true;
    // Once its texts are measured: the first pass may be too wide
    aurore::sync([this, guard = std::weak_ptr<bool>(this->alive)]() {
        if (guard.expired()) return;
        this->asked = false;
        if (this->gone >= this->optional.size() || !this->over()) return;
        klog::debug("home", "the actions are too wide, one part left out of {}", this->optional.size() - this->gone);
        for (aurore::View* view : this->optional[this->gone++]) view->setVisibility(aurore::Visibility::GONE);
    });
}

bool Actions::over()
{
    float wide = -aurore::dp(GAP);
    for (aurore::View* view : this->getChildren())
        if (view->getVisibility() == aurore::Visibility::VISIBLE) wide += view->getWidth() + view->getMarginRight() + aurore::dp(GAP);
    return this->getWidth() > 0 && wide > this->getWidth() + 1;
}

// ---- Glass

Glass::Glass(aurore::Axis along, float round) : aurore::Box(along), radius(round)
{
    this->setHighlightCornerRadius(aurore::dp(round));
}

void Glass::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx)
{
    const bool  light = aurore::Application::getThemeVariant() == aurore::ThemeVariant::LIGHT;
    const float round = aurore::dp(this->radius);
    NVGcolor glass = ctx->theme[light ? "cadran/surf" : "aurore/background"], edge = ctx->theme["cadran/text"];
    glass.a = light ? 0.80f : 0.72f;
    edge.a  = 0.14f;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, width, height, round);
    nvgFillColor(vg, this->a(glass));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1, height - 1, round - 0.5f);
    nvgStrokeColor(vg, this->a(edge));
    nvgStrokeWidth(vg, 1);
    nvgStroke(vg);
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

// ---- MessagePlace

MessagePlace::MessagePlace(aurore::Box& home, float sides, float bar) : aurore::Box(aurore::Axis::COLUMN), slot(message_flow::slot()), height(bar)
{
    this->header = home.getView("cadran_mark");
    while (this->header && this->header->getParent() != &home) this->header = this->header->getParent();
    this->setAlignItems(aurore::AlignItems::STRETCH);
    this->setShrink(0);
    this->slot->setMargins(aurore::dp(EDGE), aurore::dp(sides), 0, aurore::dp(sides));
    this->addView(this->slot);
}

void MessagePlace::onLayout()
{
    aurore::Box::onLayout();
    if (!this->header) return;
    const auto  wanted = this->slot->getVisibility() == aurore::Visibility::VISIBLE ? aurore::Visibility::GONE : aurore::Visibility::VISIBLE;
    const float most   = this->height > 0 ? this->height - 2 * EDGE : TALL;
    const bool  tall   = wanted == aurore::Visibility::GONE && this->slot->getHeight() > aurore::dp(most);
    if (this->header->getVisibility() == wanted && !tall) return;
    aurore::sync([this, guard = std::weak_ptr<bool>(this->alive), wanted, tall]() {
        if (guard.expired()) return;
        this->header->setVisibility(wanted);
        if (this->height > 0) this->setHeight(wanted == aurore::Visibility::GONE ? aurore::dp(this->height) : aurore::View::AUTO);
        // One with a picture keeps what is under it in its place
        if (!tall || this->slot->getChildren().empty()) return;
        auto* card = dynamic_cast<aurore::Box*>(this->slot->getChildren().front());
        if (!card || card == this->tightened) return;
        this->tightened = card;
        card->setPaddingTop(aurore::dp(TIGHT));
        card->setPaddingBottom(aurore::dp(TIGHT));
    });
}

// ---- All the tabs

namespace
{
constexpr float TAB_RADIUS = 14;

// The rows of the sheet, one for each tab.
class TabList : public aurore::Box
{
  public:
    explicit TabList(std::vector<Tab> all) : aurore::Box(aurore::Axis::COLUMN), tabs(std::move(all))
    {
        this->setAlignItems(aurore::AlignItems::STRETCH);
        for (const Tab& tab : this->tabs) {
            aurore::Box* row = section_row::make(tab.icon, tab.name, tab.note);
            row->setFocusable(true);
            row->setHideHighlightBackground(true);
            row->setCornerRadius(aurore::dp(TAB_RADIUS));
            row->setHighlightCornerRadius(aurore::dp(TAB_RADIUS));
            row->setAccessibilityRole(aurore::AccessibilityRole::CELL);
            row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
            row->registerClickAction([icon = tab.icon, open = tab.open](aurore::View*) {
                klog::info("home", "all the tabs: '{}' chosen", icon);
                open();
                return true;
            });
            // The disc of the sidebar and of the rows that hold what is to do
            TabBadge* badge = TabBadge::on_row(row);
            this->lines.push_back({ row, badge, tab.note.empty() ? tab.name : tab.name + ", " + tab.note });
            this->addView(row);
        }
        this->show_counts();
    }

    // Shown first, and again once what was opened over the sheet is closed
    void willAppear(bool resetState) override
    {
        this->show_counts();
        aurore::Box::willAppear(resetState);
    }

  private:
    void show_counts()
    {
        for (size_t i = 0; i < this->tabs.size(); i++) {
            const Tab&  tab   = this->tabs[i];
            const int   count = tab.recount ? tab.recount() : tab.count;
            const Line& line  = this->lines[i];
            line.badge->set_count(count);
            // The disc is drawn, not written: the row says the number itself
            line.row->setAccessibilityLabel(count > 0 ? line.words + ", " + std::to_string(count) : line.words);
        }
    }

    struct Line
    {
        aurore::Box* row;
        TabBadge*    badge;
        std::string  words;   // what the row says of its tab, without the number
    };

    std::vector<Tab>  tabs;
    std::vector<Line> lines;
};
}   // namespace

void open_all_tabs(const std::string& title, std::vector<Tab> tabs)
{
    klog::info("home", "all the tabs: {} in the sheet", tabs.size());
    mosaic::open_side_sheet(title, "", new TabList(std::move(tabs)));
}

// ---- Over a dark picture

void wear_night(aurore::View* view, bool on)
{
    light_the_focus();
    view->overrideTheme(on ? &aurore::Theme::getDarkTheme() : nullptr);
    ink(view, on);
    aurore::Application::requestRedraw();
}

void refresh_night()
{
    for (const std::string& key : night_keys()) add_night(key);
}

}   // namespace horizon_parts

#endif   // Aurore's horizon
