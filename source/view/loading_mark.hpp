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

    // No movement: the glow at rest, no curtains (a single frame, ui/pin_backdrop).
    void setStill() { still = true; }

    // The aurora's three curtains, from teal to violet, `half` to each side of
    // (cx, cy), swaying by `sway`, where they are `seconds` into their loop.
    static void draw_aurora(NVGcontext* vg, float cx, float cy, float half, float sway, double seconds, float alpha);

  private:
    bool still = false;   // desktop smoke test, setStill(): the glow at rest
    // The theme's pictures for the variant in use: its loading picture,
    // its logo (nullptr without one).
    std::shared_ptr<aurore::ThemeImage> art, logo;
    void takeThemePictures();
};
