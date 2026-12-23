// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/path_trail.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>

namespace path_trail
{

namespace
{
constexpr float MARK = 24, LINE = 40;

// The mark of a step: its number, a check once it is behind.
aurore::Box* mark(size_t number, bool behind, bool here)
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setJustifyContent(aurore::JustifyContent::CENTER);
    box->setDimensions(MARK, MARK);
    box->setCornerRadius(MARK / 2);
    box->setShrink(0);
    if (here) {
        box->setThemeColor("backgroundColor", "cadran/teal");
    } else {
        box->setThemeColor("borderColor", behind ? "cadran/teal" : "cadran/text3");
        box->setBorderThickness(1.5f);
    }
    if (behind) box->addView(cadran::kit::icon("check", 14, "cadran/teal"));
    else box->addView(cadran::kit::label(std::to_string(number), cadran::kit::TEXT_META, here ? "aurore/background" : "cadran/text2"));
    return box;
}
}   // namespace

aurore::View* make(const std::vector<std::string>& labels, size_t at)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setId("path_trail");
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setMarginBottom(26);
    for (size_t i = 0; i < labels.size(); i++) {
        if (i > 0) {
            auto* line = new aurore::Box();
            line->setDimensions(LINE, 2);
            line->setMargins(0, 12, 0, 12);
            line->setShrink(0);
            line->setThemeColor("backgroundColor", i <= at ? "cadran/teal" : "cadran/line");
            row->addView(line);
        }
        row->addView(mark(i + 1, i < at, i == at));
        aurore::Label* name = cadran::kit::label(labels[i], cadran::kit::TEXT_NOTE, i == at ? "cadran/text" : "cadran/text2");
        name->setSingleLine(true);
        name->setMarginLeft(8);
        row->addView(name);
    }
    return row;
}

}   // namespace path_trail
