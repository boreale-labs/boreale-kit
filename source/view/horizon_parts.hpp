// horizon_parts — what the screens of the "horizon" appearance lay over their
// landscape, besides view/horizon_scene, in every app: a row of buttons that
// fits in any language, a pane of glass, the place of a server's message, the
// sheet that leads to every tab, and light words over a dark picture.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <aurore.hpp>

namespace horizon_parts
{

// Actions side by side. Where a language or the larger text needs more than the
// width, some of their parts go.
class Actions : public aurore::Box
{
  public:
    Actions();

    // `view` at the end, never narrower than it needs.
    void add(aurore::View* view);
    // Empty again.
    void reset();
    // Left out in this order, the first first.
    void may_go(std::vector<aurore::View*> views);
    // What was left out back in its place, to be measured again: another text is in one of them.
    void again();

    void onLayout() override;

  private:
    bool over();

    std::vector<std::vector<aurore::View*>> optional;
    size_t                                  gone = 0;   // how many of `optional` are left out
    bool                                    asked = false;
    std::shared_ptr<bool>                   alive = std::make_shared<bool>(true);
};

// The theme's surface, the landscape seen through it, with a thin edge.
class Glass : public aurore::Box
{
  public:
    explicit Glass(aurore::Axis axis, float radius = 18);
    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
              aurore::FrameContext* ctx) override;

  private:
    float radius;
};

// Where a server's message shows (action/message_flow) on a main screen that leaves no room
// for both it and its header: in place of the header, which comes back once it is dealt with.
class MessagePlace : public aurore::Box
{
  public:
    // `home` holds the header, the one with the view "cadran_mark" in it. `sides`: the
    // screen's margins. `height`: the header's, when what is under it must not move.
    MessagePlace(aurore::Box& home, float sides, float height = 0);

    // The slot fills and empties by itself
    void onLayout() override;

  private:
    aurore::Box*          slot;
    aurore::View*         header = nullptr;
    float                 height;
    const aurore::View*   tightened = nullptr;   // compared, never read
    std::shared_ptr<bool> alive     = std::make_shared<bool>(true);
};

// One of the app's tabs, in the sheet that lists them all.
struct Tab
{
    std::string           name;
    std::string           icon;
    int                   count = 0;   // what is to do there, in amber; 0: not said
    std::function<void()> open;        // over the sheet, which stays: B comes back to it, on the same row
    std::string           note;        // a line under the name, what the tab holds; empty: none
    std::function<int()>  recount;     // `count` read again each time the sheet is shown; unset: it stays
};

// The menu of a main screen that has only a few places (＋): a sheet at the side with
// the app's tabs, a row each (view/section_row).
void open_all_tabs(const std::string& title, std::vector<Tab> tabs);

// ---- Over a dark picture

// `view` and what is in it drawn as in the dark theme, its focus too, whatever the theme is:
// for words over a game's picture, which stays dark in the light theme
// (horizon_scene::Scene::show_picture with `night`). `on` false: as the theme again. A view that
// changes its colours by itself, or is added later, needs it said again.
void wear_night(aurore::View* view, bool on = true);

// The colours behind wear_night() after a change of theme or palette; Scene calls it.
void refresh_night();

}   // namespace horizon_parts
