// ServersActivity — the Lantern servers, the same screen in every app
// (action/servers_flow): a card each with its name, who this console is there,
// what is shared and its state; A opens its page. Under them, find one on the
// network or type its address, and the servers another one names that were not
// added.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <memory>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "view/settings_rows.hpp"

class ServersActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/servers.xml");

    ~ServersActivity() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    void        refresh();
    void        fill();
    std::string say() const;   // what is on screen, to rebuild only when it changes

    std::unique_ptr<settings_rows::Rows> others;   // "Servers not added"
    std::string                          shown;
    int                                  listener = 0;
    aurore::RepeatingTimer               timer;
    ui::Alive                            alive = ui::make_alive();

    AURORE_BIND(aurore::Box, root, "sl_root");
};
