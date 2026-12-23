// horizon_scene — what the screens of the "horizon" appearance share, in every
// app (util/appearance; the pieces are Aurore's cadran/ui/horizon.hpp): the
// landscape behind them, whose shore is the line the app's data is on, and what
// is laid over it at the heights of that shore. A main screen of several places
// is made of them (view/horizon_home); a screen of its own (a child's, a game's
// page) takes a Scene and a Canvas:
//
//   this->addView(new horizon_scene::Scene());       // first: behind the rest
//   auto* canvas = new horizon_scene::Canvas();
//   canvas->headline()->set("40 min", left_today, played);
//   canvas->house();
//   horizon::ShoreLine* day = canvas->shore_line();
//   canvas->row(532)->addView(horizon_scene::button("child", "user", child_screen, open));
//
// Heights are those of a screen of 720, whatever the window's. An app copies
// looks/horizon/img and looks/horizon/font of the kit to its resources; without
// the pictures, or in applet mode where none is loaded, Aurore draws hills on
// the same shore: the line and the house stay where they are.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include <aurore.hpp>
#include <aurore/cadran/ui/horizon.hpp>
#include <aurore/cadran/view/cadran_digits.hpp>

#include "util/icon_decode.hpp"
#include "view/scene_pictures.hpp"

namespace horizon_scene
{

// The shore of the landscape's pictures (tools/look_assets.py, HORIZON), and where another
// picture meets the lake.
constexpr float SHORE = 446, PICTURE_SHORE = 452;
// The margins at both sides, as the hints' in Aurore's horizon.theme.
constexpr float SIDES = 64;
// What may stand on the line, over it.
constexpr float ABOVE_LINE = 150;

// The landscape, night or dawn after the theme, or a picture of the app's over the lake.
class Scene : public cadran::mosaic::Landscape
{
  public:
    Scene();

    // The night or the dawn. Nothing when it is there already.
    void show_landscape();
    // `picture` (a game's banner, 16:9) fills the sky, trees in front of it, the lake under it
    // mirroring it. False, and the landscape shown, when it is empty or no picture may be loaded.
    // Decode it no larger than it needs (icon_decode::decode's bounds): 854 x 480 is 1.6 MB.
    bool show_picture(const icon_decode::Pixels& picture);
    // How many times what is shown was chosen: the same number, nothing was.
    int changes() const { return this->chosen; }

    // The textures freed at once, hills drawn in their place; show_landscape() brings them back.
    void release();
    // What the textures take now, in bytes.
    size_t bytes() const { return this->pictures.bytes() + this->own_bytes; }

    void onThemeChanged() override;

  private:
    enum class Shown { NOTHING, LANDSCAPE, PICTURE };

    void drop_picture();
    void load();   // the files of what is shown, in the theme's colours

    scene_pictures::ScenePictures pictures{ *this };
    aurore::Image*                own       = nullptr;   // the app's picture
    size_t                        own_bytes = 0;
    int                           chosen    = 0;
    Shown                         shown     = Shown::NOTHING;
};

// The house by the lake and its pines, its windows lit, mirrored in the water: where the line
// ends. Drawn, without a picture, so it is there in applet mode too and at any size. It takes
// no focus.
class House : public aurore::View
{
  public:
    // `scale` 0.8 at the end of the line, more where the house is the subject.
    explicit House(float scale = 0.8f);

    // From its ground to the top of its roof and pines: how far over the shore it is put.
    float tall() const;

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
              aurore::FrameContext* ctx) override;

  private:
    void draw_place(NVGcontext* vg, bool mirrored);

    float scale;
};

// The large words of a place: what it says in a figure or a name, what that is, and more under.
class Headline : public aurore::Box
{
  public:
    enum class Kind
    {
        FIGURE,   // "40 min", "62 %": the largest text of the screen
        NAME,     // a game's name, a sentence: smaller when it is long, then cut
    };

    explicit Headline(Kind kind = Kind::FIGURE);

    // An empty one leaves no room.
    void set(const std::string& figure, const std::string& title, const std::string& note = "");

  private:
    CadranDigits*  figure = nullptr;   // of a FIGURE
    aurore::Label* name   = nullptr;   // of a NAME
    aurore::Label* title  = nullptr;
    aurore::Label* note   = nullptr;
};

// What is laid over the landscape, each at its height on it. It fills what is under the top
// bar, or a whole screen.
class Canvas : public aurore::Box
{
  public:
    // `under`: how much of the screen is over it.
    explicit Canvas(float under = 0);

    // `view`, its top `y` px down a screen of 720, between both margins.
    void put(aurore::View* view, float y);

    Headline* headline(Headline::Kind kind = Headline::Kind::FIGURE);
    // The line on the shore, empty: set_range(), set_parts()... The house goes first, behind it.
    cadran::horizon::ShoreLine* shore_line();
    // At the end of the line, on the landscape's shore: not over a picture of the app's, whose
    // trees are there.
    House* house();
    // Buttons side by side, at the middle of their row; spacer() between two pushes what
    // follows to the right.
    aurore::Box* row(float y);

  private:
    float under;
};

// A pill of a row. `id`: for focus and the journal, which says what was opened.
aurore::Box* button(const std::string& id, const std::string& icon, const std::string& text, std::function<void()> open);
aurore::View* spacer();
// A line of text beside the buttons or under them; `strong` in the look's bold face.
aurore::Label* words(const std::string& text, float size = 20, const char* ink = "cadran/text2", bool strong = false);

}   // namespace horizon_scene
