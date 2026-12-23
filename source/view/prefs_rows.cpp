// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/prefs_rows.hpp"

#include <aurore/cadran/ui/prefs.hpp>

#include "action/appearance_flow.hpp"
#include "action/led_flow.hpp"
#include "action/notices.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/festive_overlay.hpp"
#include "ui/haptics.hpp"
#include "util/appearance.hpp"
#include "util/keep_awake.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/look_extra.hpp"
#include "view/setting_help.hpp"

namespace prefs_rows
{

namespace
{
int effects_index(const std::string& value)
{
    for (size_t i = 0; i < sizeof(ui::EFFECTS) / sizeof(ui::EFFECTS[0]); i++)
        if (value == ui::EFFECTS[i]) return static_cast<int>(i);
    return 0;
}

aurore::DetailCell* picker(aurore::Box* column, const char* id, const std::string& title, std::function<void()> act)
{
    auto* cell = new aurore::DetailCell();
    cell->setId(id);
    cell->setText(title);
    cell->registerClickAction([act, id](aurore::View*) {
        klog::debug("prefs", "A: {}", id);
        act();
        return true;
    });
    column->addView(cell);
    return cell;
}

aurore::BooleanCell* toggle(aurore::Box* column, const char* id, const std::string& title, bool on, std::function<void(bool)> set)
{
    auto* cell = new aurore::BooleanCell();
    cell->setId(id);
    cell->init(title, on, [id, set](bool now) {
        klog::info("prefs", "{}: {}", id, now);
        set(now);
    });
    column->addView(cell);
    return cell;
}
}   // namespace

Rows::Rows(Hooks h)
    : hooks(std::move(h))
{
}

void Rows::add_look(aurore::Box* column)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("prefs/section_app"));
    header->setMarginBottom(8);
    column->addView(header);

    const auto again = [this]() { this->refresh(); if (this->on_change) this->on_change(); };
    this->language  = picker(column, ID_LANGUAGE, aurore::getStr("cadran/tools/language"), [again]() { ui::pick_language(again); });
    this->theme     = picker(column, ID_THEME, aurore::getStr("cadran/tools/theme"), [again]() { ui::pick_theme(again); });
    // The colours: the app's, Aurore's presets or the user's theme files.
    this->palette   = picker(column, ID_PALETTE, aurore::getStr("cadran/tools/palette"), [again]() { ui::pick_palette(again); });
    this->text_size = picker(column, ID_TEXT_SIZE, kit_text::str("prefs/text_size"), [again]() { ui::pick_text_size(again); });
    this->effects   = picker(column, ID_EFFECTS, kit_text::str("prefs/effects"), [again]() {
        std::vector<std::string> labels;
        for (const char* e : ui::EFFECTS) labels.push_back(kit_text::str(std::string("prefs/effects_values/") + e));
        // Automatic as Text size's (full on the TV), full, and still.
        const std::vector<std::string> icons = { "tv", "sparkle", "pause" };
        static_assert(sizeof(ui::EFFECTS) / sizeof(ui::EFFECTS[0]) == 3, "an icon for each choice");
        ui::pick(kit_text::str("prefs/effects"), labels, effects_index(kit_settings::get().look.effects), [again](int i) {
            klog::info("prefs", "effects: {} -> {}", kit_settings::get().look.effects, ui::EFFECTS[i]);
            kit_settings::get().look.effects = ui::EFFECTS[i];   // the next frame draws by it
            ui::save_config();
            again();
        }, true, {}, icons);
    });
    setting_help::attach(this->effects, "kit/setting_help/effects");
    // Appearance: the app's own look, or another profile Aurore has: large
    // tiles, the system's (action/appearance_flow).
    const auto choices = appearance_flow::choices();
    if (choices.size() > 1)
    {
        this->appearance = picker(column, ID_APPEARANCE, kit_text::str("prefs/appearance"), [again, choices]() {
            std::vector<std::string> labels;
            for (const auto& c : choices) labels.push_back(appearance_flow::label(c));
            const int current = static_cast<int>(appearance::selected(look_extra::appearance(kit_settings::get().look), choices));
            ui::pick(kit_text::str("prefs/appearance"), labels, current, [again, choices](int i) {
                if (!look_extra::set_appearance(kit_settings::get().look, choices[i])) return;
                appearance_flow::apply(true);
                ui::save_config();
                again();
            });
        });
    }
    else klog::debug("prefs", "appearance: Aurore has no other profile for this system, row not shown");
    // The language, theme, text size and effects shared with the other Boréale
    // homebrews: turned on, the app's become theirs at its next start.
    this->look_shared = toggle(column, ID_LOOK, kit_text::str("prefs/look_shared"),
                               this->hooks.look_shared ? this->hooks.look_shared() : false, [this](bool on) {
        if (this->hooks.set_look_shared) this->hooks.set_look_shared(on);
    });
    setting_help::attach(this->look_shared, "kit/setting_help/look_shared");
}

void Rows::add_reminders(aurore::Box* column)
{
    this->intro = toggle(column, ID_INTRO, kit_text::str("prefs/intro"), this->hooks.intro ? this->hooks.intro() : false, [this](bool on) {
        if (this->hooks.set_intro) this->hooks.set_intro(on);
    });
    // Seasonal decor: the garland, firs, snow and sleigh of the holidays.
    this->festive = toggle(column, ID_FESTIVE, ui::festive_setting_label(), look_extra::festive(kit_settings::get().look), [this](bool on) {
        if (look_extra::set_festive(kit_settings::get().look, on)) ui::save_config();
        else this->festive->setOn(!on, false);
    });
    // The HOME light of the controllers as a status; turned on, it flashes once.
    this->controller_led = toggle(column, ID_LED, kit_text::str("prefs/controller_led"), kit_settings::get().controller_led, [](bool on) {
        klog::info("prefs", "controller light: {} -> {}", kit_settings::get().controller_led, on);
        kit_settings::get().controller_led = on;
        led_flow::set_enabled(on, true);
        ui::save_config();
    });
    setting_help::attach(this->controller_led, "kit/setting_help/controller_led");
    // A short vibration of the controller at a confirmation, a task done or an
    // error (ui/haptics); off until turned on, and it shows what it does once.
    this->haptics = toggle(column, ID_HAPTICS, kit_text::str("prefs/haptics"), kit_settings::get().haptics, [](bool on) {
        kit_settings::get().haptics = on;
        klog::info("prefs", "haptic feedback: {}", on ? "on" : "off");
        ui::save_config();
        if (on) ui::haptic(haptics::Event::CONFIRM);
    });
    setting_help::attach(this->haptics, "kit/setting_help/haptics");
    // The app once a month at start-up (action/support_flow).
    this->support = toggle(column, ID_SUPPORT, kit_text::str("prefs/support_reminder"), kit_settings::get().support_reminder, [](bool on) {
        kit_settings::get().support_reminder = on;
        ui::save_config();
    });
    // The console's automatic sleep off for as long as the app runs (the long
    // jobs hold it on their own, util/keep_awake).
    this->awake = toggle(column, ID_AWAKE, kit_text::str("prefs/keep_awake"), kit_settings::get().keep_awake, [](bool on) {
        kit_settings::get().keep_awake = on;
        keep_awake::set_always(on);
        ui::save_config();
    });
    setting_help::attach(this->awake, "kit/setting_help/keep_awake");
}

void Rows::add_notices(aurore::Box* column)
{
    this->notices_remind = toggle(column, ID_NOTICES_REMIND, kit_text::str("prefs/notices_remind"),
                                  kit_settings::get().notices_ack_remind, [](bool on) {
        kit_settings::get().notices_ack_remind = on;
        ui::save_config();
        notices::apply_preferences();
    });
    setting_help::attach(this->notices_remind, "kit/setting_help/notices_remind");
    this->notices_others = toggle(column, ID_NOTICES_OTHERS, kit_text::str("prefs/notices_others"),
                                  kit_settings::get().notices_others, [](bool on) {
        kit_settings::get().notices_others = on;
        ui::save_config();
        notices::apply_preferences();
    });
    setting_help::attach(this->notices_others, "kit/setting_help/notices_others");
}

void Rows::refresh()
{
    const auto& cfg = kit_settings::get();
    klog::verbose("prefs", "refresh: effects {}, appearance {}, festive {}, controller light {}, haptics {}, support reminder {}, keep awake {}", cfg.look.effects,
                  look_extra::appearance(cfg.look), look_extra::festive(cfg.look), cfg.controller_led, cfg.haptics, cfg.support_reminder, cfg.keep_awake);
    if (this->language) this->language->setDetailText(ui::language_name(true));
    if (this->theme) this->theme->setDetailText(ui::theme_name(true));
    if (this->palette) this->palette->setDetailText(ui::palette_name());
    if (this->text_size) this->text_size->setDetailText(ui::text_size_name(true));
    if (this->effects) this->effects->setDetailText(kit_text::str(std::string("prefs/effects_values/") + ui::EFFECTS[effects_index(cfg.look.effects)]));
    if (this->appearance) {
        const auto offered = appearance_flow::choices();
        this->appearance->setDetailText(appearance_flow::label(offered[appearance::selected(look_extra::appearance(cfg.look), offered)]));
    }
    if (this->look_shared && this->hooks.look_shared) this->look_shared->setOn(this->hooks.look_shared(), false);
    if (this->intro && this->hooks.intro) this->intro->setOn(this->hooks.intro(), false);
    if (this->festive) this->festive->setOn(look_extra::festive(cfg.look), false);
    if (this->controller_led) this->controller_led->setOn(cfg.controller_led, false);
    if (this->haptics) this->haptics->setOn(cfg.haptics, false);
    if (this->support) this->support->setOn(cfg.support_reminder, false);
    if (this->awake) this->awake->setOn(cfg.keep_awake, false);
    if (this->notices_remind) this->notices_remind->setOn(cfg.notices_ack_remind, false);
    if (this->notices_others) this->notices_others->setOn(cfg.notices_others, false);
}

}   // namespace prefs_rows
