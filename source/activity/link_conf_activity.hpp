// LinkConfActivity — the broker's settings the Boréale homebrews share
// (config/boreale/link.conf), edited from any of them; the agent and every app
// read the same file. A short screen (util/settings_lines): the switch, the
// broker's address, port and TLS, who the console is on it, its name. What is
// seldom touched (the MQTT version, the prefixes of the topics) is behind
// Advanced, or on a screen of the app's own that takes advanced_lines().
// Each change is saved at once (action/link_conf_logic) and said when it
// cannot be. The layout is the app's (resources/xml/activity/settings.xml: a
// scrolling Box "lc_list").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <memory>
#include <string>

#include "util/settings_lines.hpp"
#include "view/settings_rows.hpp"

class LinkConfActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/settings.xml");

    // What the app adds to it; all unset in the simplest app.
    struct Hooks
    {
        // Whether a change may go on now (a PIN to enter…): false stops it, the
        // app having said why. The link can change the console: PlayGuard asks.
        std::function<bool()> allowed;
        // After a change was saved: the app reads it again (its own link).
        std::function<void()> changed;
        // The app shows advanced_lines() on a screen of its own: no Advanced here.
        bool advanced_elsewhere = false;
    };
    static Hooks& hooks();

    // The one line for the cell of the app's Preferences that opens this
    // screen ("mqtt.example.org:1883", "Off", "Not set"), and its colour when
    // `color` is given.
    static std::string summary(const char** color = nullptr);

    // The MQTT version (lc_mqtt), the topics' prefix (lc_topic_prefix) and
    // Home Assistant's (lc_discovery_prefix), read from the file now: made when
    // the screen that shows them opens.
    static settings_lines::Lines advanced_lines();

    void onContentAvailable() override;
    void onResume() override;

  private:
    std::unique_ptr<settings_rows::Rows> rows;
    aurore::Label*                       clear_note = nullptr;   // the link without TLS, said
    std::shared_ptr<bool>                alive = std::make_shared<bool>(true);
    void                                 say_clear();

    AURORE_BIND(aurore::Box, list, "set_root");
};
