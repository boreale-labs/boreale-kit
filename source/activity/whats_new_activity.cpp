// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/whats_new_activity.hpp"

#include "action/start_path.hpp"
#include "activity/changelog_activity.hpp"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "view/funding.hpp"
#include "view/release_notes.hpp"

using namespace aurore::literals;

void WhatsNewActivity::onContentAvailable()
{
    if (auto* applet = dynamic_cast<aurore::AppletFrame*>(this->getContentView()))
        applet->setTitle(std::string(APP_NAME) + " " + app::version());
    // Its place among the screens an update opens, when it is one of them
    if (aurore::View* trail = start_path::trail()) {
        header->getParent()->addView(trail, 0);
        this->registerAction(aurore::getStr("hints/continue"), aurore::BUTTON_B, [](aurore::View*) {
            aurore::Application::popActivity();
            return true;
        });
    }
    std::string date;
    const auto lines      = release_notes::current(&date);
    const auto highlights = release_notes::highlights();
    header->setTitle(kit_text::str("about/section_changelog", app::version()));
    if (!date.empty()) header->setSubtitle(date);
    // The highlights, the full list a press away; the full list when there are none.
    if (highlights.empty()) release_notes::fill(notes, lines);
    else release_notes::fill_highlights(notes, highlights);
    full->setVisibility(!highlights.empty() && !lines.empty() ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE);
    full->setOpens(true);   // a screen of its own: the chevron says it can be pressed
    full->registerClickAction([](aurore::View*) {
        aurore::Application::pushActivity(new ChangelogActivity());
        return true;
    });
    // The notes take the first focus (with no highlight), so the screen opens
    // at its top rather than scrolled to Close.
    notes->setFocusable(true);
    notes->setHideHighlight(true);
    support_note->setSingleLine(false);
    funding_box->addView(funding::cards(180, true));
    close->registerClickAction([](aurore::View*) {
        aurore::Application::popActivity();
        return true;
    });
}
