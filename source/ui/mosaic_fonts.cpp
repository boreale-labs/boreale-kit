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
    static bool done = false;
    if (done || !cadran::mosaic::wanted()) return;
    done = true;
    const std::string path = AURORE_ASSET("font/inter_semibold.ttf");
    if (!paths::file_exists(path)) klog::debug("appearance", "font {} not in the app's resources", path);
    else if (cadran::mosaic::load_strong_face(path)) klog::info("appearance", "mosaique: its font loaded");
}

}   // namespace ui

#else   // an app on an older Aurore, without this look

namespace ui
{
void load_mosaic_fonts() {}
}   // namespace ui

#endif
