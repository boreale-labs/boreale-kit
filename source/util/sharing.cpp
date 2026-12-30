// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/sharing.hpp"

namespace sharing
{
namespace
{
constexpr Items MAIN{ Item::VIEW, Item::STATISTICS, Item::MESSAGES, Item::RANKINGS };   // DOWNLOADS and HISTORY only add to them
constexpr Items RANKED{ Item::GAMES, Item::PLAY };   // all that the rankings read
constexpr Items WITH_DOWNLOADS{ Item::STATISTICS, Item::MESSAGES, Item::RANKINGS };
}   // namespace

const char* name(Item item)
{
    switch (item) {
        case Item::SYSTEM:     return "system";
        case Item::GAMES:      return "apps";
        case Item::HOMEBREW:   return "homebrew";
        case Item::PLAY:       return "play";
        case Item::TRANSFERS:  return "transfers";
        case Item::VIEW:       return "view";
        case Item::STATISTICS: return "statistics";
        case Item::MESSAGES:   return "messages";
        case Item::RANKINGS:   return "rankings";
        case Item::DOWNLOADS:  return "downloads";
        case Item::HISTORY:    return "history";
        case Item::SEEN:       return "seen";
    }
    return "?";
}

const char* name(Offer offer)
{
    switch (offer) {
        case Offer::NONE:       return "asks for nothing";
        case Offer::ASKS:       return "asks";
        case Offer::OLD_ACCESS: return "old access";
    }
    return "?";
}

std::string names(Items items)
{
    std::string out;
    for (const Item i : ITEMS)
        if (items.has(i)) out += (out.empty() ? "" : ",") + std::string(name(i));
    return out;
}

Items working(Items chosen)
{
    Items out = chosen & Items{ Item::SEEN };
    Items sections = chosen & SECTIONS;
    const Items able = reading(sections, chosen);
    Items uses = able & MAIN;
    if (uses == Items{ Item::RANKINGS }) sections = sections & RANKED;
    if (sections.empty() || uses.empty()) return out;
    if (!(uses & WITH_DOWNLOADS).empty()) uses = uses | (chosen & Items{ Item::DOWNLOADS });
    return out | sections | uses | (able & Items{ Item::HISTORY });
}

Items reading(Items sections, Items uses)
{
    if (sections.empty()) return {};
    Items out = uses & USES;
    if ((sections & RANKED).empty()) out.remove(Item::RANKINGS);
    if (sections == Items{ Item::TRANSFERS }) out.remove(Item::HISTORY);
    return out;
}

Items worth_asking(Items fresh, Items on) { return fresh & working(fresh | on); }

Missing missing(Items chosen)
{
    if ((chosen & (SECTIONS | USES)).empty() || !(working(chosen) & USES).empty()) return Missing::NOTHING;
    return (chosen & MAIN).empty() ? Missing::USE : Missing::SECTION;
}

std::string print_of(const State& state)
{
    std::string out = names(state.ask);
    if (state.ask.has(Item::RANKINGS)) out += " " + std::to_string(state.accounts) + " accounts";
    if (state.ask.has(Item::HISTORY)) out += " " + std::to_string(state.days) + " days";
    // What became required is another question than the one left for later.
    if (const Items due = owed(state); !due.empty()) out += " required " + names(due);
    return out;
}

Span span_of(int64_t days)
{
    if (days < 0) return { Span::Unit::FOREVER, 0 };
    if (days >= 365 && days % 365 == 0) return { Span::Unit::MONTHS, days / 365 * 12 };
    if (days >= 60 && days % 30 == 0) return { Span::Unit::MONTHS, days / 30 };
    return { Span::Unit::DAYS, days };
}

}   // namespace sharing
