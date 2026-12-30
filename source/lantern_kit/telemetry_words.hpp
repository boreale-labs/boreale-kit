// telemetry_words — the kit's choices (util/sharing) in the words of the
// Lantern SDK and back, for what tells a server (lantern_kit/sharing) and what
// asks before a code (lantern_kit/sign_in_attempt).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>

#include <lantern/lantern.hpp>

#include "util/sharing.hpp"

namespace lantern_kit
{

sharing::Items             items_of(const lantern::TelemetrySections& sections, const lantern::TelemetryUses& uses);
sharing::Items             items_of(const lantern::TelemetryChoices& choices);
lantern::TelemetrySections sections_of(sharing::Items items);
lantern::TelemetryUses     uses_of(sharing::Items items);
lantern::TelemetryChoices  choices_of(sharing::Items items);
int64_t                    days_of(const lantern::HistoryDays& days);   // sharing::NO_LIMIT for none
lantern::HistoryDays       days_of(int64_t days);

// The screen an app shows before it asks for a code (SPEC.md § 5.10), as the
// shared screen takes it: `ask` and `offered` hold its lines, nothing is on.
sharing::State terms_of(const lantern::PairingScreen& screen);

}   // namespace lantern_kit
