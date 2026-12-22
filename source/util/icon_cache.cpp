// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/icon_cache.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <vector>

#include "util/klog.hpp"

namespace icon_cache
{

std::pair<int, int> fit(int width, int height, int max_w, int max_h)
{
    if (width <= 0 || height <= 0 || max_w <= 0 || max_h <= 0 || (width <= max_w && height <= max_h))
        return { width, height };
    // In 64 bits: no product below can overflow. The side that is the
    // furthest over its bound takes it, the other follows.
    const int64_t w = width, h = height;
    if (w * max_h >= h * max_w) return { max_w, std::max(1, (int)(h * max_w / w)) };
    return { std::max(1, (int)(w * max_h / h)), max_h };
}

std::vector<uint8_t> shrink(const uint8_t* rgba, int width, int height, int out_w, int out_h)
{
    if (!rgba || out_w <= 0 || out_h <= 0 || out_w > width || out_h > height) return {};
    std::vector<uint8_t> out((size_t)out_w * (size_t)out_h * 4);
    for (int y = 0; y < out_h; y++) {
        // The source rows (then columns) this pixel covers: they tile the
        // source, each used once.
        const int y0 = (int)((int64_t)y * height / out_h), y1 = (int)((int64_t)(y + 1) * height / out_h);
        for (int x = 0; x < out_w; x++) {
            const int x0 = (int)((int64_t)x * width / out_w), x1 = (int)((int64_t)(x + 1) * width / out_w);
            uint64_t  sum[4] = { 0, 0, 0, 0 };
            for (int sy = y0; sy < y1; sy++) {
                const uint8_t* p = rgba + ((size_t)sy * (size_t)width + (size_t)x0) * 4;
                for (int sx = x0; sx < x1; sx++, p += 4)
                    for (int c = 0; c < 4; c++) sum[c] += p[c];
            }
            const uint64_t count = (uint64_t)(x1 - x0) * (uint64_t)(y1 - y0);
            uint8_t*       d = &out[((size_t)y * (size_t)out_w + (size_t)x) * 4];
            for (int c = 0; c < 4; c++) d[c] = (uint8_t)((sum[c] + count / 2) / count);
        }
    }
    return out;
}

bool reduce(const uint8_t* rgba, int width, int height, int max_w, int max_h, std::vector<uint8_t>& out, int& out_w,
            int& out_h)
{
    if (!rgba) return false;
    const auto [w, h] = fit(width, height, max_w, max_h);
    if (w == width && h == height) return false;
    out = shrink(rgba, width, height, w, h);
    out_w = w;
    out_h = h;
    return true;
}

size_t prune_dir(const std::string& dir, size_t max_bytes)
{
    namespace fs = std::filesystem;
    const auto t0 = std::chrono::steady_clock::now();
    struct File
    {
        fs::path           path;
        fs::file_time_type when;
        uintmax_t          size;
    };
    std::vector<File> files;
    uintmax_t         total = 0;
    std::error_code   ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        std::error_code fe;
        if (!e.is_regular_file(fe) || fe) continue;
        const uintmax_t size = e.file_size(fe);
        const auto      when = e.last_write_time(fe);
        if (fe) continue;
        files.push_back({ e.path(), when, size });
        total += size;
    }
    if (total <= max_bytes) {
        klog::debug("icons", "cache within limit: {} files, {} of {} bytes, {} ms", files.size(), (unsigned long long)total, max_bytes,
                    (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
        return 0;
    }
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.when < b.when; });
    size_t gone = 0;
    for (const File& f : files) {
        if (total <= max_bytes) break;
        std::error_code re;
        if (fs::remove(f.path, re) && !re) {
            total -= f.size;
            gone++;
            klog::verbose("icons", "cache pruned: {} bytes freed", (unsigned long long)f.size);
        } else {
            klog::warn("icons", "cache: a file could not be removed ({})", re.message());
        }
    }
    klog::info("icons", "cache pruned: {} of {} files removed, {} bytes left (limit {}), {} ms", gone, files.size(),
               (unsigned long long)total, max_bytes, (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    return gone;
}

}   // namespace icon_cache
