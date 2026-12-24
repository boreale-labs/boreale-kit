// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/changelog_activity.hpp"

#include <aurore/cadran/util/text.hpp>

#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "view/release_notes.hpp"

using namespace aurore::literals;

void ChangelogActivity::onContentAvailable()
{
    if (auto* applet = dynamic_cast<aurore::AppletFrame*>(this->getContentView()))
        applet->setTitle(std::string(APP_NAME) + " " + app::version());
    std::string date;
    const auto lines = release_notes::current(&date);
    header->setTitle(kit_text::str("about/section_changelog", app::version()));
    if (!date.empty()) header->setSubtitle(ui::day_text(date));
    release_notes::fill(notes, lines);
    release_notes::say_english(notes);
    release_notes::take_focus(notes);
    note->setSingleLine(false);
    note->setText(kit_text::str("about/changelog_note", text::short_url(std::string(app::repo_url()) + "/releases")));
}
