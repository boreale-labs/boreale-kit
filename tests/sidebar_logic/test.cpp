// Host tests for source/action/sidebar_logic.cpp: which tabs can be hidden,
// the list kept in order and without strangers, the start tab when it is
// hidden, and the separators left with nothing after them.
#include "check.h"

#include "action/sidebar_logic.hpp"

using namespace sidebar_logic;
using V = std::vector<std::string>;

namespace
{
// The sidebars of the two apps: each one's own tabs and its first one.
constexpr const char* GUARD_TABS[] = { "play_timer", "activity", "restrictions", "security", "history", "console", "boreale", "about" };
constexpr const char* SHELF_TABS[] = { "library", "catalogue", "downloads", "about" };
constexpr Tabs GUARD{ GUARD_TABS, "dashboard" };
constexpr Tabs SHELF{ SHELF_TABS, "home" };
}   // namespace

int main()
{
    CHECK(hideable(GUARD, "console") && hideable(GUARD, "about") && hideable(GUARD, "play_timer"));
    CHECK(!hideable(GUARD, "dashboard") && !hideable(GUARD, "preferences"));   // where it opens, where it comes back
    CHECK(!hideable(GUARD, "") && !hideable(GUARD, "clock") && !hideable(GUARD, "Console"));

    // Hidden or shown again, in the sidebar's order, once each.
    V h = set_hidden(GUARD, {}, "history", true);
    h = set_hidden(GUARD, h, "activity", true);
    h = set_hidden(GUARD, h, "history", true);
    CHECK(h == V({ "activity", "history" }));
    CHECK(is_hidden(h, "activity") && !is_hidden(h, "console"));
    CHECK(set_hidden(GUARD, h, "activity", false) == V({ "history" }));
    CHECK(set_hidden(GUARD, h, "activity", false) == set_hidden(GUARD, set_hidden(GUARD, h, "activity", false), "activity", false));
    // Today and Preferences can never be hidden, nor an unknown tab.
    CHECK(set_hidden(GUARD, h, "dashboard", true) == h);
    CHECK(set_hidden(GUARD, h, "preferences", true) == h);
    CHECK(set_hidden(GUARD, h, "nowhere", true) == h);
    // A list from a file with strangers and a different order comes out clean.
    CHECK(set_hidden(GUARD, { "about", "dashboard", "console", "console", "x" }, "history", false) == V({ "console", "about" }));

    // Starting on a hidden tab starts on Today.
    CHECK(start_tab(GUARD, "console", { "console" }) == "dashboard");
    CHECK(start_tab(GUARD, "console", { "about" }) == "console");
    CHECK(start_tab(GUARD, "preferences", { "preferences" }) == "preferences");
    CHECK(start_tab(GUARD, "dashboard", {}) == "dashboard");

    // PlayGuard's sidebar: Today | five tabs | Console, Boréale | Preferences, About.
    auto tab = [](bool shown) { return Entry{ false, shown }; };
    const Entry sep{ true, true };
    std::vector<Entry> all = { tab(true), sep, tab(true), tab(true), tab(true), tab(true), tab(true), sep, tab(true), tab(true), sep, tab(true), tab(true) };
    CHECK(layout(all) == std::vector<bool>(13, true));

    // Console and Boréale hidden: their separator goes with them.
    auto some = all;
    some[8].shown = false;
    some[9].shown = false;
    auto out = layout(some);
    CHECK(!out[7] && out[10] && !out[8] && !out[9] && out[6]);

    // The five hidden: the separator above them goes, not the next.
    some = all;
    for (int i = 2; i <= 6; i++) some[i].shown = false;
    out = layout(some);
    CHECK(!out[1] && out[7] && out[10]);

    // About hidden: Preferences keeps its separator; nothing but Today and Preferences left.
    some = all;
    for (int i : { 2, 3, 4, 5, 6, 8, 9, 12 }) some[i].shown = false;
    out = layout(some);
    CHECK(!out[1] && !out[7] && out[10] && out[0] && out[11] && !out[12]);

    // Nothing at all above a separator: it is not shown first.
    CHECK(layout({ sep, tab(true) }) == std::vector<bool>({ false, true }));
    CHECK(layout({}).empty());

    // Another app's sidebar: its own tabs, its own first one.
    CHECK(hideable(SHELF, "library") && !hideable(SHELF, "home") && !hideable(SHELF, "console") && !hideable(SHELF, "Library"));
    CHECK(set_hidden(SHELF, set_hidden(SHELF, {}, "downloads", true), "library", true) == V({ "library", "downloads" }));
    CHECK(set_hidden(SHELF, { "about", "home", "catalogue", "catalogue", "x" }, "downloads", false) == V({ "catalogue", "about" }));
    CHECK(start_tab(SHELF, "library", { "library" }) == "home");
    CHECK(start_tab(SHELF, "library", { "about" }) == "library");
    // PlayShelf's sidebar: Home, Library, Catalogue, Downloads | Preferences, About.
    all = { tab(true), tab(true), tab(true), tab(true), sep, tab(true), tab(true) };
    CHECK(layout(all) == std::vector<bool>(7, true));
    // The three tabs above the separator hidden: Home still stands, so the separator stays.
    some = all;
    for (int i : { 1, 2, 3 }) some[i].shown = false;
    out = layout(some);
    CHECK(out[0] && !out[1] && !out[2] && !out[3] && out[4] && out[5] && out[6]);
    some[6].shown = false;
    out = layout(some);
    CHECK(out[4] && out[5] && !out[6]);
    // Nothing shown on one side of the separator: it goes.
    CHECK(layout({ tab(false), sep, tab(true) }) == std::vector<bool>({ false, false, true }));
    CHECK(layout({ tab(true), sep, tab(false) }) == std::vector<bool>({ true, false, false }));
    return CHECK_DONE("sidebar_logic tests passed");
}
