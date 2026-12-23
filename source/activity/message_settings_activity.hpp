// MessageSettingsActivity — how a server may show its messages on this
// console, and what holds for every server: the same screen in every app, over
// the settings they share (util/message_settings). All of it stays on the
// console; only the agreement to say what was seen is the account's, and goes
// through the app.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <optional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

class MessageSettingsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/message_settings.xml");

    struct Service
    {
        std::string server{};   // its id in the settings (message_view::Host::server)
        std::string name{};
        // Whether the server is told which of its messages were seen. Absent:
        // it does not ask, and the line is not shown.
        std::optional<bool> views{};
        // Gives or takes back that agreement; false, with why. Off the UI thread.
        std::function<bool(bool on, std::string* why)> share_views;
    };

    explicit MessageSettingsActivity(Service s);
    ~MessageSettingsActivity() override;
    void onContentAvailable() override;

  private:
    void build(const std::string& focus = "");
    void pick_most();
    void pick_summary();
    void pick_quiet();
    void ask_views(bool on);

    Service   service;
    bool      asking = false;   // the agreement is on its way
    ui::Alive alive = ui::make_alive();

    AURORE_BIND(aurore::Box, root, "mst_root");
};
