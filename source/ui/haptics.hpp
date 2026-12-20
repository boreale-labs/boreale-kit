// haptics (ui) — the controller's short vibration at the few moments that
// deserve one: a confirmation, a task done, an error (util/haptics gives the
// pulses and the gate). Never on navigation. Off by default
// (kit_settings::Settings::haptics, Preferences › Haptic feedback); the
// desktop and web simulators stay silent and only log what would play.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include "util/haptics.hpp"

namespace ui
{

// Plays `e` on the first controller (the handheld's own, else the first pad)
// when the setting is on and the gate lets it: from any thread, never
// blocks (the pulses run on a background task). Does nothing otherwise.
void haptic(haptics::Event e);

}   // namespace ui
