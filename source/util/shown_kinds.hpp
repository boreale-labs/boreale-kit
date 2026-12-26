// shown_kinds — which of the console's titles a screen shows: the games, the
// homebrew (the HOME menu icons made for it) or both. The apps keep the choice
// by its word ("games", "homebrews", "both") and say it with kit/kinds/<word>.
// Header-only, plain C++.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string_view>

#include "util/title_id.h"

namespace shown_kinds
{

enum class Kinds : int { Games, Homebrews, Both };

constexpr const char* WORDS[] = { "games", "homebrews", "both" };

inline const char* word(Kinds kinds)
{
    return WORDS[static_cast<int>(kinds)];
}

// Nothing kept, or a word this version does not know: the games.
inline Kinds of_word(std::string_view word)
{
    return word == WORDS[1] ? Kinds::Homebrews : word == WORDS[2] ? Kinds::Both : Kinds::Games;
}

inline bool keeps(Kinds kinds, uint64_t id)
{
    return kinds == Kinds::Both || title_id_is_game(id) == (kinds == Kinds::Games);
}

}   // namespace shown_kinds
