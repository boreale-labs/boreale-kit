// changelog_links — release-please's notes with its links shortened: a third
// of their size, the same words. Header-only, plain C++.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace changelog
{

// "([#815](https://github.com/…))" → "(#815)", " ([47fbc12](https://github.com/…))"
// → "". Any other link stays.
inline std::string shorten(const std::string& md)
{
    std::string out;
    out.reserve(md.size());
    std::string_view rest = md;
    while (!rest.empty()) {
        std::string_view line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(std::min(rest.size(), line.size() + 1));
        for (size_t open; (open = line.find("([")) != std::string_view::npos;) {
            out += line.substr(0, open);
            line.remove_prefix(open);
            // "([ref](https://github.com/…))", the whole of it
            const size_t close = line.find(']');
            const size_t end   = line.find("))");
            const std::string_view ref = line.substr(2, close == std::string_view::npos ? 0 : close - 2);
            const bool number = ref.size() > 1 && ref[0] == '#' && ref.find_first_not_of("0123456789", 1) == std::string_view::npos;
            const bool commit = ref.size() >= 7 && ref.size() <= 40 && ref.find_first_not_of("0123456789abcdef") == std::string_view::npos;
            if ((number || commit) && end != std::string_view::npos && line.substr(close).starts_with("](https://github.com/")) {
                if (number) out.append("(").append(ref).append(")");
                else if (!out.empty() && out.back() == ' ') out.pop_back();
                line.remove_prefix(end + 2);
            } else {
                out += line.substr(0, 2);
                line.remove_prefix(2);
            }
        }
        out += line;
        if (out.size() < md.size() && (!rest.empty() || md.back() == '\n')) out += '\n';
    }
    return out;
}

}   // namespace changelog
