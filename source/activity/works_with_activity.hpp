// WorksWithActivity — "Apps and companions" (action/works_with_flow): what
// other authors made for the app, then what Boréale did, each with what it
// does and whether the console shows it; beside the list, who made the focused
// one and its address as a QR code to scan with a phone.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>
#include <vector>

#include "action/works_with_flow.hpp"
#include "ui/ui.hpp"

class WorksWithActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/works_with.xml");

    void onContentAvailable() override;

  private:
    void fill();
    void add_group(const std::string& title, const std::vector<works_with_flow::Item>& items, bool ours);
    void add_line(const works_with_flow::Item& item);
    void show(const works_with::Entry& entry);

    ui::Alive alive = ui::make_alive();

    AURORE_BIND(aurore::Box, list, "ww_list");
    AURORE_BIND(aurore::Box, side, "ww_side");
};
