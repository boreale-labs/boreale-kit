// led_flow — the controllers' HOME light as the app uses it: the glue between
// core/led (patterns, renewal, the console's door), the setting
// (Preferences › Controller light) and the journal. The app calls install()
// once at start-up, tick() from its loop, and shutdown() when it closes; its
// long tasks call core/led's led_work_begin() / led_work_end(ok).
//
// The light is off by default until the console test says it works under
// every firmware and on a Switch 2 in Switch 1 mode (plans/boreale/
// etude-oqb-updater-2026-12-20.md, OQ4). The kit does not call it itself.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace led_flow
{

// The journal (module "led") and the saved setting (kit_settings::controller_led).
// Safe to call more than once.
void install();

// The setting changed, or was loaded: turning it on shows one flash so the
// user sees what it does (`preview`), off takes the light off at once.
void set_enabled(bool enabled, bool preview);

// From the app's loop, about every second (it looks at the light at most
// twice a second, whatever the rate).
void tick();

// When the app closes (Aurore's close request): every light goes out, but
// the restart light, which is meant to stay.
void shutdown();

}   // namespace led_flow
