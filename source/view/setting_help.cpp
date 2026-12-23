// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/setting_help.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/ui/ui.hpp>

#include <algorithm>
#include <yoga/Yoga.h>

#include "kit_text.hpp"
#include "util/klog.hpp"

using namespace aurore::literals;

namespace setting_help
{

namespace
{
namespace kit = cadran::kit;

constexpr const char* MARK_ID = "setting_help_mark";
constexpr float TOUCH = 44;     // what a finger needs
constexpr float DISC = 22;      // what is seen
constexpr float TEXT = 18;

// A catalog's text, empty when it has none under this key.
std::string text_of(const std::string& key, const std::string& arg)
{
    const std::string text = aurore::internal::getRawStr(key);
    if (text == key) return "";
    // The app's name and id, as in the kit's other texts (kit_text.hpp).
    return key.starts_with("kit/") ? kit_text::str(key.substr(4), arg) : aurore::getStr(key, arg);
}

aurore::Label* paragraph(const std::string& text)
{
    if (aurore::Dialog::nativeSpec()) return aurore::Dialog::makeNativeText(text);
    return kit::label(text, TEXT, "cadran/text2");
}

// "?" in a ring, in the quiet ink: there is more to read, nothing is wrong.
class Mark : public aurore::View
{
  public:
    Mark(aurore::Box* its_row, std::string its_base, std::string its_title, std::string its_arg)
        : row(its_row), base(std::move(its_base)), title(std::move(its_title)), arg(std::move(its_arg))
    {
        this->setId(MARK_ID);
        this->setFocusable(false);
        this->setDimensions(aurore::dp(TOUCH), aurore::dp(TOUCH));
        this->setShrink(0);
        this->setAlignSelf(aurore::AlignSelf::CENTER);
        // The row's own tap is interrupted by this one: the mark never flips the switch it explains.
        this->addGestureRecognizer(new aurore::TapGestureRecognizer([this](aurore::TapGestureStatus status, aurore::Sound* sound) {
            if (status.state != aurore::GestureState::END) return;
            *sound = aurore::SOUND_CLICK;
            aurore::Application::giveFocus(this->row);
            this->openHelp();
        }));
    }

    void set(std::string its_base, std::string its_title, std::string its_arg)
    {
        this->base = std::move(its_base);
        this->title = std::move(its_title);
        this->arg = std::move(its_arg);
    }

    void openHelp()
    {
        std::string name = this->title;
        if (name.empty())
            if (auto* cell = dynamic_cast<aurore::DetailCell*>(this->row)) name = cell->title->getFullText();
        open(this->base, name, this->arg);
    }

    // Not focusable (the row is), yet a finger finds it.
    View* hitTest(aurore::Point point) override
    {
        if (this->getAlpha() == 0.0f || this->getVisibility() != aurore::Visibility::VISIBLE) return nullptr;
        return this->getFrame().pointInside(point) ? this : nullptr;
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style, aurore::FrameContext* ctx) override
    {
        const float r = aurore::dp(DISC) / 2, cx = x + width / 2, cy = y + height / 2;
        const NVGcolor ink = this->a(ctx->theme[this->row->isFocused() ? "cadran/teal" : "cadran/text3"]);
        nvgBeginPath(vg);
        nvgCircle(vg, cx, cy, r - 0.75f);
        nvgStrokeWidth(vg, 1.5f);
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
        nvgFontFaceId(vg, aurore::Application::getDefaultFont());
        nvgFontSize(vg, r * 1.45f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, ink);
        nvgText(vg, cx, cy + r * 0.06f, "?", nullptr);
    }

  private:
    aurore::Box* row;
    std::string  base, title, arg;
};

// Where the mark goes in its row.
void place(aurore::Box* row, Mark* mark)
{
    if (row->getAxis() == aurore::Axis::COLUMN) {   // a tile: its corner
        mark->setPositionType(aurore::PositionType::ABSOLUTE);
        mark->setPositionTop(aurore::dp(6));
        mark->setPositionRight(aurore::dp(6));
        row->addView(mark);
        return;
    }
    auto* cell = dynamic_cast<aurore::DetailCell*>(row);
    if (!cell) {   // a chip: its end
        row->addView(mark);
        return;
    }
    const auto& children = row->getChildren();
    const auto title = std::find(children.begin(), children.end(), cell->title.getView());
    if (title != children.end()) {
        // Right after the words: the title no longer takes the free room, the
        // mark's margin does (the value may still run into it: DetailCell::onLayout).
        const size_t at = title - children.begin();
        cell->title->setGrow(0);
        cell->title->setShrink(1);
        cell->title->setMarginRight(0);
        YGNodeStyleSetMarginAuto(mark->getYGNode(), YGEdgeRight);   // View::AUTO is not a margin to setMarginRight (NaN)
        row->addView(mark, at + 1);
        return;
    }
    // The title and the value in one column (Android's rows): after it.
    for (size_t i = 0; i < children.size(); i++)
        if (cell->title->getParent() == children[i]) {
            row->addView(mark, i + 1);
            return;
        }
    row->addView(mark);
}

void add_section(aurore::Box* body, const char* icon, const char* title, const std::string& text)
{
    if (text.empty()) return;
    aurore::Box* head = kit::kicker(icon, kit_text::str(std::string("setting_help/") + title));
    head->setMarginTop(aurore::dp(24));
    head->setMarginBottom(aurore::dp(10));
    body->addView(head);
    body->addView(paragraph(text));
}
}   // namespace

void open(const std::string& base, const std::string& title, const std::string& arg)
{
    const std::string what = text_of(base + "/what", arg);
    if (what.empty()) {
        klog::error("help", "no help text under {}", base);
        return;
    }
    klog::info("help", "setting help opened: {}", base);

    auto* body = new aurore::Box(aurore::Axis::COLUMN);
    body->setId("cadran_dialog_body");
    body->setAlignItems(aurore::AlignItems::STRETCH);
    cadran::pad_dialog_body(body, 30, 40, 34);
    if (!title.empty()) {
        aurore::Label* name = cadran::dialog_title(title);
        name->setMarginBottom(aurore::dp(16));
        body->addView(name);
    }
    body->addView(paragraph(what));
    add_section(body, "sparkle", "practice", text_of(base + "/practice", arg));
    add_section(body, "check", "advice", text_of(base + "/advice", arg));
    add_section(body, "alert", "limits", text_of(base + "/limits", arg));

    aurore::Dialog* dialog = ui::box_dialog(body);
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->setCancelable(true);
    // The button that opened it closes it.
    dialog->getAppletFrame()->registerAction("", BUTTON, [dialog](aurore::View*) {
        dialog->close();
        return true;
    }, true);
    cadran::style_dialog(dialog, cadran::Emphasis::NONE);
    dialog->open();
}

void attach(aurore::Box* row, const std::string& base, const std::string& title, const std::string& arg)
{
    if (!row) {
        klog::warn("help", "no row for the help {}", base);
        return;
    }
    if (auto* before = dynamic_cast<Mark*>(row->getView(MARK_ID))) {
        before->set(base, title, arg);
        return;
    }
    auto* mark = new Mark(row, base, title, arg);
    place(row, mark);
    row->registerAction(kit_text::str("setting_help/hint"), BUTTON, [mark](aurore::View*) {
        mark->openHelp();
        return true;
    });
    klog::verbose("help", "help {} on a row", base);
}

}   // namespace setting_help
