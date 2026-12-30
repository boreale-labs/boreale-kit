// UniverseActivity — "The Boréale universe", the same screen in every app: the
// other Boréale homebrews on this console (action/boreale_apps_logic), then
// Boréale's sites (util/sites), each with what it is for; beside the list, the
// focused one's address as a QR code to scan with a phone.
//
// The app copies boreale-site's simulator/sites.json to
// resources/boreale/sites.json; without it only the homebrews are listed.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>
#include <vector>

#include "action/boreale_apps_logic.hpp"
#include "util/sites.hpp"

class UniverseActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/universe.xml");

    void onContentAvailable() override;

  private:
    // What the panel says of the focused line.
    struct Shown
    {
        std::string name, about, state, url;
    };

    void add_heading(const std::string& title);
    void add_homebrew(const boreale_apps_logic::App& app);
    void add_site(const sites::Site& site);
    void add_line(const char* icon, const Shown& shown, const std::string& under, std::function<void()> press);
    void show(const Shown& shown);

    std::vector<sites::Group> groups;

    AURORE_BIND(aurore::Box, list, "un_list");
    AURORE_BIND(aurore::Box, side, "un_side");
};
