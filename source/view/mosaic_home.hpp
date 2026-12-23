// MosaicHome — the main screen in large tiles, the same in every app, for the
// "mosaique" appearance (util/appearance; the pieces are Aurore's
// cadran/ui/mosaic.hpp). From the top: the app's mark, name and version, a
// state and the date; rows of tiles, each with what it says now and pictures
// that run out of its frame; a line of shortcuts; and, when the app has more to
// show, that under them, reached by going down.
//
// It is a whole content view, footer included: the app gives it as its main
// screen's when cadran::mosaic::wanted(), instead of its sidebar and tabs. The
// app says what the tiles are and what each opens (Setup); nothing of an app is
// known here. The wording is the app's too, so is the size of the figures.
//
// The pictures are read and decoded off the UI thread, then made textures one
// per frame: the tiles are there from the first frame, their pictures a moment
// later. They go with the screen, or with release_pictures(). There is none in
// applet (album) mode, where memory is short.
//
// The fonts and pictures are in looks/mosaique/ of the kit (its README says
// what an app copies into its resources).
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

using Placement = cadran::mosaic::Placement;
using Tone      = cadran::mosaic::Tone;

// A picture of a tile: a PNG or a JPEG of the resources ("img/mosaic/gear.png"),
// or, with no file, what `fill` puts in it (a cover the app has already).
struct Picture
{
    std::string                         file;
    Placement                           place;
    std::function<void(aurore::Image*)> fill = nullptr;
};

// What a tile says now; "" for what it has not.
struct Says
{
    std::string figure;   // "40 min": the figures large, the words after them smaller
    std::string note;     // a line under the title or the figure
    std::string pill;     // at the bottom left
    Tone        tone = Tone::ACCENT;   // the pill's
    std::string icon;                  // the pill's, a CadranIcon's name

    bool operator==(const Says&) const = default;
};

struct Tile
{
    std::string           id;      // for focus(), and the journal
    std::string           title;   // shown in capitals; "\n" where it may break
    float                 share       = 1;       // of the row's width, against the others'
    bool                  filled      = false;   // in the accent: one or two at most
    float                 figure_size = 84;      // at most: smaller where the texts need the room
    std::vector<Picture>  pictures;
    std::function<Says()> says;   // read by refresh(), on the UI thread: from what the app holds already
    std::function<void()> open;
};

struct Row
{
    float             height;   // px of a 1280 x 720 screen: 268 and 192 fill it with the shortcuts
    std::vector<Tile> tiles;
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

// The state at the right of the header, over the date.
struct Status
{
    std::string text;
    Tone        tone = Tone::ACCENT;

    bool operator==(const Status&) const = default;
};

struct Setup
{
    std::vector<Row>                rows;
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
    // What the textures of the files take now, in bytes (the app's own not counted).
    size_t picture_bytes() const { return this->bytes; }

    void onThemeChanged() override;

  private:
    struct ShownTile
    {
        Tile                  what;
        cadran::mosaic::Tile* view = nullptr;
        Says                  said;
        float                 row = 0;   // its height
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
    void          update(ShownTile& tile, bool first);
    void          update(ShownShortcut& shortcut);
    void          show_status();
    void          follow_background();
    void          place_pictures(std::shared_ptr<std::vector<Decoded>> all, size_t next);

    Setup                      setup;
    std::vector<ShownTile>     tiles;
    std::vector<ShownShortcut> shortcuts;
    aurore::Box*               shortcut_row = nullptr;
    aurore::Label*             status_label = nullptr;
    aurore::Label*             date_label   = nullptr;
    aurore::RepeatingTimer     timer;
    int                        bell       = 0;
    int                        generation = 0;   // of the pictures: a load a release overtook changes nothing
    size_t                     bytes      = 0;
    ui::Alive                  alive = ui::make_alive();
};

}   // namespace mosaic_home
