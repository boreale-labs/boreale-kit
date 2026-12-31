// ServerInfoActivity — "Server": who runs the library or the service this console
// is signed in to, the same screen in every app: the server's card (logo,
// name, provided by…), its address, software and key, its web site as a QR
// code, and the ways to the account and the messages when the app has them.
//
// The app gives a Service of plain data (util/server_space.hpp): nothing of
// its protocol is known here. What is known already is shown at once, then
// `load`, if any, brings it up to date.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"

class ServerInfoActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/server_info.xml");

    struct Reply
    {
        server_space::Got    got = server_space::Got::FAILED;
        std::string          detail{};
        server_space::Server server{};
        suspension::Notice   suspension{};   // with SUSPENDED
    };
    struct Service
    {
        server_space::Server server;   // as the app last knew it: a name or an address at least
        // Asks the server again. Blocking, off the UI thread. May be unset.
        std::function<Reply()> load;
        // The ways on, each a line when set.
        std::function<void()> open_account;
        std::function<void()> open_messages;
        int                   unread = 0;   // messages, said on their line
    };

    explicit ServerInfoActivity(Service s);
    void onContentAvailable() override;

  private:
    void load();
    void fill();
    void add_detail(aurore::Box* card, const std::string& title, const std::string& value, const char* icon);

    Service           service;
    bool              loading = false;
    server_space::Got last = server_space::Got::OK;   // how the last load ended
    suspension::Notice suspended{};
    std::string       detail;
    ui::Alive         alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "sv_head");
    AURORE_BIND(aurore::Box, main, "sv_main");
    AURORE_BIND(aurore::Box, side, "sv_side");
};
