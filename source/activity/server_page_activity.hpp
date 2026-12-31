// ServerPageActivity — one Lantern server (action/servers_flow): its state and
// what stands in the way, what this app has of it (the app's own lines, then
// what is shared), and what is set of it: signing in, its name, its addresses,
// its place in the list, removing it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <aurore/cadran/ui/guarded.hpp>

#include "lantern_kit/servers.hpp"
#include "view/settings_rows.hpp"

class ServerPageActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/server_page.xml");

    explicit ServerPageActivity(std::string server_id) : id(std::move(server_id)) {}
    ~ServerPageActivity() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    std::optional<lantern_kit::Server> server() const;
    void                               refresh();
    void                               hold_focus();
    void                               fill_state(const lantern_kit::Server& s);
    settings_lines::Lines              offers(const lantern_kit::Server& s);
    settings_lines::Lines              services(const lantern_kit::Server& s);
    settings_lines::Line               sharing_line();
    settings_lines::Lines              settings();

    std::string                          id;
    std::unique_ptr<settings_rows::Rows> own;    // what the app has, and what is shared
    std::unique_ptr<settings_rows::Rows> turned; // the services, when the app declares them
    std::unique_ptr<settings_rows::Rows> set;    // what is set of it
    std::string                          said;   // what the state card says
    int                                  listener = 0;
    bool                                 closing = false;
    aurore::RepeatingTimer               timer;
    ui::Alive                            alive = ui::make_alive();

    AURORE_BIND(aurore::Box, state_box, "pg_state");
    AURORE_BIND(aurore::Box, offers_box, "pg_offers");
    AURORE_BIND(aurore::Label, services_kicker, "pg_services_kicker");
    AURORE_BIND(aurore::Box, services_box, "pg_services");
    AURORE_BIND(aurore::Label, kicker, "pg_kicker");
    AURORE_BIND(aurore::Box, settings_box, "pg_settings");
    AURORE_BIND(aurore::Box, root, "pg_root");
};
