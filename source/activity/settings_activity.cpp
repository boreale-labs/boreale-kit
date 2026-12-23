// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/settings_activity.hpp"

#include <utility>

#include <aurore/cadran/ui/cadran_list.hpp>

#include "util/klog.hpp"

SettingsActivity::SettingsActivity(Page p) : page(std::move(p)) {}

SettingsActivity::~SettingsActivity()
{
    klog::debug("prefs", "screen '{}' closed", page.id);
    if (page.closed) page.closed();
}

void SettingsActivity::open(Page p)
{
    aurore::Application::pushActivity(new SettingsActivity(std::move(p)));
}

void SettingsActivity::onContentAvailable()
{
    const size_t shown = settings_lines::shown(page.lines);
    klog::info("prefs", "screen '{}' opened: {} line(s)", page.id, shown);
    if (shown > settings_lines::MOST) klog::debug("prefs", "screen '{}': more than {} lines, it scrolls", page.id, settings_lines::MOST);
    if (auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView())) frame->setTitle(page.title);
    rows = std::make_unique<settings_rows::Rows>(root.getView(), page.lines);
    cadran::List(root, root).apply(rows->icons());
    aurore::View* first = page.focus.empty() ? nullptr : static_cast<aurore::View*>(rows->cell(page.focus));
    if (!first || first->getVisibility() != aurore::Visibility::VISIBLE) first = root->getDefaultFocus();
    if (first) aurore::Application::giveFocus(first);
}

// Back from a screen of its own behind one of the lines.
void SettingsActivity::onResume()
{
    aurore::Activity::onResume();
    if (rows) rows->refresh();
}
