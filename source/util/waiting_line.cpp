// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/waiting_line.hpp"

#include <algorithm>

namespace waiting_line
{

std::optional<uint32_t> minutes_of(std::optional<uint64_t> seconds)
{
    if (!seconds) return std::nullopt;
    return (uint32_t)std::max<uint64_t>(1, std::min<uint64_t>(*seconds, 7 * 24 * 3600) / 60 + (*seconds % 60 != 0));
}

uint32_t ask_again(const Place& p) { return std::max<uint32_t>(1, p.position > NEAR_POSITION ? p.retry : std::min(p.retry, NEAR_SECONDS)); }

bool can_pass(const Place& p) { return p.stand == Stand::WAITING && !p.priority && p.position != 1 && p.passes.value_or(0) > 0; }

Ending ending(uint32_t position)
{
    if (position == 1) return Ending::FIRST;
    const uint32_t tens = position % 100;
    if (tens >= 11 && tens <= 13) return Ending::OTHER;
    switch (position % 10) {
        case 1:  return Ending::ONE;
        case 2:  return Ending::TWO;
        case 3:  return Ending::THREE;
        default: return Ending::OTHER;
    }
}

}   // namespace waiting_line
