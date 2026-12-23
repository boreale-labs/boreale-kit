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
constexpr float MARK_SIZE     = 38;
constexpr float NAME_SIZE     = 27;
constexpr float SMALL         = 18;
constexpr float SHORTCUTS     = 44;
constexpr float ROOM_ABOVE    = 12;   // the first row's focus ring
constexpr float ROOM_BELOW    = 16;
constexpr float GAP           = 16;
constexpr float STAGE         = 364;   // its height, and that of the tiles under it
constexpr float LOW           = 96;
constexpr float SIDE_SHARE    = 278, STAGE_SHARE = 604;
constexpr int   REFRESH_MS    = 30000;
}   // namespace

// A picture read and decoded, on its way to its tile.
struct MosaicHome::Decoded
{
    std::string         file;
    aurore::Image*      view = nullptr;   // read on the UI thread only, the screen still there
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
    this->landscape = new mosaic::Landscape();
    this->addView(this->landscape);
    this->onThemeChanged();
    this->addView(this->make_header());

    auto* page = new aurore::Box(aurore::Axis::COLUMN);
    page->setAlignItems(aurore::AlignItems::STRETCH);
    page->setPadding(aurore::dp(ROOM_ABOVE), aurore::dp(SIDES), aurore::dp(ROOM_BELOW), aurore::dp(SIDES));
    auto* grid = new mosaic::Grid(GAP);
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

    klog::info("home", "tiles: {} around the stage, {} shortcuts", this->tiles.size(), this->shortcuts.size());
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
    // The other theme's landscape, night or dawn
    if (this->stage && this->variant != aurore::Application::getThemeVariant()) this->load_pictures();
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
    mark->setMarginRight(aurore::dp(10));
    header->addView(mark);
    auto* name = new CadranDigits();
    name->setFontSize(aurore::dp(NAME_SIZE));
    name->setText(APP_NAME);
    name->setThemeColor("textColor", "cadran/text");
    name->setMarginRight(aurore::dp(12));
    header->addView(name);
    header->addView(new VersionBadge());

    auto* room = new aurore::Box();
    room->setGrow(1);
    header->addView(room);

    this->status_view = new mosaic::State(SMALL);
    this->status_view->setMarginRight(aurore::dp(22));
    header->addView(this->status_view);
    this->date_label = cadran::kit::label("", SMALL, "cadran/text2");
    this->date_label->setSingleLine(true);
    this->date_label->setShrink(0);
    header->addView(this->date_label);
    this->show_status();
    return header;
}

void MosaicHome::make_tiles(mosaic::Grid* grid)
{
    std::vector<Tile>& all = this->setup.tiles;
    this->tiles.reserve(all.size());
    // As many on each side, so that the stage stays in the middle, over the app's place
    const size_t sides = std::min<size_t>(2, all.size() / 2) * 2;
    std::vector<aurore::View*> left, right;
    for (size_t i = 0; i < sides; i++) (i % 2 ? right : left).push_back(this->make_tile(std::move(all[i]), false));

    this->stage = new mosaic::Stage(this->setup.stage.title, Setup::GROUND - HEADER_HEIGHT - ROOM_ABOVE);
    this->stage->setId("home/" + this->setup.stage.id);
    this->stage->registerClickAction([id = this->setup.stage.id, open = this->setup.stage.open](aurore::View*) {
        klog::info("home", "tile '{}' opened", id);
        if (open) open();
        return true;
    });
    this->update_stage(true);

    grid->add_row(sides < all.size() ? STAGE : STAGE + GAP + LOW);
    if (!left.empty()) grid->add_stack(left, SIDE_SHARE);
    grid->add(this->stage, STAGE_SHARE);
    if (!right.empty()) grid->add_stack(right, SIDE_SHARE);
    if (sides < all.size()) grid->add_row(LOW);
    for (size_t i = sides; i < all.size(); i++) grid->add(this->make_tile(std::move(all[i]), true));
    all.clear();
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

aurore::View* MosaicHome::make_tile(Tile what, bool low)
{
    ShownTile& tile = this->tiles.emplace_back(ShownTile{ std::move(what), nullptr, {} });
    tile.view       = new mosaic::Tile(tile.what.title, tile.what.icon, low);
    tile.view->setId("home/" + tile.what.id);
    tile.view->registerClickAction([id = tile.what.id, open = tile.what.open](aurore::View*) {
        klog::info("home", "tile '{}' opened", id);
        if (open) open();
        return true;
    });
    this->update(tile, true);
    return tile.view;
}

void MosaicHome::update_stage(bool first)
{
    StageSays now = this->setup.stage.says ? this->setup.stage.says() : StageSays{};
    if (!first && now == this->stage_said) return;
    klog::verbose("home", "stage: figure '{}', note '{}', offer '{}', arc {:.2f}", now.figure, now.note, now.offer, now.part);
    this->stage->set_figure(now.figure);
    this->stage->set_note(now.note);
    if (first || now.offer != this->stage_said.offer || now.icon != this->stage_said.icon) this->stage->set_offer(now.offer, now.icon);
    this->stage->set_arc(now.part, now.tone);
    this->stage_said = std::move(now);
}

void MosaicHome::update(ShownTile& tile, bool first)
{
    Says now = tile.what.says ? tile.what.says() : Says{};
    if (!first && now == tile.said) return;
    klog::verbose("home", "tile '{}': '{}'", tile.what.id, now.text);
    tile.view->set_state(now.text, now.tone);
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
        if (held) aurore::Application::giveFocus(now.text.empty() ? static_cast<aurore::View*>(this->stage) : made);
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
    this->status_view->set(now.text, now.tone);
    this->date_label->setText(cadran::kit::short_date());
}

void MosaicHome::refresh()
{
    this->update_stage(false);
    for (ShownTile& tile : this->tiles) this->update(tile, false);
    for (ShownShortcut& shortcut : this->shortcuts) this->update(shortcut);
    this->show_status();
}

bool MosaicHome::focus(const std::string& which)
{
    aurore::View* view = this->setup.stage.id == which ? this->stage : nullptr;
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
    this->variant = aurore::Application::getThemeVariant();
    if (aurore::Theme::getBackground(this->variant).hasImage()) {
        klog::info("home", "pictures: none, the theme has its own behind the screens");
        return;
    }
    SysInfo console{};
    sysinfo_get(&console);
    if (console.applet_mode) {
        klog::info("home", "pictures: none in applet mode, to save memory");
        return;
    }
    auto wanted = std::make_shared<std::vector<Decoded>>();
    const bool dark = this->variant == aurore::ThemeVariant::DARK;
    for (const Picture& picture : this->setup.landscape)
        wanted->push_back({ dark ? picture.dark : picture.light, this->landscape->add_picture(picture.x, picture.y, picture.width, picture.height), {} });
    if (wanted->empty()) return;

    const int  mine  = this->generation;
    const auto begun = std::chrono::steady_clock::now();
    ui::in_background("Home pictures", [this, wanted, mine, begun, weak = ui::Weak(this->alive)]() {
        for (Decoded& picture : *wanted) {
            if (ui::quitting() || weak.expired()) return;
            std::string file;
            if (paths::read_file(std::string(AURORE_ASSET("")) + picture.file, file))
                picture.pixels = icon_decode::decode(reinterpret_cast<const uint8_t*>(file.data()), file.size());
            if (picture.pixels.empty()) klog::warn("home", "picture {} cannot be read, the landscape goes without", picture.file);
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
    this->landscape->clear_pictures();
    if (this->bytes) klog::debug("home", "pictures: {} KB of textures freed", this->bytes / 1024);
    this->bytes = 0;
}

}   // namespace mosaic_home

#endif   // Aurore's mosaic
