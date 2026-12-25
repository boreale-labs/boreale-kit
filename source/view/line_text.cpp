// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/line_text.hpp"

#include "kit_text.hpp"

namespace line_text
{
namespace
{
using waiting_line::Stand;

void add(std::string& to, const std::string& part)
{
    if (!part.empty()) to += (to.empty() ? "" : " · ") + part;
}
}   // namespace

std::string rank(const waiting_line::Place& p)
{
    if (!p.position) return "";
    switch (waiting_line::ending(p.position)) {
        case waiting_line::Ending::FIRST: return kit_text::str("line/nth_first", p.position);
        case waiting_line::Ending::ONE:   return kit_text::str("line/nth_ends_1", p.position);
        case waiting_line::Ending::TWO:   return kit_text::str("line/nth_ends_2", p.position);
        case waiting_line::Ending::THREE: return kit_text::str("line/nth_ends_3", p.position);
        case waiting_line::Ending::OTHER: break;
    }
    return kit_text::str("line/nth_other", p.position);
}

std::string wait(const waiting_line::Place& p)
{
    if (!p.minutes) return "";
    if (*p.minutes < 60) return kit_text::str("line/about_minutes", *p.minutes);
    // Of a wait of hours, ten minutes are as near as it gets.
    const uint32_t round = (*p.minutes + 9) / 10 * 10;
    if (round % 60 == 0) return kit_text::str("line/about_hours", round / 60);
    return kit_text::str("line/about_hours_minutes", round / 60, round % 60);
}

std::string phrase(const waiting_line::Place& p)
{
    if (p.stand == Stand::TURN) return kit_text::str("line/turn");
    if (p.stand == Stand::FULL) return kit_text::str("line/full");
    if (p.stand == Stand::FREE) return "";
    std::string out = p.position ? kit_text::str("line/in_line_nth", rank(p)) : kit_text::str("line/in_line");
    if (p.priority) add(out, kit_text::str("line/first"));
    add(out, wait(p));
    return out;
}

std::string beside_rank(const waiting_line::Place& p)
{
    if (p.stand != Stand::WAITING) return phrase(p);
    std::string out = kit_text::str("line/in_line");
    if (p.priority) add(out, kit_text::str("line/first"));
    add(out, wait(p));
    add(out, kit_text::str("line/by_itself"));
    return out;
}

std::string passes(const waiting_line::Place& p)
{
    if (!p.passes) return "";
    return *p.passes == 0 ? kit_text::str("line/pass_none") : *p.passes == 1 ? kit_text::str("line/passes_one") : kit_text::str("line/passes", *p.passes);
}

}   // namespace line_text
