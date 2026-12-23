// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/prefs_rows.hpp"

#include <string_view>
#include <utility>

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

namespace prefs_rows
{

using settings_lines::Line;

namespace
{
int effects_index(const std::string& value)
{
    for (size_t i = 0; i < sizeof(ui::EFFECTS) / sizeof(ui::EFFECTS[0]); i++)
        if (value == ui::EFFECTS[i]) return static_cast<int>(i);
    return 0;
}

// The look worn, by its name.
std::string appearance_name()
{
    const auto offered = appearance_flow::choices();
    return appearance_flow::label(offered[appearance::selected(look_extra::appearance(kit_settings::get().look), offered)]);
}

const char* icon_of(std::string_view id)
{
    for (const Icon& i : TILES)
        if (id == i.id) return i.icon;
    for (const Icon& i : ICONS)
        if (id == i.id) return i.icon;
    return "";
}

Line picker(const char* id, std::string title, std::function<std::string()> value, std::function<void(std::function<void()>)> act)
{
    return settings_lines::value(id, icon_of(id), std::move(title), std::move(value), std::move(act));
}

Line toggle(const char* id, std::string title, std::function<bool()> on, std::function<void(bool)> set)
{
    return settings_lines::toggle(id, icon_of(id), std::move(title), std::move(on), std::move(set));
}

// `line` with its help (view/setting_help), under its name in the catalog.
Line helped(Line line, const char* name)
{
    line.help = std::string("kit/setting_help/") + name;
    return line;
}

// One of the kit's own switches: kept in its settings, saved at once.
Line setting(const char* id, const char* key, bool kit_settings::Settings::*field, std::function<void(bool)> then = {})
{
    return toggle(id, kit_text::str(key), [field]() { return kit_settings::get().*field; }, [field, then = std::move(then)](bool on) {
        kit_settings::get().*field = on;
        ui::save_config();
        if (then) then(on);
    });
}
}   // namespace

Line language()
{
    return picker(ID_LANGUAGE, aurore::getStr("cadran/tools/language"), []() { return ui::language_name(true); }, ui::pick_language);
}

Line theme()
{
    return picker(ID_THEME, aurore::getStr("cadran/tools/theme"), []() { return ui::theme_name(true); }, ui::pick_theme);
}

// The colours: the app's, Aurore's presets or the user's theme files.
Line palette()
{
    return picker(ID_PALETTE, aurore::getStr("cadran/tools/palette"), ui::palette_name, ui::pick_palette);
}

Line text_size()
{
    return picker(ID_TEXT_SIZE, kit_text::str("prefs/text_size"), []() { return ui::text_size_name(true); }, ui::pick_text_size);
}

Line effects()
{
    const auto name = [](int i) { return kit_text::str(std::string("prefs/effects_values/") + ui::EFFECTS[i]); };
    return helped(picker(ID_EFFECTS, kit_text::str("prefs/effects"), [name]() { return name(effects_index(kit_settings::get().look.effects)); },
                  [](std::function<void()> after) {
        std::vector<std::string> labels;
        for (const char* e : ui::EFFECTS) labels.push_back(kit_text::str(std::string("prefs/effects_values/") + e));
        // Automatic as Text size's (full on the TV), full, and still.
        const std::vector<std::string> icons = { "tv", "sparkle", "pause" };
        static_assert(sizeof(ui::EFFECTS) / sizeof(ui::EFFECTS[0]) == 3, "an icon for each choice");
        ui::pick(kit_text::str("prefs/effects"), labels, effects_index(kit_settings::get().look.effects), [after](int i) {
            klog::info("prefs", "effects: {} -> {}", kit_settings::get().look.effects, ui::EFFECTS[i]);
            kit_settings::get().look.effects = ui::EFFECTS[i];   // the next frame draws by it
            ui::save_config();
            after();
        }, true, {}, icons);
    }), "effects");
}

// The app's own look, or another profile Aurore has: large tiles, a
// landscape, the system's (action/appearance_flow).
Line appearance()
{
    Line line = picker(ID_APPEARANCE, kit_text::str("prefs/appearance"), appearance_name, [](std::function<void()> after) {
        const auto               choices = appearance_flow::choices();
        std::vector<std::string> labels;
        for (const auto& c : choices) labels.push_back(appearance_flow::label(c));
        const int current = static_cast<int>(appearance::selected(look_extra::appearance(kit_settings::get().look), choices));
        ui::pick(kit_text::str("prefs/appearance"), labels, current, [after, choices](int i) {
            if (!look_extra::set_appearance(kit_settings::get().look, choices[i])) return;
            appearance_flow::apply(true);
            ui::save_config();
            after();
        });
    });
    line.applies = []() { return appearance_flow::choices().size() > 1; };
    return line;
}

// The language, theme, text size and effects shared with the other Boréale
// homebrews: turned on, the app's become theirs at its next start.
Line look_shared(const Hooks& hooks)
{
    return helped(toggle(ID_LOOK, kit_text::str("prefs/look_shared"), hooks.look_shared, hooks.set_look_shared), "look_shared");
}

Line intro(const Hooks& hooks)
{
    return toggle(ID_INTRO, kit_text::str("prefs/intro"), hooks.intro, hooks.set_intro);
}

// Seasonal decor: the garland, firs, snow and sleigh of the holidays.
Line festive()
{
    return toggle(ID_FESTIVE, ui::festive_setting_label(), []() { return look_extra::festive(kit_settings::get().look); }, [](bool on) {
        if (look_extra::set_festive(kit_settings::get().look, on)) ui::save_config();   // else refused: the switch goes back
    });
}

// The HOME light of the controllers as a status; turned on, it flashes once.
Line controller_led()
{
    return helped(setting(ID_LED, "prefs/controller_led", &kit_settings::Settings::controller_led, [](bool on) { led_flow::set_enabled(on, true); }), "controller_led");
}

// A short vibration of the controller at a confirmation, a task done or an
// error (ui/haptics); off until turned on, and it shows what it does once.
Line haptics()
{
    return helped(setting(ID_HAPTICS, "prefs/haptics", &kit_settings::Settings::haptics, [](bool on) {
        if (on) ui::haptic(::haptics::Event::CONFIRM);
    }), "haptics");
}

// The app once a month at start-up (action/support_flow).
Line support()
{
    return setting(ID_SUPPORT, "prefs/support_reminder", &kit_settings::Settings::support_reminder);
}

// The console's automatic sleep off for as long as the app runs (the long
// jobs hold it on their own, util/keep_awake).
Line keep_awake()
{
    return helped(setting(ID_AWAKE, "prefs/keep_awake", &kit_settings::Settings::keep_awake, [](bool on) { ::keep_awake::set_always(on); }), "keep_awake");
}

Line notices_remind()
{
    return helped(setting(ID_NOTICES_REMIND, "prefs/notices_remind", &kit_settings::Settings::notices_ack_remind, [](bool) { notices::apply_preferences(); }), "notices_remind");
}

Line notices_others()
{
    return helped(setting(ID_NOTICES_OTHERS, "prefs/notices_others", &kit_settings::Settings::notices_others, [](bool) { notices::apply_preferences(); }), "notices_others");
}

Rows::Rows(Hooks h)
    : hooks(std::move(h))
{
}

void Rows::add(aurore::Box* column, settings_lines::Lines lines)
{
    this->blocks.push_back(std::make_unique<settings_rows::Rows>(column, std::move(lines)));
    this->blocks.back()->set_on_change([this]() {
        this->refresh();
        if (this->on_change) this->on_change();
    });
}

void Rows::add_look(aurore::Box* column)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("prefs/section_app"));
    header->setMarginBottom(8);
    column->addView(header);
    this->add(column, { language(), theme(), palette(), text_size(), effects(), appearance(), look_shared(this->hooks) });
}

void Rows::add_reminders(aurore::Box* column)
{
    this->add(column, { intro(this->hooks), festive(), controller_led(), haptics(), support(), keep_awake() });
}

void Rows::add_notices(aurore::Box* column)
{
    this->add(column, { notices_remind(), notices_others() });
}

void Rows::refresh()
{
    const auto& cfg = kit_settings::get();
    klog::verbose("prefs", "refresh: effects {}, appearance {}, festive {}, controller light {}, haptics {}, support reminder {}, keep awake {}", cfg.look.effects,
                  look_extra::appearance(cfg.look), look_extra::festive(cfg.look), cfg.controller_led, cfg.haptics, cfg.support_reminder, cfg.keep_awake);
    for (const auto& block : this->blocks) block->refresh();
}

}   // namespace prefs_rows
