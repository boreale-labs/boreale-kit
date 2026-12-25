// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/mosaic.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/section_row.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/mosaic.hpp>
#include <aurore/cadran/ui/prefs.hpp>
#include <aurore/cadran/view/cadran_icon.hpp>

namespace section_row
{

namespace
{
constexpr float HEIGHT = 64, SQUARE = 40;

// Above and below the words, and between the name and the note.
constexpr float ROOM = 6, GAP = 2;
// The same in the largest text, where most notes take two lines: the lines of a
// note closer to one another than to the next row.
constexpr float LARGEST_ROOM = 14, LARGEST_GAP = 4, LARGEST_LINE = 1.3f;

class Row : public aurore::Box
{
  public:
    Row() : aurore::Box(aurore::Axis::ROW) {}

    void set_note(aurore::Label* label)
    {
        this->note = label;
        this->line = label->getLineHeight();
    }

    // Each time it is shown: the size may have changed on a screen opened over it
    void willAppear(bool resetState) override
    {
        this->fit();
        aurore::Box::willAppear(resetState);
    }

    void fit()
    {
        const bool  largest = ui::prefs().text_size == "largest";
        const float room    = aurore::dp(largest ? LARGEST_ROOM : ROOM);
        this->setPadding(room, aurore::dp(12), room, aurore::dp(12));
        if (!this->note) return;
        this->note->setMarginTop(aurore::dp(largest ? LARGEST_GAP : GAP));
        this->note->setLineHeight(largest ? LARGEST_LINE : this->line);
    }

  private:
    aurore::Label* note = nullptr;
    float          line = 0;   // the note's own line height
};
}

aurore::Box* make(const std::string& icon, const std::string& name, const std::string& note)
{
    namespace kit = cadran::kit;
    auto* box = new Row();
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setMinHeight(aurore::dp(HEIGHT));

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
        words->addView(under);
        box->set_note(under);
    }
    box->addView(words);
    box->fit();
    return box;
}

}   // namespace section_row

#endif   // Aurore's mosaic
