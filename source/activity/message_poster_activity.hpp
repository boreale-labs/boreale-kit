// MessagePosterActivity — a server's message on the whole screen: the poster a
// server may ask for as the app opens, when its user allowed it for that
// server (action/message_flow), and the whole of a long message, from the
// conversation. Closed by one press of B, always; who it is from is its first
// line, so that it never passes for a screen of the app or of the console.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"
#include "view/message_view.hpp"

class MessagePosterActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/message_poster.xml");

    struct Service
    {
        server_space::Server  server;
        message_view::Host    host;
        server_space::Message message;
        std::function<void()> closed;   // once it is no more
        std::function<void(const std::string& choice)> answered;
    };

    explicit MessagePosterActivity(Service s);
    ~MessagePosterActivity() override;
    void onContentAvailable() override;

  private:
    void build();
    void fit();
    void look();   // whether the whole text was on the screen

    Service                service;
    bool                   pictured;
    bool                   cramped = false;  // the title and the buttons scroll with the words
    bool                   said = false;     // Host::seen
    int                    whole_for = 0;   // looks in a row with the end of the text shown
    ui::Alive              alive = ui::make_alive();
    aurore::RepeatingTimer timer;
    aurore::Box*            column = nullptr;
    aurore::ScrollingFrame* frame = nullptr;
    aurore::Box*            words = nullptr;
    aurore::Box*            pads = nullptr;

    AURORE_BIND(aurore::Box, root, "cadran/standalone");
};
