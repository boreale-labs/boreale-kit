// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/loading_activity.hpp"

#include <aurore/cadran/ui/horizon.hpp>

#include "app_id.h"
#include "kit_text.hpp"
#include "util/klog.hpp"

using namespace aurore::literals;

namespace
{
// The image slot of the wordmark (declared by the app).
constexpr const char* WORDMARK_SLOT = APP_ID "/loading/wordmark";
constexpr float SHORE = 634;   // under the step's text, over the hints
}   // namespace

LoadingActivity::~LoadingActivity()
{
    if (this->following) aurore::Application::getThemeChangedEvent()->unsubscribe(this->themeChanged);
}

void LoadingActivity::takeTheme()
{
    // The theme's background and inks (the XML's), so the screen does not
    // flash navy before the first one on the light theme (the icon keeps
    // its tile): there, the wordmark in its inks and the bar in the theme's
    // teal. Else the brand's bar, as the store banner.
    const aurore::ThemeVariant variant = aurore::Application::getPlatform()->getThemeVariant();
    const bool light = variant == aurore::ThemeVariant::LIGHT;
    this->bar->setBrand(!light);
    klog::verbose("loading", "follows the theme: {}", light ? "light" : "dark");

    // The theme's picture behind the screens shows through this one too.
    const bool picture = aurore::Theme::getBackground(variant).hasImage();
    if (picture != this->transparent) {
        this->root->setThemeColor("backgroundColor", picture ? "cadran/none" : "aurore/background");
        this->transparent = picture;
    }

    // The theme's wordmark when it gives one, else the app's for the variant.
    Wordmark wanted = light ? Wordmark::Light : Wordmark::Dark;
    if (aurore::Theme::getPictures(variant).images.count(WORDMARK_SLOT)) wanted = Wordmark::Theme;
    if (wanted == this->shownWordmark) return;
    if (wanted == Wordmark::Theme)
        this->wordmark->setThemeImage(WORDMARK_SLOT);
    else
        this->wordmark->setImageFromRes(wanted == Wordmark::Light ? "img/wordmark-light.png" : "img/wordmark.png");
    this->shownWordmark = wanted;
}

void LoadingActivity::onContentAvailable()
{
    klog::debug("loading", "opened, {}{}", this->mode == Mode::Closing ? "closing" : "starting", this->offerIntro ? ", with the intro" : "");
    this->tagline->setText(aurore::getStr(APP_ID "/loading/tagline"));
    this->showShore();
    this->takeTheme();
    this->themeChanged = aurore::Application::getThemeChangedEvent()->subscribe([this](aurore::ThemeVariant) { this->takeTheme(); });
    this->following = true;
    if (this->offerIntro && this->mode == Mode::Start) {
        this->registerHints();
    } else {
        // The frame's own Ⓑ (back) has nothing under this screen to go back to.
        this->getContentView()->registerAction("", aurore::BUTTON_B, [](aurore::View*) { return true; }, true);
    }
    if (this->mode == Mode::Closing) {
        this->step_text->setText(kit_text::str("loading/step_closing"));
        this->bar->setProgress(1.0f);
        return;
    }
    this->show(Step::Console);
}

void LoadingActivity::showShore()
{
    if (!cadran::horizon::wanted()) return;
    this->shore = new horizon_scene::Hills(SHORE, this->mode == Mode::Closing ? 1.0f : 0.0f);
    this->root->addView(this->shore, 0);
    if (aurore::View* dial = this->getView("loading_dial")) dial->setVisibility(aurore::Visibility::GONE);
}

void LoadingActivity::show(Step step)
{
    // How far the bar is while the step runs: the first screen showing is the
    // end. Its build is the longest part.
    float share = 0.0f;
    klog::debug("loading", "step {}", (int)step);
    switch (step) {
        case Step::Console:
            this->step_text->setText(kit_text::str("loading/step_console"));
            share = 0.15f;
            break;
        case Step::Settings:
            this->step_text->setText(kit_text::str("loading/step_settings"));
            share = 0.45f;
            break;
        case Step::Screen:
            this->step_text->setText(kit_text::str("loading/step_screen"));
            share = 0.8f;
            break;
    }
    if (!this->introStart) this->bar->setProgress(share);
    // Someone is coming home: the windows light up with the steps
    if (this->shore) this->shore->set_lit(step == Step::Console ? 0.15f : step == Step::Settings ? 0.55f : 1.0f);
}

void LoadingActivity::registerHints()
{
    // Ⓐ skips the rest of the intro, Ⓑ quits; both in the hints, on the frame
    // (the anchor's own would not show).
    this->getContentView()->registerAction(kit_text::str("loading/skip"), aurore::BUTTON_A, [this](aurore::View*) {
        klog::info("loading", "intro skipped");
        this->skipped = true;
        return true;
    }, false);
    this->getContentView()->registerAction("hints/exit"_i18n, aurore::BUTTON_B, [](aurore::View*) {
        klog::info("loading", "quitting from the loading screen");
        aurore::Application::quit();
        return true;
    }, false);
}

void LoadingActivity::startIntro()
{
    klog::debug("loading", "intro started, {} ms at least", INTRO_US / 1000);
    this->introStart = aurore::getCPUTimeUsec();
    this->bar->fillOver(1.0f, INTRO_US);
}

bool LoadingActivity::inIntro() const
{
    return this->introStart && !this->skipped && aurore::getCPUTimeUsec() - this->introStart < INTRO_US;
}
