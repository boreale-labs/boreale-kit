// ComponentsActivity — "Components": the parts updated apart from the app, one
// line each (its version, whether it runs, what is to be had: in amber when it is
// worth a word), then what the app adds (component_flow::set_more) and the check of
// their releases, now or every day. A opens a
// component's page (activity/component_activity.hpp). What there is to show is
// component_flow's (the app's list, the last check's answers): the screen opens
// without the network, and follows each check and each change.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <memory>

#include "view/settings_rows.hpp"

class ComponentsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/components.xml");

    ~ComponentsActivity() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    void fill();
    int  listening = 0;   // component_flow::changes()
    std::unique_ptr<settings_rows::Rows> more;   // the app's lines

    AURORE_BIND(aurore::Box, body, "cps_body");
};
