// shown_kinds_text — the words of the choice of util/shown_kinds, and the name
// a title without one is shown by.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <format>
#include <string>

#include "kit_text.hpp"
#include "util/shown_kinds.hpp"

namespace shown_kinds
{

// What the setting is called.
inline std::string setting_text()
{
    return kit_text::str("kinds/setting");
}

inline std::string text(Kinds kinds)
{
    return kit_text::str(std::string("kinds/") + word(kinds));
}

// A title the console gives no name of: what it is, and the end of its id to
// tell two of them apart.
inline std::string unnamed_text(uint64_t id)
{
    const std::string what = kit_text::str(title_id_is_game(id) ? "kinds/unnamed" : "kinds/unnamed_homebrew");
    return std::format("{} ({:05X})", what, id & 0xFFFFF);
}

}   // namespace shown_kinds
