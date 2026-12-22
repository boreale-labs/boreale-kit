// icon_decode — a JPEG or PNG at hand (a game's icon from the console, a
// cover fetched) decoded to RGBA and made no larger than the view that shows
// it, off the UI thread: the UI thread only makes the pixels a texture. A
// picture's size is read before its pixels, so a small file that claims a
// huge picture takes no memory. Through Aurore's stb_image. Plain C++ for the
// host tests (tests/icon_decode).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace icon_decode
{

// A picture with a side longer than this is not decoded.
constexpr int MAX_SIDE = 4096;

struct Pixels
{
    std::vector<uint8_t> rgba;   // width x height, 4 bytes each; empty: no picture
    int                  width = 0, height = 0;

    bool empty() const { return rgba.empty(); }
};

// The picture `data` holds, reduced to fit in `max_w` x `max_h`, its
// proportions kept (0: as large as it is). Empty when it is not a JPEG or a
// PNG that decodes, or is too large.
Pixels decode(const uint8_t* data, size_t size, int max_w = 0, int max_h = 0);

// `full` made to fit in `max_w` x `max_h`; itself when it fits already or no
// bound is given (a picture the app decoded its own way).
Pixels fitted(Pixels full, int max_w, int max_h);

}   // namespace icon_decode
