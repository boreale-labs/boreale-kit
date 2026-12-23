// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/mosaic_home.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/view/cadran_digits.hpp>
#include <aurore/cadran/view/version_badge.hpp>
#include <aurore/views/bottom_bar.hpp>

#include "action/notices.hpp"
#include "app_id.h"
#include "core/sysinfo.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/icon_decode.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace mosaic = cadran::mosaic;

namespace mosaic_home
{

namespace
{
constexpr float SIDES         = 44;
constexpr float HEADER_HEIGHT = 84;
constexpr float MARK_SIZE     = 46;
constexpr float NAME_SIZE     = 50;
constexpr float SMALL         = 17;
constexpr float SHORTCUTS     = 46;
constexpr float ROOM_ABOVE    = 10;   // the first row's focus ring
constexpr float ROOM_BELOW    = 16;
constexpr int   REFRESH_MS    = 30000;

// The tallest figure that leaves the title, the note and the pill their room in a tile,
// whatever the text size: Aurore's figure keeps its own size, the texts around it do not
float figure_room(float row, bool note, bool pill)
{
    constexpr float EDGES = 42, TITLE = 28, NOTE = 25, NOTE_GAP = 8, PILL = 34, AIR = 5;
    const float     text = std::max(1.0f, aurore::Application::getTextScale());
    const float     left = row - EDGES - TITLE * text - (note ? NOTE_GAP + NOTE * text : 0) - (pill ? PILL : 0) - AIR;
    return (left + 7) / 1.15f;   // what Tile::set_figure() takes for a size
}

const char* ink_of(Tone tone)
{
    switch (tone) {
        case Tone::ACCENT: return "cadran/teal";
        case Tone::WARN: return "cadran/amber";
        case Tone::DANGER: return "cadran/coral";
        case Tone::QUIET:
        case Tone::WHITE: break;
    }
    return "cadran/text2";
}

aurore::Label* small_label(const char* color)
{
    aurore::Label* label = cadran::kit::label("", SMALL, color);
    label->setSingleLine(true);
    label->setHorizontalAlign(aurore::HorizontalAlign::RIGHT);
    return label;
}
}   // namespace

// A picture read and decoded, on its way to its tile.
struct MosaicHome::Decoded
{
    std::string         file;
    mosaic::Picture*    view = nullptr;   // read on the UI thread only, the screen still there
    icon_decode::Pixels pixels;
};

Shortcut notices_shortcut()
{
    return { "notices", "bell",
             []() {
                 const int listed = notices::bell_count();
                 return ShortcutSays{ listed > 0 ? kit_text::str("notices/hint_count", listed) : kit_text::str("notices/title"), "" };
             },
             []() { notices::open(); } };
}

MosaicHome::MosaicHome(Setup what) : aurore::Box(aurore::Axis::COLUMN), setup(std::move(what))
{
    this->setAlignItems(aurore::AlignItems::STRETCH);
    this->setGrow(1);
    this->onThemeChanged();
    this->addView(mosaic::make_backdrop());
    this->addView(this->make_header());

    auto* page = new aurore::Box(aurore::Axis::COLUMN);
    page->setAlignItems(aurore::AlignItems::STRETCH);
    page->setPadding(aurore::dp(ROOM_ABOVE), aurore::dp(SIDES), aurore::dp(ROOM_BELOW), aurore::dp(SIDES));
    auto* grid = new mosaic::Grid();
    this->make_tiles(grid);
    page->addView(grid);

    if (aurore::View* more = this->setup.below ? this->setup.below() : nullptr) {
        more->setMarginTop(aurore::dp(ROOM_BELOW));
        page->addView(more);
        // The tiles stay where they are while the focus is among them
        auto* scroll = new aurore::ScrollingFrame();
        scroll->setScrollingBehavior(aurore::ScrollingBehavior::NATURAL);
        scroll->setGrow(1);
        scroll->setContentView(page);
        this->addView(scroll);
    } else {
        page->setGrow(1);
        this->addView(page);
    }
    this->addView(new aurore::BottomBar());

    this->bell = notices::listen([this]() { this->refresh(); });
    this->timer.setPeriod(REFRESH_MS);
    this->timer.setCallback([this]() {
        if (ui::on_top(this->getParentActivity())) this->refresh();
    });
    this->timer.start();

    klog::info("home", "tiles: {} in {} rows, {} shortcuts", this->tiles.size(), this->setup.rows.size(), this->shortcuts.size());
    this->load_pictures();
}

MosaicHome::~MosaicHome()
{
    klog::debug("home", "tiles: closed, {} KB of pictures freed", this->bytes / 1024);
    this->timer.stop();
    notices::unlisten(this->bell);
}

void MosaicHome::onThemeChanged()
{
    aurore::Box::onThemeChanged();
    // The theme's own picture shows through, as through the other screens
    const bool picture = aurore::Theme::getBackground(aurore::Application::getThemeVariant()).hasImage();
    this->setThemeColor("backgroundColor", picture ? "cadran/none" : "aurore/background");
}

aurore::View* MosaicHome::make_header()
{
    auto* header = new aurore::Box(aurore::Axis::ROW);
    header->setAlignItems(aurore::AlignItems::CENTER);
    header->setHeight(aurore::dp(HEADER_HEIGHT));
    header->setShrink(0);
    header->setPadding(0, aurore::dp(SIDES), 0, aurore::dp(SIDES));

    CadranIcon* mark = cadran::kit::icon("mark", MARK_SIZE, "cadran/text");
    mark->setId("cadran_mark");
    mark->setMarginRight(aurore::dp(16));
    header->addView(mark);
    auto* name = new CadranDigits();
    name->setFace("cadran/pixel");
    name->setFontSize(aurore::dp(mosaic::has_face(mosaic::Face::PIXEL) ? NAME_SIZE : NAME_SIZE * 0.7f));
    name->setText(APP_NAME);
    name->setThemeColor("textColor", "cadran/teal");
    name->setMarginRight(aurore::dp(16));
    header->addView(name);
    header->addView(new VersionBadge());

    auto* room = new aurore::Box();
    room->setGrow(1);
    header->addView(room);

    auto* said = new aurore::Box(aurore::Axis::COLUMN);
    said->setAlignItems(aurore::AlignItems::FLEX_END);
    said->setShrink(1);
    said->setGap(aurore::dp(5));
    this->status_label = small_label("cadran/teal");
    mosaic::make_strong(this->status_label, 700);
    said->addView(this->status_label);
    this->date_label = small_label("cadran/text2");
    if (mosaic::has_face(mosaic::Face::MONO)) this->date_label->setFont(aurore::Application::getFont("cadran/mono"));
    said->addView(this->date_label);
    header->addView(said);
    this->show_status();
    return header;
}

void MosaicHome::make_tiles(mosaic::Grid* grid)
{
    size_t count = 0;
    for (const Row& row : this->setup.rows) count += row.tiles.size();
    this->tiles.reserve(count);
    for (Row& row : this->setup.rows) {
        grid->add_row(row.height);
        for (Tile& what : row.tiles) {
            ShownTile& tile = this->tiles.emplace_back(ShownTile{ std::move(what), nullptr, {}, row.height });
            tile.view       = new mosaic::Tile(tile.what.title);
            // A title of one word is made smaller rather than broken inside the word
            if (auto* title = dynamic_cast<aurore::Label*>(tile.view->getChildren().front()); title && !tile.what.title.contains(' ')) {
                title->setSingleLine(true);
                title->setShrinkToFit(true);
                title->setShrinkToFitMin(aurore::dp(SMALL));
            }
            tile.view->setId("home/" + tile.what.id);
            tile.view->set_filled(tile.what.filled);
            tile.view->registerClickAction([id = tile.what.id, open = tile.what.open](aurore::View*) {
                klog::info("home", "tile '{}' opened", id);
                if (open) open();
                return true;
            });
            this->update(tile, true);
            grid->add(tile.view, tile.what.share);
        }
        row.tiles.clear();
    }
    if (this->setup.shortcuts.empty()) return;
    grid->add_row(SHORTCUTS);
    this->shortcut_row = static_cast<aurore::Box*>(grid->getChildren().back());
    this->shortcuts.reserve(this->setup.shortcuts.size());
    for (Shortcut& what : this->setup.shortcuts) {
        ShownShortcut& shortcut = this->shortcuts.emplace_back(ShownShortcut{ std::move(what), nullptr, {} });
        this->update(shortcut);
    }
    this->setup.shortcuts.clear();
}

void MosaicHome::update(ShownTile& tile, bool first)
{
    Says now = tile.what.says ? tile.what.says() : Says{};
    if (!first && now == tile.said) return;
    klog::verbose("home", "tile '{}': figure '{}', note '{}', pill '{}'", tile.what.id, now.figure, now.note, now.pill);
    const bool room_changed = now.note.empty() != tile.said.note.empty() || now.pill.empty() != tile.said.pill.empty();
    if (first || room_changed || now.figure != tile.said.figure)
        tile.view->set_figure(now.figure, std::min(tile.what.figure_size, figure_room(tile.row, !now.note.empty(), !now.pill.empty())));
    if (first || now.note != tile.said.note) tile.view->set_note(now.note);
    if (first || now.pill != tile.said.pill || now.tone != tile.said.tone || now.icon != tile.said.icon)
        tile.view->set_pill(now.pill, now.tone, now.icon);
    tile.said = std::move(now);
}

void MosaicHome::update(ShownShortcut& shortcut)
{
    ShortcutSays now = shortcut.what.says ? shortcut.what.says() : ShortcutSays{};
    if (shortcut.view && now == shortcut.said) return;
    klog::verbose("home", "shortcut '{}': '{}' '{}'", shortcut.what.id, now.text, now.state);
    // Aurore's shortcut is made with its texts: another in its place, the focus kept
    aurore::Box* made = mosaic::shortcut(shortcut.what.icon, now.text, now.state);
    made->setId("home/" + shortcut.what.id);
    made->setVisibility(now.text.empty() ? aurore::Visibility::GONE : aurore::Visibility::VISIBLE);
    made->registerClickAction([id = shortcut.what.id, open = shortcut.what.open](aurore::View*) {
        klog::info("home", "shortcut '{}' opened", id);
        if (open) open();
        return true;
    });
    aurore::Box* before = shortcut.view;
    if (before) {
        const auto& all  = this->shortcut_row->getChildren();
        const auto  at   = std::ranges::find(all, static_cast<aurore::View*>(before));
        const bool  held = aurore::Application::getCurrentFocus() == before;
        this->shortcut_row->addView(made, static_cast<size_t>(at - all.begin()));
        if (held) aurore::Application::giveFocus(now.text.empty() ? this->tiles.front().view : made);
        this->shortcut_row->removeView(before);
    } else {
        this->shortcut_row->addView(made);
    }
    shortcut.view = made;
    shortcut.said = std::move(now);
}

void MosaicHome::show_status()
{
    const Status now = this->setup.status ? this->setup.status() : Status{};
    this->status_label->setVisibility(now.text.empty() ? aurore::Visibility::GONE : aurore::Visibility::VISIBLE);
    this->status_label->setText(now.text);
    this->status_label->setThemeColor("textColor", ink_of(now.tone));
    this->date_label->setText(cadran::kit::short_date());
}

void MosaicHome::refresh()
{
    for (ShownTile& tile : this->tiles) this->update(tile, false);
    for (ShownShortcut& shortcut : this->shortcuts) this->update(shortcut);
    this->show_status();
}

bool MosaicHome::focus(const std::string& which)
{
    aurore::View* view = nullptr;
    for (const ShownTile& tile : this->tiles)
        if (tile.what.id == which) view = tile.view;
    for (const ShownShortcut& shortcut : this->shortcuts)
        if (shortcut.what.id == which && !shortcut.said.text.empty()) view = shortcut.view;
    if (!view) {
        klog::debug("home", "no tile nor shortcut '{}' to focus", which);
        return false;
    }
    aurore::Application::giveFocus(view);
    return true;
}

void MosaicHome::load_pictures()
{
    this->release_pictures();
    SysInfo console{};
    sysinfo_get(&console);
    if (console.applet_mode) {
        klog::info("home", "pictures: none in applet mode, to save memory");
        return;
    }
    auto wanted = std::make_shared<std::vector<Decoded>>();
    for (ShownTile& tile : this->tiles)
        for (const Picture& picture : tile.what.pictures) {
            mosaic::Picture* view = tile.view->add_picture(picture.place);
            if (picture.file.empty()) {
                if (picture.fill) picture.fill(view);
            } else {
                wanted->push_back({ picture.file, view, {} });
            }
        }
    if (wanted->empty()) return;

    const int  mine  = this->generation;
    const auto begun = std::chrono::steady_clock::now();
    ui::in_background("Home pictures", [this, wanted, mine, begun, weak = ui::Weak(this->alive)]() {
        for (Decoded& picture : *wanted) {
            if (ui::quitting() || weak.expired()) return;
            std::string file;
            if (paths::read_file(std::string(AURORE_ASSET("")) + picture.file, file))
                picture.pixels = icon_decode::decode(reinterpret_cast<const uint8_t*>(file.data()), file.size());
            if (picture.pixels.empty()) klog::warn("home", "picture {} cannot be read, its tile goes without", picture.file);
            else klog::verbose("home", "picture {}: {} x {}", picture.file, picture.pixels.width, picture.pixels.height);
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count();
        klog::debug("home", "pictures: {} read and decoded in {} ms", wanted->size(), ms);
        aurore::sync(ui::guarded(weak, [this, wanted, mine]() {
            if (mine == this->generation) this->place_pictures(wanted, 0);
            else klog::debug("home", "pictures: released meanwhile, not shown");
        }));
    });
}

void MosaicHome::place_pictures(std::shared_ptr<std::vector<Decoded>> all, size_t next)
{
    if (next >= all->size()) {
        klog::info("home", "pictures: {} shown, {} KB of textures", all->size(), this->bytes / 1024);
        return;
    }
    Decoded& picture = (*all)[next];
    if (!picture.pixels.empty()) {
        picture.view->setImageFromRGBA(picture.pixels.rgba.data(), picture.pixels.width, picture.pixels.height);
        this->bytes += picture.pixels.rgba.size();
        picture.pixels = {};   // the texture has them now
    }
    // One per frame: a texture is copied to the GPU on this thread
    aurore::sync(ui::guarded(this->alive, [this, all, next, mine = this->generation]() {
        if (mine == this->generation) this->place_pictures(all, next + 1);
    }));
}

void MosaicHome::release_pictures()
{
    this->generation++;
    for (ShownTile& tile : this->tiles) tile.view->clear_pictures();
    if (this->bytes) klog::debug("home", "pictures: {} KB of textures freed", this->bytes / 1024);
    this->bytes = 0;
}

}   // namespace mosaic_home

#endif   // Aurore's mosaic
