// DirectLinkActivity — two consoles linked by radio with no router around them (util/direct_link), the same screen
// in every app: one of the two ways is picked, the other console is waited for, both screens then show the same
// code, and the screen says when the console is back on its network and why a link ended.
//
// What goes over the link is the app's: it gives the two ways in its own words and is told when the link is made,
// when it drops and when the network is back. Nothing opens by itself: a way is pressed on each console
// (Lantern § 19.8). The app turns the direct link on (direct_link::set_allowed) before it opens this screen, and
// calls direct_link::shutdown() when it closes.
//
// The link outlives the screen only to come back to the network: leaving the screen closes it.
// The layout is the kit's (resources/xml/activity/direct_link.xml).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/direct_link.hpp"
#include "util/direct_link_page.hpp"

class DirectLinkActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/direct_link.xml");

    // One of the two ways: its console opens the link (give) or joins it (take).
    struct Side
    {
        const char* icon = "gamepad";
        std::string title;
        std::string text;
        // Asked when the way is pressed: false when this console cannot take it now, and it has said why.
        std::function<bool()> ready;
    };
    // Every function is called on the UI thread and may be empty.
    struct Service
    {
        std::string name;   // this console's, said by radio: never an account's
        Side        give;   // opens
        Side        take;   // joins
        std::function<void(direct_link::Role)> opening;   // before the radio is taken: stop what needs the network
        std::function<void(direct_link::Role, const direct_link::Status&)> linked;
        std::function<void()> dropped;   // the other console is gone, this one still off its network
        std::function<void()> ended;     // the link is over and the network settled, or none was opened
        std::function<std::string(direct_link::Role)> doing;   // what goes over the link now, asked while linked
    };

    // Opens the screen. While a link of an earlier one is still up or going back to the network, that one is shown.
    static void show(Service service);

    ~DirectLinkActivity() override;
    void onContentAvailable() override;

    // Draws the page the link asks for, and again what changes on it. UI thread.
    void refresh();

  private:
    void build(direct_link_page::Page next);
    void start(direct_link::Role role);
    void leave();
    void ask_close();

    direct_link_page::Page shown   = direct_link_page::Page::Choose;
    bool                   built   = false;
    aurore::Label*         changes = nullptr;   // the seconds left, or what goes over the link
    ui::Alive              alive   = ui::make_alive();

    AURORE_BIND(aurore::Box, main, "dl_main");
    AURORE_BIND(aurore::Box, side, "dl_side");
};
