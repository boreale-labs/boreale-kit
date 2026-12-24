// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/caches_flow.hpp"

#include <aurore.hpp>
#include <aurore/core/cache_helper.hpp>

#include "kit_app.hpp"
#include "ui/app_hooks.hpp"
#include "util/diagnostics.hpp"
#include "util/diagnostics_logic.hpp"
#include "util/klog.hpp"

namespace caches_flow
{

namespace
{
bool s_added = false;

std::string section()
{
    if (!app::dev_mode()) return "";   // nothing is counted outside developer mode
    diagnostic::Caches c;
    auto& cache = aurore::TextureCache::instance();
    c.textures      = (int64_t)cache.getSize();
    c.texture_bytes = cache.getTotalBytes();
    c.atlas_resets  = nvgDebugGetAtlasResets(aurore::Application::getNVGContext());
    uint64_t files = 0, bytes = 0;
    const auto& stats = ui::app_hooks::get().icon_cache_stats;
    if (stats && stats(&files, &bytes)) {
        c.icon_files = (int64_t)files;
        c.icon_bytes = bytes;
    }
    klog::verbose("caches", "{} texture(s), {} byte(s), {} atlas reset(s), {} icon file(s)", c.textures,
                  c.texture_bytes, c.atlas_resets, c.icon_files);
    return diagnostic::caches_section(c);
}
}   // namespace

void apply()
{
    // Weighing a texture costs a call as it is added: developer mode only.
    aurore::TextureCache::instance().measure(app::dev_mode());
    klog::debug("caches", "texture counting {}", app::dev_mode() ? "on" : "off");
    if (!s_added) {
        diagnostic::add_section(section, diagnostic::On::UiThread, "report: caches");
        s_added = true;
    }
}

}   // namespace caches_flow
