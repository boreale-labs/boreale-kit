// LookActivity — the choice of a look (util/appearance), offered once: at the
// first start of a new install, the app's default having the focus, and after
// an update from a version that had one look only, the look in use marked and
// kept until another is chosen. A card for each, with a picture of the app
// wearing it; one line says that the system's own look, and this choice, are
// in Preferences. B passes: nothing changes, and it is not asked again.
//
// The app opens it on its start-up path (action/start_path) when
// look_extra::ask() says so, and gives the pictures.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include "util/look_extra.hpp"

class LookActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/look.xml");

    // The app's picture (16:9, a resource's name) of its main screen in `look`, for the dark or the
    // light theme. `palette`: the palette file it is shown with, "" the look's own colours.
    using Picture = std::function<std::string(const std::string& look, const std::string& palette, bool dark)>;

    explicit LookActivity(Picture shown) : picture(std::move(shown)) {}
    void onContentAvailable() override;

  private:
    aurore::Box* card(const std::string& look, bool in_use, float picture_height);
    void choose(const std::string& look);
    void pass();

    Picture         picture;
    look_extra::Ask why = look_extra::Ask::NO;

    AURORE_BIND(aurore::Box, column, "lk_column");
    AURORE_BIND(aurore::Box, cards, "lk_cards");
    AURORE_BIND(aurore::Label, note, "lk_note");
};
