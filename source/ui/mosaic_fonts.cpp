// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/mosaic_fonts.hpp"

#include <string>

#include <aurore.hpp>
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)
#include <aurore/cadran/ui/mosaic.hpp>

#include "util/klog.hpp"
#include "util/paths.hpp"

namespace ui
{

void load_mosaic_fonts()
{
    using cadran::mosaic::Face;
    static bool done = false;
    if (done || !cadran::mosaic::wanted()) return;
    done = true;
    int loaded = 0;
    for (const auto& [face, file] : { std::pair{ Face::PIXEL, "jersey10_latin.ttf" }, std::pair{ Face::MONO, "jetbrains_mono_medium.ttf" },
                                      std::pair{ Face::STRONG, "inter_semibold.ttf" } }) {
        const std::string path = std::string(AURORE_ASSET("font/")) + file;
        if (!paths::file_exists(path)) klog::debug("appearance", "font {} not in the app's resources", file);
        else if (cadran::mosaic::load_face(face, path)) loaded++;
    }
    klog::info("appearance", "mosaique: {} of its 3 fonts loaded", loaded);
}

}   // namespace ui

#else   // an app on an older Aurore, without this look

namespace ui
{
void load_mosaic_fonts() {}
}   // namespace ui

#endif
