// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/look_activity.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/core/touch/tap_gesture.hpp>

#include "action/appearance_flow.hpp"
#include "action/start_path.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"
#include "util/look_palette.hpp"

namespace
{
constexpr float GAP = 22, CARD_PADDING = 10;
constexpr float ROW_WIDTH = 1280 - 2 * 64;   // look.xml's padding
constexpr float LARGEST_TEXT_HEIGHT = 226;
// Horizon first: the one the apps start with
constexpr const char* ORDER[] = { appearance::HORIZON, appearance::BOREALE, appearance::MOSAIQUE };

aurore::Box* badge(const std::string& text, const char* color)
{
    aurore::Box* pill = cadran::kit::pill(text, color);
    pill->setShrink(0);
    pill->setMargins(0, 0, 0, 10);
    // A dot in both: teal's mark is a check, which "New" is not
    if (auto* mark = dynamic_cast<cadran::kit::Mark*>(pill->getChildren().front())) mark->set(color, cadran::kit::Mark::Shape::DOT);
    return pill;
}

// The pictures whole (16:9), however many looks the app offers; with the
// largest text, a little lower when it takes that for the note under them to show.
float picture_height(size_t looks)
{
    const float card = (ROW_WIDTH - GAP * (float)(looks - 1)) / (float)looks;
    const float whole = std::floor((card - 2 * CARD_PADDING) * 9 / 16);
    return kit_settings::get().look.text_size == "largest" ? std::min(whole, LARGEST_TEXT_HEIGHT) : whole;
}
}   // namespace

void LookActivity::onContentAvailable()
{
    const ui::Prefs& look = kit_settings::get().look;
    this->why = look_extra::ask(look);
    const bool upgrade = this->why == look_extra::Ask::UPGRADE;
    const std::string worn = look_extra::appearance(look);
    klog::info("appearance", "looks offered, '{}' in use ({})", worn, upgrade ? "an update" : "a new install");

    if (aurore::View* trail = start_path::trail()) column->addView(trail, 0);
    note->setText(kit_text::str("look_choice/native"));

    const auto offered = appearance_flow::choices();
    std::vector<std::string> looks(std::begin(ORDER), std::end(ORDER));
    std::erase_if(looks, [&offered](const std::string& id) { return std::ranges::find(offered, id) == offered.end(); });
    aurore::View* first = nullptr;
    for (const std::string& id : looks) {
        aurore::Box* one = this->card(id, worn == id, picture_height(looks.size()));
        one->setMarginLeft(first ? GAP : 0);
        cards->addView(one);
        if (!first) first = one;
    }
    // Over the footer's Back, for a finger too
    this->registerAction(kit_text::str(upgrade ? "look_choice/keep" : "look_choice/pass"), aurore::BUTTON_B, [this](aurore::View*) {
        this->pass();
        return true;
    });
    if (first) aurore::Application::giveFocus(first);
}

aurore::Box* LookActivity::card(const std::string& look, bool in_use, float picture_height)
{
    const ui::Prefs& prefs = kit_settings::get().look;
    aurore::Box* box = cadran::kit::card(true, true);
    box->setId("lk_" + look);
    box->setPadding(CARD_PADDING, CARD_PADDING, 16, CARD_PADDING);

    auto* shot = new aurore::Image();
    shot->setHeight(picture_height);
    shot->setScalingType(aurore::ImageScalingType::FILL);
    shot->setCornerRadius(12);
    // The one in use as it is, the others as they start
    const std::string palette = in_use ? prefs.theme_file : look_palette::rule(look).palette;
    shot->setImageFromRes(this->picture(look, palette, aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK));
    box->addView(shot);

    auto* head = new aurore::Box(aurore::Axis::ROW);
    head->setAlignItems(aurore::AlignItems::CENTER);
    head->setMinHeight(32);   // a badge's, with or without one
    head->setMargins(12, 6, 6, 6);
    aurore::Label* name = cadran::kit::display(appearance_flow::label(look), cadran::kit::TEXT_TITLE);
    name->setShrink(1);
    head->addView(name);
    if (this->why == look_extra::Ask::UPGRADE) {
        if (in_use) head->addView(badge(kit_text::str("look_choice/in_use"), "cadran/text3"));
        else if (look == ORDER[0]) head->addView(badge(kit_text::str("look_choice/new"), "cadran/teal"));
    }
    box->addView(head);

    aurore::Label* text = cadran::kit::label(kit_text::str("look_choice/about/" + look), cadran::kit::TEXT_BODY, "cadran/text2");
    text->setSingleLine(false);
    text->setMargins(0, 6, 0, 6);
    box->addView(text);

    box->registerClickAction([this, look](aurore::View*) {
        this->choose(look);
        return true;
    });
    box->addGestureRecognizer(new aurore::TapGestureRecognizer(box));
    return box;
}

void LookActivity::choose(const std::string& look)
{
    if (look == look_extra::appearance(kit_settings::get().look)) return this->pass();
    klog::info("appearance", "'{}' chosen", look);
    start_path::done();   // every screen is built again: this one closes with them
    if (appearance_flow::choose(look)) ui::save_config();
}

void LookActivity::pass()
{
    klog::info("appearance", "'{}' kept", look_extra::appearance(kit_settings::get().look));
    if (look_extra::set_asked(kit_settings::get().look)) ui::save_config();
    aurore::Application::popActivity();
}
