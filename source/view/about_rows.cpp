// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/about_rows.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/view/cadran_digits.hpp>

#include "app_id.h"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/funding.hpp"

namespace about_rows
{

std::string version_text(int release_pr, const std::string& shown)
{
    std::string version = shown.empty() ? app::version() : shown;
    // A build of the release pull request is not the release: say which one.
    if (release_pr > 0) version += " · " + kit_text::str("about/release_candidate", release_pr);
    if (!app::commit().empty()) version += " · " + app::commit();
    std::string text = kit_text::str("about/version", version);
    if (app::read_only()) text += " · " + kit_text::str("about/flag_read_only");
    if (app::dev_mode()) text += " · " + kit_text::str("about/flag_dev");
    return text;
}

Rows::Rows(Hooks h)
    : hooks(std::move(h))
{
}

void Rows::press()
{
    if (app::dev_mode()) {
        klog::debug("about", "version press ignored: developer mode already on");
        ui::notify(kit_text::str("dev/already_on"));
        return;
    }
    const int left = this->presses.press(static_cast<int64_t>(aurore::getCPUTimeUsec()));
    klog::verbose("about", "version press, {} left", left);
    if (left > 0) {
        if (left == 1) ui::notify(kit_text::str("dev/presses_left_one"));
        else if (left <= 3) ui::notify(kit_text::str("dev/presses_left", left));
        return;
    }
    klog::info("about", "developer mode turned on by seven presses");
    if (this->hooks.turn_dev_mode_on) this->hooks.turn_dev_mode_on();
    ui::on_mode_changed();
}

void Rows::add_hero(aurore::Box* column)
{
    aurore::Box* hero = cadran::kit::top_card(false);
    hero->setAxis(aurore::Axis::ROW);
    hero->setAlignItems(aurore::AlignItems::CENTER);
    hero->setMarginTop(10);
    hero->setMarginBottom(6);
    hero->setPadding(24, 30, 24, 30);
    // Ⓐ opens every version's notes; seven presses of a hidden Ⓨ turn the
    // developer tools on.
    hero->setFocusable(true);
    if (this->hooks.open_notes) {
        hero->registerAction(kit_text::str("about/notes_hint"), aurore::BUTTON_A, [this](aurore::View*) {
            klog::info("about", "A: release notes");
            this->hooks.open_notes();
            return true;
        }, false, false, aurore::SOUND_CLICK);
    }
    hero->registerAction("", aurore::BUTTON_Y, [this](aurore::View*) {
        this->press();
        return true;
    }, true, false, aurore::SOUND_CLICK);
#if !defined(__SWITCH__) && !defined(__EMSCRIPTEN__)
    // The desktop build: the keyboard has no Ⓨ, so the Y key (smoke test).
    hero->registerAction(aurore::AuroreKeyCombination(aurore::AURORE_KBD_KEY_Y), [this](aurore::View*) {
        this->press();
        return true;
    });
#endif

    auto* badge = new aurore::Box(aurore::Axis::ROW);
    badge->setWidth(84);
    badge->setHeight(84);
    badge->setCornerRadius(24);
    badge->setShrink(0);
    badge->setThemeColor("backgroundColor", "cadran/teal_soft");
    badge->setAlignItems(aurore::AlignItems::CENTER);
    badge->setJustifyContent(aurore::JustifyContent::CENTER);
    badge->setMarginRight(22);
    badge->addView(cadran::kit::icon("mark", 52, "cadran/teal"));
    hero->addView(badge);

    auto* text = new aurore::Box(aurore::Axis::COLUMN);
    text->setGrow(1.0f);
    text->setWidth(0);
    auto* name = new CadranDigits();
    name->setText(APP_NAME);
    name->setFontSize(36);
    text->addView(name);
    this->version_line = cadran::kit::label("", 16, "cadran/text2");
    this->version_line->setMarginTop(4);
    text->addView(this->version_line);
    aurore::Label* tagline = cadran::kit::label(this->hooks.tagline, 15, "cadran/text3");
    tagline->setMarginTop(6);
    text->addView(tagline);
    hero->addView(text);
    column->addView(hero, 0);
    this->refresh();
}

void Rows::add_help(aurore::Box* column)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("about/section_help"));
    header->setMarginTop(24);
    header->setMarginBottom(8);
    column->addView(header);

    if (this->hooks.open_help) {
        auto* help = new aurore::DetailCell();
        help->setId(ID_HELP);
        help->setText(kit_text::str("prefs/help"));
        help->registerClickAction([this](aurore::View*) {
            klog::debug("about", "A: help and diagnostics");
            this->hooks.open_help();
            return true;
        });
        column->addView(help);
    }
    if (this->hooks.open_dev) {
        this->dev = new aurore::DetailCell();
        this->dev->setId(ID_DEV);
        this->dev->setText(kit_text::str("dev/section"));
        this->dev->registerClickAction([this](aurore::View*) {
            klog::debug("about", "A: developer");
            this->hooks.open_dev();
            return true;
        });
        column->addView(this->dev);
    }
}

void Rows::add_credits(aurore::Box* column)
{
    auto* credits = new aurore::DetailCell();
    credits->setId(ID_CREDITS);
    credits->setMarginTop(24);
    credits->setText(kit_text::str("about/credits_open"));
    credits->setDetailText("GPLv3 ›");
    // Who made it, what it builds on, its licence and its source as a QR
    // code: one dialog.
    credits->registerClickAction([this](aurore::View*) {
        klog::info("about", "A: credits opened");
        const auto line = [](const std::string& title, const std::string& value) { return kit_text::str("about/credit_line", title, value); };
        std::string text = line(kit_text::str("about/credit_author"), "JigSawFr");
        for (const auto& [title, value] : this->hooks.credits) text += "\n" + line(title, value);
        text += "\n" + line(kit_text::str("about/credit_ui"), "Aurore (Apache 2.0)");
        text += "\n" + line(kit_text::str("about/credit_family"), "Boréale (boreale.dev)");
        text += "\n" + line(kit_text::str("about/credit_license"), "GPLv3");
        text += "\n" + line(kit_text::str("about/credit_source"), app::repo_url());
        ui::qr_dialog(text, app::repo_url());
        return true;
    });
    column->addView(credits);
}

void Rows::add_support(aurore::Box* column)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("about/section_support"));
    header->setMarginTop(24);
    header->setMarginBottom(8);
    column->addView(header);

    auto* note = new aurore::Label();
    note->setText(kit_text::str("about/support_note"));
    note->setSingleLine(false);
    note->setFontSize(20);
    note->setMarginBottom(6);
    note->setThemeColor("textColor", "cadran/text3");
    column->addView(note);

    auto* cards = new aurore::Box(aurore::Axis::ROW);
    cards->setJustifyContent(aurore::JustifyContent::SPACE_EVENLY);
    cards->setMarginTop(8);
    cards->addView(funding::cards(180, true));
    column->addView(cards);
}

void Rows::refresh()
{
    if (this->dev) ui::set_visible(this->dev, app::dev_mode());
    if (!this->version_line) return;
    // The newer release the last update check found, in amber.
    bool newer = false;
    const std::string status = this->hooks.newer_status ? this->hooks.newer_status(&newer) : std::string();
    klog::verbose("about", "refresh: newer release known {}", newer);
    this->version_line->setText(newer && !status.empty() ? status : version_text(this->hooks.release_pr ? this->hooks.release_pr() : 0,
                                                                          this->hooks.display_version ? this->hooks.display_version() : std::string()));
    this->version_line->setThemeColor("textColor", newer ? "cadran/amber" : "cadran/text2");
}

}   // namespace about_rows
