// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/look_fonts.hpp"

#include <string>

#include <aurore.hpp>
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)
#include <aurore/cadran/ui/mosaic.hpp>
#if __has_include(<aurore/cadran/ui/horizon.hpp>)
#include <aurore/cadran/ui/horizon.hpp>
#endif

#include "util/klog.hpp"
#include "util/paths.hpp"

namespace ui
{

namespace
{
const char* wanted()
{
#if __has_include(<aurore/cadran/ui/horizon.hpp>)
    if (cadran::horizon::wanted()) return "font/sora_semibold.ttf";
#endif
    return cadran::mosaic::wanted() ? "font/inter_semibold.ttf" : nullptr;
}
}   // namespace

void load_look_font()
{
    static std::string loaded;
    const char* const file = wanted();
    if (!file || loaded == file) return;
    loaded = file;
    const std::string path = std::string(AURORE_ASSET("")) + file;
    if (!paths::file_exists(path)) klog::debug("appearance", "font {} not in the app's resources", path);
    else if (cadran::mosaic::load_strong_face(path)) klog::info("appearance", "font {} loaded for the look", file);
}

}   // namespace ui

#else   // an app on an older Aurore, without these looks

namespace ui
{
void load_look_font() {}
}   // namespace ui

#endif
