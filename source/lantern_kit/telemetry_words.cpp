// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/telemetry_words.hpp"

#include <algorithm>
#include <utility>

namespace lantern_kit
{
namespace
{
using sharing::Item;
using sharing::Items;

constexpr std::pair<Item, lantern::TelemetrySection> SECTION_OF[] = {
    { Item::SYSTEM, lantern::TelemetrySection::system },
    { Item::GAMES, lantern::TelemetrySection::apps },
    { Item::HOMEBREW, lantern::TelemetrySection::homebrew },
    { Item::PLAY, lantern::TelemetrySection::play },
    { Item::TRANSFERS, lantern::TelemetrySection::transfers },
};
constexpr std::pair<Item, lantern::TelemetryUse> USE_OF[] = {
    { Item::VIEW, lantern::TelemetryUse::view },           { Item::STATISTICS, lantern::TelemetryUse::statistics },
    { Item::MESSAGES, lantern::TelemetryUse::messages },   { Item::RANKINGS, lantern::TelemetryUse::rankings },
    { Item::DOWNLOADS, lantern::TelemetryUse::downloads }, { Item::HISTORY, lantern::TelemetryUse::history },
};
}   // namespace

Items items_of(const lantern::TelemetrySections& sections, const lantern::TelemetryUses& uses)
{
    Items out;
    for (const auto& [item, s] : SECTION_OF) out.set(item, sections.contains(s));
    for (const auto& [item, u] : USE_OF) out.set(item, uses.contains(u));
    return out;
}

Items items_of(const lantern::TelemetryChoices& choices) { return items_of(choices.sections, choices.uses); }

lantern::TelemetrySections sections_of(Items items)
{
    lantern::TelemetrySections out;
    for (const auto& [item, s] : SECTION_OF)
        if (items.has(item)) out.insert(s);
    return out;
}

lantern::TelemetryUses uses_of(Items items)
{
    lantern::TelemetryUses out;
    for (const auto& [item, u] : USE_OF)
        if (items.has(item)) out.insert(u);
    return out;
}

lantern::TelemetryChoices choices_of(Items items) { return { sections_of(items), uses_of(items) }; }

int64_t days_of(const lantern::HistoryDays& days) { return days ? (int64_t)std::min<uint64_t>(*days, INT64_MAX) : sharing::NO_LIMIT; }

lantern::HistoryDays days_of(int64_t days) { return days < 0 ? lantern::HistoryDays() : lantern::HistoryDays((uint64_t)days); }

sharing::State terms_of(const lantern::PairingScreen& screen)
{
    sharing::State state;
    state.got      = server_space::Got::OK;
    state.offer    = sharing::Offer::ASKS;
    state.required = items_of(screen.required);
    state.proposed = items_of(screen.proposed);
    state.unread   = items_of(screen.unread, {});
    state.ask      = state.required | state.proposed | items_of(screen.optional);
    state.offered  = state.ask;
    state.days     = days_of(screen.history_days);
    state.accounts = (int64_t)std::max<uint64_t>(screen.rankings_accounts.value_or(1), 1);
    return state;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
