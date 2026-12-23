// ScenePictures — the pictures of a landscape (Aurore's mosaic::Landscape)
// behind a main screen, whichever look it is of (view/mosaic_home,
// view/horizon_scene): those of the theme on screen alone, read and decoded
// off the UI thread, then made textures one per frame, so that the screen is
// there from the first frame and its landscape a moment later.
//
// None is loaded in applet (album) mode, where memory is short, nor when the
// theme has a picture of its own behind every screen.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <aurore.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <aurore/cadran/ui/mosaic.hpp>

namespace scene_pictures
{

// A picture of the landscape: two PNG or JPEG of the resources ("img/home/sky_dark.jpg"),
// one for each theme, and where it stands on a screen of 1280 x 720.
struct Picture
{
    std::string dark;
    std::string light;
    float       x = 0, y = 0;
    float       width = 1280, height = 720;
};

// Whether a picture may be shown now; the journal says why not. A theme's picture behind every
// screen comes first, unless `over_landscape`: the palette Landscape (looks/landscape) is the
// same place, at other heights, and a look whose shore carries figures needs its own there.
bool allowed(bool over_landscape = false);

class ScenePictures
{
  public:
    // `of` holds them, and outlives this.
    explicit ScenePictures(cadran::mosaic::Landscape& of, bool over_landscape = false) : landscape(of), over(over_landscape) {}

    // In place of those shown, from the furthest, for the theme in use.
    void show(const std::vector<Picture>& pictures);
    // Their textures freed at once. What else the landscape holds stays.
    void release();
    // What the textures take now, in bytes.
    size_t bytes() const { return this->taken; }
    // The theme changed since show(): those of its other variant, or it has a picture of its
    // own behind every screen now, or no longer. show() again.
    bool outdated() const;

  private:
    struct Decoded;

    void place(std::shared_ptr<std::vector<Decoded>> all, size_t next);

    cadran::mosaic::Landscape&  landscape;
    bool                        over;             // allowed()'s over_landscape
    std::vector<aurore::Image*> views;            // of the landscape
    int                         generation = 0;   // a load a release overtook changes nothing
    size_t                      taken      = 0;
    aurore::ThemeVariant        variant{};
    bool                        covered = false;  // the theme had a picture of its own then
    ui::Alive                   alive = ui::make_alive();
};

}   // namespace scene_pictures
