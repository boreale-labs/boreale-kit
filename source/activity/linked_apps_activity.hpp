// LinkedAppsActivity — the apps of other authors that use the console's link
// (bl:link), or ask to: the parent allows them, sets what they may do and
// takes the agreement back. The same screen in every app
// (action/linked_apps_logic: relay-grants.json; the agent applies it within
// seconds). The app puts line() in its menu, behind its code when it has one
// (hooks().allowed gates every change too).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "action/linked_apps_logic.hpp"
#include "util/settings_lines.hpp"

class LinkedAppsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/linked_apps.xml");

    // What the app adds to it; all unset in the simplest app.
    struct Hooks
    {
        // Whether a change may go on now (a PIN to enter…): false stops it, the
        // app having said why. Unset: allowed.
        std::function<bool()> allowed;
        // Opens the app's page of the agent: offered when the agent is missing,
        // stopped or too old.
        std::function<void()> open_agent;
    };
    static Hooks& hooks();

    // The one line for the cell of the app's Preferences that opens this screen
    // ("1 waiting", "Allowed: 2", "None"), and its colour when `color` is given.
    static std::string summary(const char** color = nullptr);
    // Whether an app waits for an answer. UI thread.
    static bool waiting();
    // The line of the app's Preferences or Connections that opens this screen:
    // its summary, in amber while an app waits. `may_open`: asked first (a PIN
    // to enter…), false keeps the screen closed, the app having said why.
    // The app adds what is its own (help, applies).
    static settings_lines::Line line(std::string id, std::function<bool()> may_open = {});

    void onContentAvailable() override;
    void onResume() override;

  private:
    void build(const std::string& focus = "");

    ui::Alive alive = ui::make_alive();

    AURORE_BIND(aurore::Box, root, "la_root");
};

// One app: what it is, what it may do, and the agreement given or taken back.
class LinkedAppActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/linked_apps.xml");

    // `waiting`: the page of its request, else of the decision taken.
    LinkedAppActivity(std::string module, std::string identity, bool waiting);

    void onContentAvailable() override;

  private:
    void build(const std::string& focus = "");
    bool allowed_to_change();
    // Says how a write went, then shows the file as it is; true when written.
    bool said(linked_apps_logic::Saved saved, const std::string& why);

    std::string module, identity;
    bool        waiting;
    // What a request will be allowed, chosen before agreeing.
    bool publish = true, orders = true, seeded = false;

    ui::Alive alive = ui::make_alive();

    AURORE_BIND(aurore::Box, root, "la_root");
};
