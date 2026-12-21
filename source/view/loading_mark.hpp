// LoadingMark — the app's icon (its resource img/app_icon.png) drawn at the
// view's size for the loading screen, its corners rounded, over Aurore's
// aurora glow, which breathes from teal to violet while the app starts. Brand
// colours, not the theme's: the loading screen looks the same in both themes,
// like the store banner. A theme may replace the icon: with its picture of
// the image slot "<app id>/loading/art", when the app declares it
// (Theme::addImageSlot), else with its logo, drawn whole in the view; the icon
// until it is loaded, or when it cannot be read. It follows the theme as it
// changes. The app registers `create` for the screen's XML
// (`registerXMLView("LoadingMark", LoadingMark::create)`).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <aurore/core/theme_image.hpp>

#include <memory>

class LoadingMark : public aurore::View
{
  public:
    LoadingMark();

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              aurore::Style style, aurore::FrameContext* ctx) override;

    void onThemeChanged() override;

    static aurore::View* create();

  private:
    bool still = false;   // desktop smoke test: the glow at rest
    // The theme's pictures for the variant in use: its loading picture,
    // its logo (nullptr without one).
    std::shared_ptr<aurore::ThemeImage> art, logo;
    void takeThemePictures();
};
