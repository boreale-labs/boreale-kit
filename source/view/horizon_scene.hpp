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
// Screen is such a screen ready made, with its top bar and its footer.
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
// The height of the bar at the top (cadran::horizon::top_bar).
constexpr float BAR = 84;
// What may stand on the line, over it.
constexpr float ABOVE_LINE = 150;

// How a picture of the app's is shown.
struct PictureLook
{
    float shore = PICTURE_SHORE;   // how far down it meets the lake
    // A dark veil behind the words in the light theme too: a game's picture is often dark, and a
    // pale veil over it is only grey.
    bool night = false;
};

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
    bool show_picture(const icon_decode::Pixels& picture, PictureLook look = {});
    // A picture is shown under a dark veil, whatever the theme: what is over it wears the night
    // (horizon_parts::wear_night), and what is under the shore does not.
    bool night() const { return this->shown == Shown::PICTURE && this->look.night; }
    // How many times what is shown was chosen: the same number, nothing was.
    int changes() const { return this->chosen; }

    // The textures freed at once, hills drawn in their place; show_landscape() brings them back.
    void release();
    // What the textures take now, in bytes.
    size_t bytes() const { return this->pictures.bytes() + this->own_bytes; }

    void onThemeChanged() override;
    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
              aurore::FrameContext* ctx) override;

  private:
    enum class Shown { NOTHING, LANDSCAPE, PICTURE };

    void drop_picture();
    void load();   // the files of what is shown, in the theme's colours

    scene_pictures::ScenePictures pictures{ *this, true };
    aurore::Image*                own       = nullptr;   // the app's picture
    aurore::View*                 shade     = nullptr;   // the dark veil over it
    size_t                        own_bytes = 0;
    int                           chosen    = 0;
    PictureLook                   look;
    Shown                         shown     = Shown::NOTHING;
};

// The house by the lake and its pines, its windows lit, mirrored in the water: where the line
// ends. Drawn, without a picture, so it is there in applet mode too and at any size. It takes
// no focus. In December, with the seasonal decor on (look_extra::festive), snow lies on its
// roofs and its pines, lights hang along them, and the great tree stands beside it
// (view/horizon_feast).
class House : public aurore::View
{
  public:
    // `scale` 0.8 at the end of the line, more where the house is the subject.
    explicit House(float scale = 0.8f);
    ~House() override;

    // The one shown on the same screen as `view`; nullptr: none.
    static House* on_screen_of(aurore::View* view);
    // Whether it is in the middle of the shore, and not at its end.
    bool in_middle();

    // From its ground to the top of its roof and pines: how far over the shore it is put.
    float tall() const;

    // The windows: lit (1, as at first) to dark (0), someone asleep behind them.
    void set_lit(float how);
    // Whether the water shows it, as at first.
    void set_mirrored(bool on) { this->mirrored = on; }

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
              aurore::FrameContext* ctx) override;

  private:
    // `below`: its reflection.
    void draw_place(NVGcontext* vg, bool below, bool snowed);

    float scale;
    float lit = 1;
    bool  mirrored = true;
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
    // Where it may go to the right, for a place that has nothing beside it: 640 at first.
    void set_room(float width);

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

// The app's mark and name, for the left of a top bar (cadran::horizon::top_bar).
aurore::View* brand();

// A screen of its own over the landscape, footer included: the top bar with the app's mark and
// name, and `end` at its right (nullptr: nothing), then the canvas. An activity's content view.
class Screen : public aurore::Box
{
  public:
    explicit Screen(aurore::View* end = nullptr);

    Scene&  scene() { return *this->landscape; }
    Canvas& canvas() { return *this->laid; }

    aurore::View* getDefaultFocus() override { return this->laid->getDefaultFocus(); }
    void onThemeChanged() override;

  private:
    Scene*  landscape = nullptr;
    Canvas* laid      = nullptr;
};

// A still landscape of hills over a shore `at` a height, without a picture, and the house at the
// right with its windows lit so far (0 to 1): what the kit's own screens draw behind them
// (the loading screen, the console's PIN screen) when the look is wanted.
class Hills : public cadran::mosaic::Landscape
{
  public:
    explicit Hills(float at, float lit = 1);

    void set_lit(float how) { this->house->set_lit(how); }

  private:
    House* house = nullptr;
};

// Every screen with a header of its own, under this look: far hills stand on the header's
// line, with the house and its lights. Call it once, after cadran::install_screens().
void install_headers();

// The colour behind a landscape: nothing over a theme's own picture, which shows through as on
// the other screens.
const char* behind_landscape();

// A pill of a row. `id`: for focus and the journal, which says what was opened.
aurore::Box* button(const std::string& id, const std::string& icon, const std::string& text, std::function<void()> open);
aurore::View* spacer();
// A line of text beside the buttons or under them; `strong` in the look's bold face.
aurore::Label* words(const std::string& text, float size = 20, const char* ink = "cadran/text2", bool strong = false);

}   // namespace horizon_scene
