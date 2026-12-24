// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/section_row.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/mosaic.hpp>
#include <aurore/cadran/view/cadran_icon.hpp>

namespace section_row
{

namespace
{
constexpr float HEIGHT = 64, SQUARE = 40;
}

aurore::Box* make(const std::string& icon, const std::string& name, const std::string& note)
{
    namespace kit = cadran::kit;
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setMinHeight(aurore::dp(HEIGHT));
    box->setPadding(aurore::dp(6), aurore::dp(12), aurore::dp(6), aurore::dp(12));

    auto* square = new aurore::Box(aurore::Axis::ROW);
    square->setWidth(aurore::dp(SQUARE));
    square->setHeight(aurore::dp(SQUARE));
    square->setShrink(0);
    square->setCornerRadius(aurore::dp(12));
    square->setAlignItems(aurore::AlignItems::CENTER);
    square->setJustifyContent(aurore::JustifyContent::CENTER);
    square->setMarginRight(aurore::dp(14));
    square->setThemeColor("backgroundColor", "aurore/button/default_enabled_background");
    square->addView(kit::icon(icon.c_str(), 22, "cadran/text"));
    box->addView(square);

    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setGrow(1);
    words->setWidth(0);
    aurore::Label* title = kit::label(name, 20);
    cadran::mosaic::make_strong(title);
    words->addView(title);
    if (!note.empty()) {
        aurore::Label* under = kit::label(note, 16, "cadran/text2");
        under->setSingleLine(false);
        under->setMarginTop(aurore::dp(2));
        words->addView(under);
    }
    box->addView(words);
    return box;
}

}   // namespace section_row

#endif   // Aurore's mosaic
