// sim_range — the part of a file a Range asks for, as the apps' fake Lantern
// servers answer it (lantern-sdk's SPEC.md § 9.5: a restore of some parts).
// Desktop simulators only; no dependency on the SDK, whose ResponseHandler is
// the `Handler` below.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace sim_range
{

struct Slice
{
    uint64_t first = 0, last = 0, size = 0;   // last included; size of the whole body

    uint64_t    length() const { return last - first + 1; }
    std::string content_range() const
    {
        return "bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" + std::to_string(size);
    }
};

// "bytes=a-b" or "bytes=a-", the end brought back into the body. Nothing when
// the header says anything else or starts past the body: a server answers 416.
inline std::optional<Slice> of(std::string_view range, uint64_t size)
{
    constexpr std::string_view unit = "bytes=";
    if (!size || !range.starts_with(unit)) return std::nullopt;
    range.remove_prefix(unit.size());
    const size_t dash = range.find('-');
    if (dash == std::string_view::npos) return std::nullopt;
    const auto number = [](std::string_view text, uint64_t& out) {
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
        return error == std::errc{} && end == text.data() + text.size();
    };
    Slice s{ 0, size - 1, size };
    if (!number(range.substr(0, dash), s.first)) return std::nullopt;
    if (const std::string_view end = range.substr(dash + 1); !end.empty()) {
        if (!number(end, s.last)) return std::nullopt;
        s.last = std::min(s.last, size - 1);
    }
    if (s.first >= size || s.first > s.last) return std::nullopt;
    return s;
}

// Answers 206 with that part of `body` (the one `s` was made for). `etag`:
// sent when not empty.
template <class Handler>
void send(Handler& h, std::string_view body, const Slice& s, std::string_view etag = {})
{
    if (!h.on_status(206) || !h.on_header("Content-Type", "application/octet-stream") ||
        !h.on_header("Content-Length", std::to_string(s.length())) || !h.on_header("Content-Range", s.content_range()) ||
        (!etag.empty() && !h.on_header("ETag", etag)))
        return;
    const std::string_view piece = body.substr((size_t)s.first, (size_t)s.length());
    (void)h.on_body(std::as_bytes(std::span(piece.data(), piece.size())));
}

}   // namespace sim_range
