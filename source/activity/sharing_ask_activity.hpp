// SharingAskActivity — the one question a server's sharing takes: every thing
// it asks for on one screen, with what it does with it, for how long and who
// sees it, and three answers of the same look and size: all of it, choose
// (activity/sharing_choices_activity), or none. The focus starts on "choose",
// which accepts nothing and refuses nothing; B leaves the question for later.
//
// The app gives a Service (action/sharing_flow does it over Lantern); nothing
// of the protocol is known here.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"
#include "util/sharing.hpp"

class SharingAskActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/sharing_ask.xml");

    struct Service
    {
        server_space::Server server;
        sharing::State       state;   // its `ask`, not empty
        // Asked right after what the server required was agreed to before its code:
        // what it could only ask of a signed-in account, not a change of its mind.
        bool follows = false;
        // What was accepted of it, the rest being refused. Blocking, off the UI thread.
        std::function<sharing::Reply(const sharing::State& shown, sharing::Items yes)> answer;
        // Whether the person may accept (a parent's code); on the UI thread.
        // Unset: yes. Refusing never asks.
        std::function<bool()> allowed;
        // Once this screen has closed, answered or left for later.
        std::function<void(bool answered)> done;
    };

    explicit SharingAskActivity(Service s);
    void onContentAvailable() override;

  private:
    void fill_main();
    void fill_side();
    void accept_all();
    void choose();
    void answer(sharing::Items yes);
    void close(bool answered);

    Service   service;
    bool      working = false;
    ui::Alive alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "sa_head");
    AURORE_BIND(aurore::Box, main, "sa_main");
    AURORE_BIND(aurore::Box, side, "sa_side");
};
