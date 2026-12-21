// sidebar_logic — which tabs of the main screen's sidebar are shown: the ones
// the user hid (the app's hidden_tabs setting), never the first tab nor
// Preferences, and the separators that would be left with nothing after them.
// Plain C++ so the host tests can run it (tests/sidebar_logic); the app's
// main screen applies it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <span>
#include <string>
#include <vector>

namespace sidebar_logic
{

// The app's sidebar: the tabs that may be hidden, in the sidebar's order (not
// the first tab, not Preferences), and the first tab, where it opens when the
// tab it should start on is hidden.
struct Tabs
{
    std::span<const char* const> hideable;
    const char*                  home;
};

// A tab that may be hidden: one of tabs.hideable.
bool hideable(const Tabs& tabs, const std::string& id);

bool is_hidden(const std::vector<std::string>& hidden, const std::string& id);

// `hidden` with `id` hidden or shown again: only tabs that can be hidden, once
// each, in the sidebar's order. Anything else leaves it as it was.
std::vector<std::string> set_hidden(const Tabs& tabs, const std::vector<std::string>& hidden, const std::string& id, bool hide);

// The tab to start on: `start`, or tabs.home when that one is hidden.
std::string start_tab(const Tabs& tabs, const std::string& start, const std::vector<std::string>& hidden);

// One line of the sidebar, top to bottom: a tab (shown or not) or a separator.
struct Entry
{
    bool separator = false;
    bool shown = true;   // a tab: not hidden; a separator: ignored
};

// What each line shows: a tab as it is, a separator only when a shown tab
// follows it (up to the next separator) and one comes before it.
std::vector<bool> layout(const std::vector<Entry>& entries);

}   // namespace sidebar_logic
