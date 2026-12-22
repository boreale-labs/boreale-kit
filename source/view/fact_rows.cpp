// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/fact_rows.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>

namespace fact_rows
{

void style(aurore::Box* card)
{
    card->setThemeColor("backgroundColor", "cadran/surf");
    card->setThemeColor("borderColor", "cadran/line");
    card->setBorderThickness(1);
    card->setCornerRadius(cadran::kit::RADIUS_CARD);
}

void add(aurore::Box* card, const std::string& name, const std::string& value, const char* color)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::FLEX_START);
    row->setPadding(10, 0, 10, 0);
    if (!card->getChildren().empty()) {
        row->setLineTop(1);
        row->setThemeColor("lineColor", "cadran/line");
    }
    aurore::Label* n = cadran::kit::label(name, cadran::kit::TEXT_BODY, "cadran/text2");
    n->setWidth(214);
    n->setMarginRight(16);
    n->setShrink(0.0f);
    row->addView(n);
    aurore::Label* v = cadran::kit::label(value, cadran::kit::TEXT_BODY, color);
    v->setGrow(1.0f);
    v->setShrink(1.0f);
    row->addView(v);
    card->addView(row);
}

}   // namespace fact_rows
