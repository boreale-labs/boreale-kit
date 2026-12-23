// MosaicHome — the main screen of the "mosaique" appearance, the same in every
// app (util/appearance; the pieces are Aurore's cadran/ui/mosaic.hpp): one
// landscape behind the whole screen, the app's own place in the middle of it.
// From the top: the app's mark, name and version, a state and the date; the
// stage, open on the landscape, with what the app is about; panes of glass at
// its sides and under it; a line of shortcuts; and, when the app has more to
// show, that under them, reached by going down.
//
// It is a whole content view, footer included: the app gives it as its main
// screen's when cadran::mosaic::wanted(), instead of its sidebar and tabs. The
// app says what the tiles are and what each opens (Setup); nothing of an app is
// known here. The wording is the app's too, so are the pictures of its place.
//
// The pictures, those of the theme on screen alone, are read and decoded off
// the UI thread, then made textures one per frame: the tiles are there from the
// first frame, the landscape a moment later. They go with the screen, or with
// release_pictures(). There is none in applet (album) mode, where memory is
// short: a plain sky in the theme's colours.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <aurore.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <aurore/cadran/ui/mosaic.hpp>

namespace mosaic_home
{

using Tone = cadran::mosaic::Tone;

// A picture of the landscape: two PNG or JPEG of the resources ("img/home/sky_dark.jpg"),
// one for each theme, and where it stands on a screen of 1280 x 720.
struct Picture
{
    std::string dark;
    std::string light;
    float       x = 0, y = 0;
    float       width = 1280, height = 720;
};

// What a tile says now under its title; "" for nothing.
struct Says
{
    std::string text;
    Tone        tone = Tone::QUIET;

    bool operator==(const Says&) const = default;
};

struct Tile
{
    std::string           id;      // for focus(), and the journal
    std::string           title;
    std::string           icon;    // a CadranIcon's name
    std::function<Says()> says;    // read by refresh(), on the UI thread: from what the app holds already
    std::function<void()> open;
};

// What the stage says now.
struct StageSays
{
    std::string figure;      // "40 min"; "" for the note alone
    std::string note;        // under it
    std::string offer;       // what A does, on a button; "" for none
    std::string icon;        // the button's
    float       part = -1;   // how much of the arc is behind, 0 to 1; negative: no arc
    Tone        tone = Tone::ACCENT;   // the arc's

    bool operator==(const StageSays&) const = default;
};

struct Stage
{
    std::string                id;
    std::string                title;
    std::function<StageSays()> says;
    std::function<void()>      open;
};

struct ShortcutSays
{
    std::string text;    // "": the shortcut is not shown
    std::string state;   // in amber after it ("to set")

    bool operator==(const ShortcutSays&) const = default;
};

struct Shortcut
{
    std::string                   id;
    std::string                   icon;   // a CadranIcon's name
    std::function<ShortcutSays()> says;
    std::function<void()>         open;
};

// The bell's list as a shortcut, with how many there are.
Shortcut notices_shortcut();

// The state at the right of the header, before the date.
struct Status
{
    std::string text;
    Tone        tone = Tone::ACCENT;

    bool operator==(const Status&) const = default;
};

struct Setup
{
    // The ground of the landscape is GROUND px under the top of a 1280 x 720 screen, its
    // place in the middle, no higher than PLACE px over the ground nor wider than twice that.
    static constexpr float GROUND = 404, PLACE = 80;

    std::vector<Picture>            landscape;   // from the furthest
    Stage                           stage;
    // At its sides, two and two from the top left (left, right, left, right), the others under it:
    // six fill the screen; with fewer, both sides keep as many.
    std::vector<Tile>               tiles;
    std::vector<Shortcut>           shortcuts;
    std::function<Status()>         status;   // unset: the date alone
    std::function<aurore::View*()>  below;    // what comes under the shortcuts (nullptr: nothing); the screen then scrolls
};

class MosaicHome : public aurore::Box
{
  public:
    explicit MosaicHome(Setup what);
    ~MosaicHome() override;

    // Everything read again; only what changed is drawn anew, the focus kept.
    // Called every 30 s by itself while the screen is the one on top, and by the
    // app when it comes back to it (onResume) or knows of a change.
    void refresh();

    // The focus on the tile or the shortcut `which` (its id); false when there is none shown.
    bool focus(const std::string& which);

    void load_pictures();      // done by the constructor
    void release_pictures();   // their textures freed at once, the tiles stay
    // What the textures take now, in bytes.
    size_t picture_bytes() const { return this->bytes; }

    // The stage first: the screen is about it.
    aurore::View* getDefaultFocus() override { return this->stage; }
    void onThemeChanged() override;

  private:
    struct ShownTile
    {
        Tile                  what;
        cadran::mosaic::Tile* view = nullptr;
        Says                  said;
    };
    struct ShownShortcut
    {
        Shortcut     what;
        aurore::Box* view = nullptr;
        ShortcutSays said;
    };
    struct Decoded;

    aurore::View* make_header();
    void          make_tiles(cadran::mosaic::Grid* grid);
    aurore::View* make_tile(Tile what, bool low);
    void          update_stage(bool first);
    void          update(ShownTile& tile, bool first);
    void          update(ShownShortcut& shortcut);
    void          show_status();
    void          place_pictures(std::shared_ptr<std::vector<Decoded>> all, size_t next);

    Setup                      setup;
    cadran::mosaic::Landscape* landscape = nullptr;
    cadran::mosaic::Stage*     stage     = nullptr;
    StageSays                  stage_said;
    std::vector<ShownTile>     tiles;
    std::vector<ShownShortcut> shortcuts;
    aurore::Box*               shortcut_row = nullptr;
    cadran::mosaic::State*     status_view  = nullptr;
    aurore::Label*             date_label   = nullptr;
    aurore::RepeatingTimer     timer;
    int                        bell       = 0;
    int                        generation = 0;   // of the pictures: a load a release overtook changes nothing
    size_t                     bytes      = 0;
    aurore::ThemeVariant       variant{};           // the pictures'
    ui::Alive                  alive = ui::make_alive();
};

}   // namespace mosaic_home
