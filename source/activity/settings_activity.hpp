// SettingsActivity — a short settings screen: its title and its lines
// (util/settings_lines), read again each time it is back on top. What a
// menu's line opens (activity/prefs_screens), and any app's own.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <memory>
#include <string>

#include "util/settings_lines.hpp"
#include "view/settings_rows.hpp"

class SettingsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/settings.xml");

    struct Page
    {
        std::string           id{};       // its name in the journal ("appearance")
        std::string           title{};
        settings_lines::Lines lines{};
        std::string           focus{};    // the line the focus starts on; "": the first
        std::function<void()> closed{};   // once it is gone, whatever closed it
    };

    explicit SettingsActivity(Page p);
    ~SettingsActivity() override;
    void onContentAvailable() override;
    void onResume() override;

    static void open(Page p);

  private:
    Page                                 page;
    std::unique_ptr<settings_rows::Rows> rows;

    AURORE_BIND(aurore::Box, root, "set_root");
};
