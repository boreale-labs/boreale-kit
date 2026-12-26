// The keys of the Boréale apps: one action, one key, in all of them. A screen
// takes its key from here, never from aurore::BUTTON_* for an action listed
// below, so two apps cannot drift apart (docs/keys.md).
// A, B, the D-pad and the sticks are Aurore's: accept, back, move.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

namespace keys
{

using Key = aurore::ControllerButton;

// Everywhere
inline constexpr Key NOTICES = aurore::BUTTON_Y;       // the bell
inline constexpr Key REFRESH = aurore::BUTTON_X;       // read again
inline constexpr Key MENU    = aurore::BUTTON_START;   // ＋: every section; on a screen with changes, save
inline constexpr Key PREVIOUS_PAGE = aurore::BUTTON_LB;   // the tabs at the top, round from one end to the other
inline constexpr Key NEXT_PAGE     = aurore::BUTTON_RB;

// Home and the screens of a tab; on a list that sorts, − opens its sort and filters instead
inline constexpr Key PREFERENCES = aurore::BUTTON_BACK;   // −
inline constexpr Key SORT_FILTER = aurore::BUTTON_BACK;

// Lists
inline constexpr Key SEARCH      = aurore::BUTTON_RSB;   // R3
inline constexpr Key VIEW        = aurore::BUTTON_LSB;   // L3: grid or list
inline constexpr Key NEXT_FILTER = aurore::BUTTON_LT;    // ZL
inline constexpr Key NEXT_SORT   = aurore::BUTTON_RT;    // ZR

// Elsewhere, where nothing is sorted or filtered
inline constexpr Key HELP = aurore::BUTTON_LT;   // ZL on a setting (view/setting_help)
inline constexpr Key UNDO = aurore::BUTTON_RT;   // ZR
inline constexpr Key CLEAR      = aurore::BUTTON_LT;   // ZL: empty a finished list
inline constexpr Key UPDATE_ALL = aurore::BUTTON_RT;   // ZR, on Home

// A keyboard has no stick to click: V for L3, F for R3 (desktop and web). Once, at start.
inline void map_keyboard()
{
    aurore::Application::mapKey(aurore::AuroreKeyCombination(aurore::AURORE_KBD_KEY_V), VIEW);
    aurore::Application::mapKey(aurore::AuroreKeyCombination(aurore::AURORE_KBD_KEY_F), SEARCH);
}

}   // namespace keys
