// look_extra — the kit's own settings of the look, kept in Aurore's
// ui::Prefs::extra (a text by name) and not in fields of kit_settings: a new
// one is then read and saved by every app without a line of its own.
//   * kit/festive: Preferences › Seasonal decor, the garland, firs, snow and
//     sleigh of the holidays (ui/festive_overlay). On by default; off draws
//     and says nothing of them, whatever the day.
//   * kit/appearance: Preferences › Appearance, the profile of Aurore the app
//     wears (util/appearance, action/appearance_flow): "boreale" (the app's
//     own look, the default), "mosaique", "native" (the system's, when Aurore
//     has one) or the id of a profile, kept as it is.
//   * kit/look_ask: whether the screen that offers the looks
//     (activity/look_activity) is still to be shown at start-up. "first": a
//     new install, whose appearance was set without asking; "done": answered,
//     passed, or an appearance chosen in Preferences. Absent, settings of a
//     version before it: to be shown unless they hold an appearance.
//   * kit/palette/<appearance>: util/look_palette.
// The app calls read() on its config.json once parsed, and write() on what it
// is about to save; an app may add settings of its own to `extra`, under
// "<its id>/". In the file:
//   "look_extra": { "schema": 1, "values": { "kit/festive": "off" } }
// Pure (no call into Aurore), host-tested (tests/look_extra).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include <aurore/cadran/ui/prefs.hpp>
#include <aurore/extern/nlohmann/json.hpp>

namespace look_extra
{

// `config` (the object of config.json) into look.extra, every name kept, those
// this version does not know too. The settings an older version kept as keys
// of config.json ("festive", "appearance") are taken over when `look_extra`
// does not hold them yet, and an appearance saved as "aurore" becomes
// "boreale", its name since Aurore's neutral profile is another look. One of a newer schema (ui::EXTRA_SCHEMA) reads as
// absent and is locked (look.extra_locked): nothing changes it, nor the file's.
void read(const nlohmann::json& config, ui::Prefs& look);
// look.extra into `config`, and the older keys out of it. Locked: `config` is
// left as it is, so it must hold what the file did.
void write(nlohmann::json& config, const ui::Prefs& look);

bool        festive(const ui::Prefs& look);
std::string appearance(const ui::Prefs& look);
// False when `extra` is locked: nothing changed. The caller saves.
bool set_festive(ui::Prefs& look, bool on);
// The user's choice: the question of the looks has its answer too (ask()).
bool set_appearance(ui::Prefs& look, const std::string& choice);

enum class Ask
{
    NO,
    FIRST,     // a new install: `kit/appearance` is the app's default
    UPGRADE,   // settings from before the looks: what they show stays until a choice
};
// Settings of a new install (no file yet): `appearance` worn, and the question to ask.
void first_run(ui::Prefs& look, const std::string& appearance);
Ask  ask(const ui::Prefs& look);
// Asked: never again. False when `extra` is locked.
bool set_asked(ui::Prefs& look);

}   // namespace look_extra
