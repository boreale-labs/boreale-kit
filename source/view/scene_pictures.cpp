// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)   // an app on an older Aurore, without these looks, compiles this file to nothing

#include "view/scene_pictures.hpp"

#include <chrono>
#include <utility>

#include "core/sysinfo.h"
#include "ui/ui.hpp"
#include "util/icon_decode.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace scene_pictures
{

// A picture read and decoded, on its way to its view.
struct ScenePictures::Decoded
{
    std::string         file;
    aurore::Image*      view = nullptr;   // read on the UI thread only, the screen still there
    icon_decode::Pixels pixels;
};

namespace
{
// `over_landscape`: the palette Landscape's does not count (allowed()).
bool theme_covers(bool over_landscape)
{
    const aurore::ThemeBackground ground = aurore::Theme::getBackground(aurore::Application::getThemeVariant());
    return ground.hasImage() && !(over_landscape && ground.image.find("themes/landscape/") != std::string::npos);
}
}   // namespace

bool allowed(bool over_landscape)
{
    if (theme_covers(over_landscape)) {
        klog::info("home", "pictures: none, the theme has its own behind the screens");
        return false;
    }
    SysInfo console{};
    sysinfo_get(&console);
    if (console.applet_mode) {
        klog::info("home", "pictures: none in applet mode, to save memory");
        return false;
    }
    return true;
}

bool ScenePictures::outdated() const
{
    return this->variant != aurore::Application::getThemeVariant() || this->covered != theme_covers(this->over);
}

void ScenePictures::show(const std::vector<Picture>& pictures)
{
    this->release();
    this->variant = aurore::Application::getThemeVariant();
    this->covered = theme_covers(this->over);
    if (!allowed(this->over)) return;
    auto wanted = std::make_shared<std::vector<Decoded>>();
    const bool dark = this->variant == aurore::ThemeVariant::DARK;
    for (const Picture& picture : pictures) {
        this->views.push_back(this->landscape.add_picture(picture.x, picture.y, picture.width, picture.height));
        wanted->push_back({ dark ? picture.dark : picture.light, this->views.back(), {} });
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
            if (picture.pixels.empty()) klog::warn("home", "picture {} cannot be read, the landscape goes without", picture.file);
            else klog::verbose("home", "picture {}: {} x {}", picture.file, picture.pixels.width, picture.pixels.height);
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count();
        klog::debug("home", "pictures: {} read and decoded in {} ms", wanted->size(), ms);
        aurore::sync(ui::guarded(weak, [this, wanted, mine]() {
            if (mine == this->generation) this->place(wanted, 0);
            else klog::debug("home", "pictures: released meanwhile, not shown");
        }));
    });
}

void ScenePictures::place(std::shared_ptr<std::vector<Decoded>> all, size_t next)
{
    if (next >= all->size()) {
        klog::info("home", "pictures: {} of {} shown, {} KB of textures", this->views.size(), all->size(), this->taken / 1024);
        return;
    }
    Decoded& picture = (*all)[next];
    if (!picture.pixels.empty()) {
        picture.view->setImageFromRGBA(picture.pixels.rgba.data(), picture.pixels.width, picture.pixels.height);
        this->taken += picture.pixels.rgba.size();
        picture.pixels = {};   // the texture has them now
    } else {
        // Gone rather than empty: a landscape without any picture draws its hills
        std::erase(this->views, picture.view);
        this->landscape.removeView(std::exchange(picture.view, nullptr));
    }
    // One per frame: a texture is copied to the GPU on this thread
    aurore::sync(ui::guarded(this->alive, [this, all, next, mine = this->generation]() {
        if (mine == this->generation) this->place(all, next + 1);
    }));
}

void ScenePictures::release()
{
    this->generation++;
    for (aurore::Image* view : std::exchange(this->views, {})) this->landscape.removeView(view);
    if (this->taken) klog::debug("home", "pictures: {} KB of textures freed", this->taken / 1024);
    this->taken = 0;
}

}   // namespace scene_pictures

#endif   // Aurore's mosaic
