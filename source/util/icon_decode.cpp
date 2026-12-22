// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/icon_decode.hpp"

#include <limits>
#include <memory>
#include <utility>

#include <stb_image.h>

#include "util/icon_cache.hpp"
#include "util/klog.hpp"

namespace icon_decode
{

namespace
{
// JPEG and PNG only: stb_image reads other formats, which nothing here sends.
bool jpeg_or_png(const uint8_t* d, size_t size)
{
    if (size < 4) return false;
    return (d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF) || (d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G');
}
}   // namespace

Pixels fitted(Pixels full, int max_w, int max_h)
{
    Pixels out;
    if (full.empty() || !icon_cache::reduce(full.rgba.data(), full.width, full.height, max_w, max_h, out.rgba,
                                            out.width, out.height))
        return full;
    klog::verbose("icons", "reduced {}x{} -> {}x{} (bounds {}x{})", full.width, full.height, out.width, out.height, max_w,
                  max_h);
    return out;
}

Pixels decode(const uint8_t* data, size_t size, int max_w, int max_h)
{
    if (!data || size > (size_t)std::numeric_limits<int>::max() || !jpeg_or_png(data, size)) {
        klog::debug("icons", "not decoded: {} byte(s), neither a JPEG nor a PNG", size);
        return {};
    }
    int w = 0, h = 0, channels = 0;
    if (!stbi_info_from_memory(data, (int)size, &w, &h, &channels)) {
        klog::debug("icons", "not decoded: {} byte(s), {}", size, stbi_failure_reason());
        return {};
    }
    if (w <= 0 || h <= 0 || w > MAX_SIDE || h > MAX_SIDE) {
        klog::warn("icons", "not decoded: {}x{}, over {} px a side", w, h, MAX_SIDE);
        return {};
    }
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgba(
        stbi_load_from_memory(data, (int)size, &w, &h, &channels, 4), &stbi_image_free);
    if (!rgba) {
        klog::debug("icons", "not decoded: {} byte(s), {}x{}, {}", size, w, h, stbi_failure_reason());
        return {};
    }
    Pixels out;
    // Reduced straight from stb_image's pixels: no copy of the full picture.
    if (!icon_cache::reduce(rgba.get(), w, h, max_w, max_h, out.rgba, out.width, out.height)) {
        out.rgba.assign(rgba.get(), rgba.get() + (size_t)w * (size_t)h * 4);
        out.width = w;
        out.height = h;
    }
    klog::verbose("icons", "decoded {} byte(s): {}x{} -> {}x{}", size, w, h, out.width, out.height);
    return out;
}

}   // namespace icon_decode
