// The general preferences every app shows: the same words, icons, ids and
// effects in all of them. Each is a line (util/settings_lines): one function a
// setting. activity/prefs_screens strings them into a menu of short screens,
// with the app's own.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>

#include "util/settings_lines.hpp"

namespace prefs_rows
{

inline constexpr const char* ID_LANGUAGE  = "pf_language";
inline constexpr const char* ID_THEME     = "pf_theme";
inline constexpr const char* ID_PALETTE   = "pf_palette";
inline constexpr const char* ID_TEXT_SIZE = "pf_text_size";
inline constexpr const char* ID_DENSITY   = "pf_density";
inline constexpr const char* ID_EFFECTS   = "pf_effects";
inline constexpr const char* ID_APPEARANCE = "pf_appearance";
inline constexpr const char* ID_LOOK      = "pf_look_shared";
inline constexpr const char* ID_INTRO     = "pf_intro";
inline constexpr const char* ID_FESTIVE   = "pf_festive";
inline constexpr const char* ID_LED       = "pf_controller_led";
inline constexpr const char* ID_HAPTICS   = "pf_haptics";
inline constexpr const char* ID_SUPPORT   = "pf_support_reminder";
inline constexpr const char* ID_AWAKE     = "pf_keep_awake";
inline constexpr const char* ID_NOTICES_REMIND = "pf_notices_ack_remind";
inline constexpr const char* ID_NOTICES_OTHERS = "pf_notices_others";

// Two switches live in the app's own settings.
struct Hooks
{
    std::function<bool()>     intro;                // show the intro (LoadingActivity::INTRO_US)
    std::function<void(bool)> set_intro;
    std::function<bool()>     look_shared;          // the look shared with the other homebrews
    std::function<void(bool)> set_look_shared;      // saved with the look (ui::save_prefs)
};

// Each of these lines, for a screen of its own or an app's (util/settings_lines,
// view/settings_rows). The words, the icon and what a change does are said here
// once, whichever screen shows the line.
settings_lines::Line language();
settings_lines::Line theme();
settings_lines::Line palette();
settings_lines::Line text_size();
settings_lines::Line density();
settings_lines::Line effects();
settings_lines::Line appearance();   // applies only where Aurore has another look to offer
settings_lines::Line look_shared(const Hooks& hooks);
settings_lines::Line intro(const Hooks& hooks);
settings_lines::Line festive();
settings_lines::Line controller_led();
settings_lines::Line haptics();
settings_lines::Line support();
settings_lines::Line keep_awake();
settings_lines::Line notices_remind();
settings_lines::Line notices_others();

}   // namespace prefs_rows
