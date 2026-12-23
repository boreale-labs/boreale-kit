// HorizonHome — the main screen of the "horizon" appearance, the same in every
// app (util/appearance): a few places named at the top between L and R, over
// one landscape whose shore shows the app's data (view/horizon_scene). The
// app's mark and name are at the left of the places, the bell at their right.
//
// It is a whole content view, footer included: the app gives it as its main
// screen's when cadran::horizon::wanted(), instead of its sidebar and tabs. What
// a place holds is the app's: it lays it on the Canvas it is given, each time
// the place is shown. A place needs something that takes the focus, as L and R
// are heard from there.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <aurore.hpp>
#include <aurore/cadran/ui/horizon.hpp>

#include "view/horizon_scene.hpp"

namespace horizon_home
{

struct Place
{
    std::string id;      // for show_place(), and the journal
    std::string name;
    // Fills the canvas, empty, and may give the scene a picture of its own
    // (Scene::show_picture); the landscape otherwise.
    std::function<void(horizon_scene::Canvas&, horizon_scene::Scene&)> make;
    // What it says read again, its views kept: every 30 s, when the bell changes and on
    // refresh(), while it is the place shown. Its views are gone once another one is.
    std::function<void()> refresh;
};

struct Setup
{
    std::vector<Place> places;
    std::string        first;   // the place shown first; "" or unknown: the first one
};

class HorizonHome : public aurore::Box
{
  public:
    explicit HorizonHome(Setup what);
    ~HorizonHome() override;

    // The place of that name (its id), the focus on it; false when there is none.
    bool               show_place(const std::string& which);
    const std::string& place_shown() const;

    // The place shown reads what it says again. Called by itself every half minute while the
    // screen is the one on top, and at every notification; by the app when it comes back to it (onResume) or knows of a change.
    void refresh();

    horizon_scene::Scene& scene() { return *this->landscape; }

    // The bar over the landscape again, light over a dark picture (Scene::night): for a place
    // whose picture comes, or goes, once it is shown.
    void dress_bar();

    aurore::View* getDefaultFocus() override { return this->canvas->getDefaultFocus(); }
    void onThemeChanged() override;

  private:
    aurore::View* make_bar(int selected);
    void          fill();

    Setup                  setup;
    horizon_scene::Scene*  landscape = nullptr;
    aurore::Box*           bar       = nullptr;
    cadran::mosaic::Tabs*  tabs      = nullptr;
    horizon_scene::Canvas* canvas    = nullptr;
    aurore::RepeatingTimer timer;
    int                    bell = 0;
};

}   // namespace horizon_home
