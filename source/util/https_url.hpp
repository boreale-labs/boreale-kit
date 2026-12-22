// https_url — whether an address given by a server may be shown as a QR code
// or in words: https:// only, printable ASCII, short enough for a code still
// read from a sofa. Header-only, plain C++.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>

namespace https_url
{

constexpr size_t MAX = 512;

inline bool is(const std::string& url)
{
    return url.size() > 8 && url.size() <= MAX && url.starts_with("https://") &&
           std::all_of(url.begin(), url.end(), [](unsigned char c) { return c > 0x20 && c < 0x7F; });
}

}   // namespace https_url
