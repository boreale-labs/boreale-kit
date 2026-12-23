// SharingChoicesActivity — what a person shares with a server, one switch a
// line: what the console sends, what the server does with it, and whether it
// is told which messages were seen. The same screen for the question's
// "Choose", where nothing is on beforehand, and for the setting, where what is
// on is turned off as easily as on, and says that it is erased.
//
// The app gives a Service (action/sharing_flow does it over Lantern); nothing
// of the protocol is known here. What may block runs off the UI thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"
#include "util/sharing.hpp"

class SharingChoicesActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/sharing_choices.xml");

    struct Service
    {
        server_space::Server server;

        // For a question: what it asks, and what is done with the choices once
        // this screen has closed. Unset: the setting, which does it itself.
        std::function<void(sharing::Items yes)> picked;
        sharing::State                          asked;

        // The setting's. Blocking, off the UI thread.
        std::function<sharing::State()>                                               load;
        std::function<sharing::Reply(const sharing::State& shown, sharing::Items yes)> change;
        // On the UI thread, after a change was kept: something may be sent.
        std::function<void()> changed;
        // Opens the sign-in screen, once this one has closed. Unset: not offered.
        std::function<void()> sign_in_again;

        // Whether the person may start sharing (a parent's code); on the UI
        // thread. Unset: yes. Stopping never asks.
        std::function<bool()> allowed;
    };

    explicit SharingChoicesActivity(Service s);
    void onContentAvailable() override;

  private:
    bool asking() const { return (bool)service.picked; }
    void load();
    void busy(const char* text);   // a card in place of the lines, "" for none
    void fill();
    void fill_main();
    void fill_side();
    void fill_note();
    void add_section(const std::string& title, sharing::Items items);
    void check_all();
    void validate();
    void save(sharing::Items to);
    void leave();

    Service        service;
    sharing::State state;
    sharing::Items shown;    // the lines
    sharing::Items chosen;   // the switches
    bool           loaded = false;
    std::string    working;
    ui::Alive      alive = ui::make_alive();
    aurore::Label* note = nullptr;
    std::vector<std::pair<sharing::Item, aurore::BooleanCell*>> cells;

    AURORE_BIND(aurore::Box, head, "sc_head");
    AURORE_BIND(aurore::Box, main, "sc_main");
    AURORE_BIND(aurore::Box, side, "sc_side");
};
