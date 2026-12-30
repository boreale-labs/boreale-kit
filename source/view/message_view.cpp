// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/message_view.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <aurore/core/bidi.hpp>
#include <yoga/Yoga.h>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/icon_decode.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using namespace aurore::literals;
using rich_message::Block;
using rich_message::Button;
using rich_message::Run;
using rich_message::Runs;

namespace message_view
{

namespace
{
using File = std::shared_ptr<const std::vector<uint8_t>>;

constexpr float RADIUS_PAD = 14;
constexpr int   BOLD = 700;
constexpr float LINE = 1.45f;

// The last images read, checked: a conversation built again does not ask for
// them again. By their digest; 512 KB each at most.
constexpr size_t  FILES_KEPT = 6;
std::mutex        s_files_lock;
std::deque<std::pair<std::string, File>> s_files;

File kept(const std::string& id)
{
    const std::scoped_lock lock(s_files_lock);
    const auto it = std::ranges::find(s_files, id, &std::pair<std::string, File>::first);
    return it != s_files.end() ? it->second : nullptr;
}

// Off the UI thread: the image's file, checked; nullptr for none.
File file_of(const std::function<std::optional<std::vector<uint8_t>>(const rich_message::Image&)>& read, const rich_message::Image& image)
{
    if (File here = kept(image.id)) return here;
    auto got = read(image);
    if (!got) {
        klog::info("messages", "a message's image is not to be had: shown without it");
        return nullptr;
    }
    std::string why;
    if (!server_space::image_ok(*got, &why)) {
        klog::warn("messages", "a message's image is not shown ({} bytes): {}", got->size(), why);
        return nullptr;
    }
    File file = std::make_shared<const std::vector<uint8_t>>(std::move(*got));
    const std::scoped_lock lock(s_files_lock);
    s_files.emplace_back(image.id, file);
    if (s_files.size() > FILES_KEPT) s_files.pop_front();
    klog::debug("messages", "a message's image read: {} bytes", file->size());
    return file;
}

// Whether one of the titles' bold faces has every letter of the text.
bool titles_have(const std::string& text)
{
    NVGcontext* vg = aurore::Application::getNVGContext();
    const int   latin = aurore::Application::getFont("cadran/digits"), others = aurore::Application::getFont("cadran/bold");
    if (latin == aurore::FONT_INVALID) return false;
    for (size_t i = 0; i < text.size();) {
        const auto byte = (unsigned char)text[i++];
        const int  more = byte >= 0xF0 ? 3 : byte >= 0xE0 ? 2 : byte >= 0xC0 ? 1 : 0;
        uint32_t   c = more == 0 ? byte : byte & (0x3Fu >> more);
        for (int k = 0; k < more && i < text.size() && ((unsigned char)text[i] & 0xC0) == 0x80; k++) c = (c << 6) | ((unsigned char)text[i++] & 0x3Fu);
        if (c > ' ' && !nvgFontHasGlyph(vg, latin, c) && (others == aurore::FONT_INVALID || !nvgFontHasGlyph(vg, others, c))) return false;
    }
    return true;
}

// The bold of a font for a text: its own; else, as on the console whose text
// font has one weight, the face of the titles; else the font as it is.
int bold_of(int font, const std::string& text)
{
    if (const int own = aurore::Application::getFontForWeight(font, BOLD); own != font) return own;
    return titles_have(text) ? aurore::Application::getFont("cadran/digits") : font;
}

// The words of a paragraph, of one or two weights (which a label cannot hold):
// cut into lines by rich_message::lay_out, with a label's own font and size, a
// line alone as tall as the others.
class MixedText : public aurore::View
{
  public:
    MixedText(Runs all, float size, std::string color_key = "cadran/text") : runs(std::move(all)), color(std::move(color_key))
    {
        like.reset(cadran::kit::label("", size));
        like->setLineHeight(LINE);
        YGNodeSetMeasureFunc(this->getYGNode(), [](YGNodeConstRef node, float width, YGMeasureMode mode, float height, YGMeasureMode height_mode) {
            auto* self = static_cast<MixedText*>(static_cast<aurore::View*>(YGNodeGetContext(node)));
            // Its room is not known yet: its height is made once it is.
            const bool  open = mode == YGMeasureModeUndefined || std::isnan(width) || width <= 0;
            const float high = self->fit(open ? 1e6f : width);
            const float wide = mode == YGMeasureModeExactly ? width : self->widest();
            return YGSize{ std::max(0.0f, wide), height_mode == YGMeasureModeExactly ? height : high };
        });
        std::string all_text;
        for (const Run& r : runs) all_text += r.text;
        this->setAccessibilityLabel(all_text);
    }

    void draw(NVGcontext* vg, float x, float y, float width, float, aurore::Style, aurore::FrameContext*) override
    {
        this->fit(width);
        nvgFontSize(vg, like->getFullFontSize());
        // On one baseline: two faces do not have the same top.
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
        nvgFillColor(vg, this->a(cadran::kit::color(color.c_str())));
        nvgFontFaceId(vg, like->getFont());
        float ascender = 0, descender = 0;
        nvgTextMetrics(vg, &ascender, &descender, nullptr);
        const float base = (line_height + ascender + descender) / 2;   // in the middle of its line
        for (const rich_message::Piece& p : pieces) {
            nvgFontFaceId(vg, face(p.bold, p.text));
            nvgText(vg, x + p.x, y + base + (float)p.line * line_height, p.text.c_str(), nullptr);
        }
    }

    void onTextScaleChanged() override
    {
        fitted = -1;
        YGNodeMarkDirty(this->getYGNode());
        this->invalidate();
    }

  private:
    int face(bool bold, const std::string& text) { return bold ? bold_of(like->getFont(), text) : like->getFont(); }

    float fit(float width)
    {
        if (std::fabs(width - fitted) < 0.5f) return tall;
        NVGcontext* vg = aurore::Application::getNVGContext();
        nvgFontSize(vg, like->getFullFontSize());
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgTextLineHeight(vg, like->getLineHeight());
        nvgFontFaceId(vg, like->getFont());
        float metrics = 0;
        nvgTextMetrics(vg, nullptr, nullptr, &metrics);
        line_height = metrics * like->getLineHeight();
        int lines = 1;
        pieces = rich_message::lay_out(runs, width, [this, vg](const std::string& text, bool bold) {
            nvgFontFaceId(vg, face(bold, text));
            return nvgTextBounds(vg, 0, 0, text.c_str(), nullptr, nullptr);
        }, &lines);
        fitted = width;
        tall = (float)lines * line_height;
        return tall;
    }

    float widest()
    {
        NVGcontext* vg = aurore::Application::getNVGContext();
        float       most = 0;
        nvgFontSize(vg, like->getFullFontSize());
        for (const rich_message::Piece& p : pieces) {
            nvgFontFaceId(vg, face(p.bold, p.text));
            most = std::max(most, p.x + nvgTextBounds(vg, 0, 0, p.text.c_str(), nullptr, nullptr));
        }
        return std::ceil(most);
    }

    Runs                             runs;
    std::string                      color;
    std::unique_ptr<aurore::Label>   like;
    std::vector<rich_message::Piece> pieces;
    float                            fitted = -1, tall = 0, line_height = 0;
};

// The words of a line or a paragraph. Right to left ones go to a label, which
// puts them in order, at the weight of their first run.
aurore::View* text_of(const Runs& runs, float size)
{
    std::string all;
    for (const Run& r : runs) all += r.text;
    if (aurore::bidiVisual(all) == all) return new MixedText(runs, size);
    aurore::Label* l = cadran::kit::label(all, size);
    l->setLineHeight(LINE);
    if (runs.size() == 1 && runs.front().bold) l->setFont(bold_of(l->getFont(), all));
    return l;
}

float text_width(const std::string& text, float size)
{
    const std::unique_ptr<aurore::Label> like(cadran::kit::label("", size));
    NVGcontext* vg = aurore::Application::getNVGContext();
    nvgFontSize(vg, like->getFullFontSize());
    nvgFontFaceId(vg, aurore::Application::getFontForWeight(like->getFont(), 600));
    return nvgTextBounds(vg, 0, 0, text.c_str(), nullptr, nullptr);
}

// A link's button: where it leads stays whole, the server's words give way.
std::string link_label(const Button& b, float room, float size)
{
    std::string text = label_of(b), label = b.label;
    while (!label.empty() && text_width(text, size) > room) {
        size_t last = label.size() - 1;
        while (last > 0 && ((unsigned char)label[last] & 0xC0) == 0x80) last--;
        label.resize(last);
        while (label.ends_with(' ')) label.pop_back();
        text = label.empty() ? b.host : label + "… · " + b.host;
    }
    return text;
}

// The image in its room, decoded off the UI thread.
class Picture : public aurore::Box
{
  public:
    Picture(const Host& host, const rich_message::Image& what, float width, float height, float radius, std::function<void()> gone)
        : aurore::Box(aurore::Axis::ROW)
    {
        this->setWidth(width);
        if (height > 0) this->setHeight(height);
        else this->setHeightPercentage(100);
        this->setShrink(0);
        this->setCornerRadius(radius);
        this->setThemeColor("backgroundColor", "cadran/surf2");
        // Sharp on a television too, never larger than the file.
        const int max_w = (int)(width * 1.5f), max_h = (int)((height > 0 ? height : 720) * 1.5f);
        // Decoded to cover the room: the side that is cut stays longer than it.
        const float scale = std::max((float)max_w / (float)what.width, (float)max_h / (float)what.height);
        const int   w = (int)std::ceil((float)what.width * std::min(1.0f, scale)), h = (int)std::ceil((float)what.height * std::min(1.0f, scale));
        ui::in_background("A message's image", [this, weak = ui::Weak(alive), read = host.image, what, w, h, width, height, radius, gone = std::move(gone)]() {
            const File file = file_of(read, what);
            auto       pixels = std::make_shared<icon_decode::Pixels>();
            if (file) *pixels = icon_decode::decode(file->data(), file->size(), w, h);
            if (file && pixels->empty()) klog::warn("messages", "a message's image does not decode ({} bytes)", file->size());
            aurore::sync(ui::guarded(weak, [this, pixels, width, height, radius, gone]() {
                if (pixels->empty()) {
                    if (gone) gone();
                    return;
                }
                auto* picture = new aurore::Image();
                picture->setScalingType(aurore::ImageScalingType::FILL);
                picture->setImageFromRGBA(pixels->rgba.data(), pixels->width, pixels->height);
                picture->setWidth(width);
                if (height > 0) picture->setHeight(height);
                else picture->setHeightPercentage(100);
                picture->setCornerRadius(radius);
                this->addView(picture);
                klog::verbose("messages", "a message's image shown: {}x{} px", pixels->width, pixels->height);
            }));
        });
    }

  private:
    ui::Alive alive = ui::make_alive();
};

// The address goes to a phone, whole, with its host apart: a server's label
// says what it wants.
void show_link(const Button& b)
{
    klog::info("messages", "a message's link shown");
    auto* body = new aurore::Box(aurore::Axis::ROW);
    body->setAlignItems(aurore::AlignItems::CENTER);
    body->setPadding(32, 36, 24, 36);
    aurore::Box* code = cadran::kit::qr(b.url, 230, "", "");
    code->setShrink(0);
    body->addView(code);
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(400);
    words->setMarginLeft(30);
    server_card::add_label(words, kit_text::str("messages/link_to"), cadran::kit::TEXT_BODY, "cadran/text2");
    aurore::Label* host = cadran::kit::display(b.host, 28);
    host->setMarginTop(10);
    words->addView(host);
    if (!b.label.empty()) server_card::add_label(words, b.label, cadran::kit::TEXT_BODY, "cadran/text", 12);
    server_card::add_label(words, b.url, cadran::kit::TEXT_META, "cadran/text3", 12);
    body->addView(words);
    aurore::Dialog* dialog = ui::box_dialog(body);
    dialog->addButton("hints/ok"_i18n, []() {});
    dialog->setCancelable(true);
    cadran::style_dialog(dialog);
    dialog->open();
}

// The answer off the UI thread; for a server that waits for the agreement, its screen, then once again.
void send_answer(const Host& host, const std::string& message, const std::string& id, std::weak_ptr<bool> weak,
                 std::function<void(const std::string&)> answered, bool again = false)
{
    klog::info("messages", "answering a message");
    ui::in_background("Answer a message", [host, message, id, weak, answered, again]() {
        std::string why;
        const bool  ok = host.answer(message, id, &why);
        aurore::sync(ui::guarded(weak, [host, ok, why, message, id, weak, answered, again]() {
            if (!ok) {
                klog::warn("messages", "answer not taken: {}", why);
                const bool owed = why == server_space::WHY_TERMS;
                if (owed && !again && host.agreement) {
                    klog::info("messages", "the server waits for an agreement: what it requires is shown");
                    return host.agreement(ui::guarded(weak, [host, message, id, weak, answered]() {
                        send_answer(host, message, id, weak, answered, true);
                    }));
                }
                ui::haptic(haptics::Event::ERROR);
                return ui::error(kit_text::str("messages/answer_failed"), owed ? kit_text::str("terms/held") : why);
            }
            klog::info("messages", "answer taken");
            ui::notify(kit_text::str("messages/answer_sent"), ui::Toast::Done);
            if (answered) answered(id);
        }));
    });
}

void ask_answer(const Host& host, const std::string& server_name, const std::string& message, const rich_message::Choice& choice,
                const std::shared_ptr<bool>& alive, std::function<void(const std::string&)> answered)
{
    ui::confirm(kit_text::str("messages/answer_ask", choice.label) + "\n\n" + kit_text::str("messages/answer_text", server_name),
                kit_text::str("messages/answer_send"),
                ui::guarded(alive, [host, message, id = choice.id, weak = std::weak_ptr<bool>(alive), answered]() {
                    send_answer(host, message, id, weak, answered);
                }));
}

void behind_pin(const Host& host, const std::shared_ptr<bool>& alive, std::function<void()> then)
{
    if (host.guard) host.guard(ui::guarded(std::weak_ptr<bool>(alive), std::move(then)));
    else then();
}

aurore::Box* row_of(float gap)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setMarginTop(gap);
    return row;
}
}   // namespace

Style poster_style(float width) { return { 25, width, 62, 24, 30, 56, 23 }; }
Style bubble_style(float width) { return { 20, width, 46, 20, 30, 46, 20 }; }

aurore::Box* words(const std::vector<Block>& blocks, const Style& style)
{
    auto* box = new aurore::Box(aurore::Axis::COLUMN);
    box->setAlignItems(aurore::AlignItems::STRETCH);
    bool first = true;
    for (const Block& b : blocks) {
        const float gap = first ? 0 : style.text * 0.55f;
        first = false;
        if (b.kind == Block::Kind::HEADING) {
            std::string text;
            for (const Run& r : b.lines.front()) text += r.text;
            aurore::Label* l = cadran::kit::display(text, style.text * 1.15f);
            l->setLineHeight(1.25f);
            l->setMarginTop(gap);
            box->addView(l);
        } else if (b.kind == Block::Kind::PARAGRAPH) {
            aurore::View* text = text_of(b.lines.front(), style.text);
            text->setMarginTop(gap);
            box->addView(text);
        } else {
            for (size_t i = 0; i < b.lines.size(); i++) {
                auto* row = new aurore::Box(aurore::Axis::ROW);
                row->setAlignItems(aurore::AlignItems::FLEX_START);
                row->setMarginTop(i == 0 ? gap : style.text * 0.25f);
                auto* dot = new MixedText({ { "•", false } }, style.text, "cadran/teal");
                dot->setWidth(style.text * 1.1f);
                dot->setShrink(0);
                row->addView(dot);
                aurore::View* text = text_of(b.lines[i], style.text);
                text->setWidth(0);
                text->setGrow(1);
                row->addView(text);
                box->addView(row);
            }
        }
    }
    return box;
}

aurore::Box* picture(const Host& host, const rich_message::Image& image, float width, float height, float radius, std::function<void()> gone)
{
    return new Picture(host, image, width, height, radius, std::move(gone));
}

void prepare(const Host& host, const rich_message::Image& image, std::function<void(bool)> ready)
{
    ui::in_background("A message's image", [read = host.image, image, ready = std::move(ready)]() {
        const bool there = file_of(read, image) != nullptr;
        aurore::sync([ready, there]() { ready(there); });
    });
}

bool has_picture(const Host& host, const server_space::Message& m) { return host.image && m.parts.image; }

std::string label_of(const Button& b)
{
    using Screen = Button::Screen;
    switch (b.kind) {
        case Button::Kind::OPEN_TITLE:
        case Button::Kind::OPEN_HOMEBREW: return b.name.empty() ? kit_text::str("messages/see_page") : kit_text::str("messages/see_name", b.name);
        case Button::Kind::GET_TITLE: return b.name.empty() ? kit_text::str("messages/get") : kit_text::str("messages/get_name", b.name);
        case Button::Kind::LINK: return b.label.empty() ? b.host : b.label + " · " + b.host;
        case Button::Kind::ANSWER: return "";
        case Button::Kind::OPEN_SCREEN: break;
    }
    switch (b.screen) {
        case Screen::UPDATES:   return kit_text::str("messages/see_updates");
        case Screen::DOWNLOADS: return kit_text::str("messages/see_downloads");
        case Screen::REQUESTS:  return kit_text::str("messages/see_requests");
        case Screen::ACCOUNT:   return kit_text::str("messages/see_account");
        case Screen::TELEMETRY: break;
    }
    return kit_text::str("messages/see_telemetry");
}

bool shown(const Host& host, const Button& b)
{
    if (b.kind == Button::Kind::LINK) return true;
    if (b.kind == Button::Kind::ANSWER) return (bool)host.answer;
    return host.press && host.can && host.can(b);
}

aurore::Box* pad(const std::string& text, float height, float size, float side, const std::shared_ptr<bool>& alive, std::function<void()> run)
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setJustifyContent(aurore::JustifyContent::CENTER);
    box->setMinHeight(height);
    box->setPadding(4, side, 4, side);
    box->setThemeColor("backgroundColor", "cadran/surf2");
    box->setThemeColor("borderColor", "cadran/line");
    box->setBorderThickness(1);
    box->setCornerRadius(cadran::kit::corner(RADIUS_PAD));
    box->setFocusable(true);
    box->setHideHighlightBackground(true);
    box->setHighlightCornerRadius(cadran::kit::corner(RADIUS_PAD));
    box->setAccessibilityRole(aurore::AccessibilityRole::BUTTON);
    box->setAccessibilityLabel(text);
    aurore::Label* l = cadran::kit::label(text, size);
    l->setFontWeight(600);
    l->setSingleLine(true);
    l->setShrink(1);
    box->addView(l);
    box->registerClickAction([weak = std::weak_ptr<bool>(alive), run = std::move(run)](aurore::View*) {
        aurore::sync(ui::guarded(weak, run));   // the press over: the pad may go with what it does
        return true;
    });
    box->addGestureRecognizer(new aurore::TapGestureRecognizer(box));
    return box;
}

aurore::Box* buttons(const Host& host, const std::string& server_name, const server_space::Message& m, const Style& style,
                     const std::shared_ptr<bool>& alive, std::function<void(const std::string&)> answered)
{
    constexpr float GAP = 14;
    aurore::Box* column = nullptr;
    aurore::Box* line = nullptr;
    float        used = 0;
    // In lines by hand: the focus goes from one to the next with the arrows.
    const auto put = [&](aurore::Box* one, float width, bool fresh) {
        if (!column) {
            column = new aurore::Box(aurore::Axis::COLUMN);
            column->setAlignItems(aurore::AlignItems::FLEX_START);
        }
        width = std::min(width, style.width);
        if (!line || fresh || used + GAP + width > style.width) {
            line = row_of(column->getChildren().empty() ? 0 : GAP);
            column->addView(line);
            used = 0;
        }
        if (used > 0) one->setMarginLeft(GAP);
        used += (used > 0 ? GAP : 0) + width;
        one->setMaxWidth(style.width);
        line->addView(one);
    };
    for (const Button& b : m.parts.buttons) {
        if (b.kind == Button::Kind::ANSWER || !shown(host, b)) continue;
        const std::string text = b.kind == Button::Kind::LINK ? link_label(b, style.width - 2 * style.pad_side - 4, style.pad_text) : label_of(b);
        put(pad(text, style.pad_height, style.pad_text, style.pad_side, alive, [host, b, alive]() {
            klog::info("messages", "a message's button pressed: kind {}", (int)b.kind);
            if (b.kind == Button::Kind::LINK) behind_pin(host, alive, [b]() { show_link(b); });
            else host.press(b);
        }), text_width(text, style.pad_text) + 2 * style.pad_side + 4, false);
    }
    for (const Button& b : m.parts.buttons) {
        if (b.kind != Button::Kind::ANSWER || !shown(host, b)) continue;
        bool fresh = true;
        for (const rich_message::Choice& c : b.choices) {
            const bool   chosen = c.id == b.chosen;
            aurore::Box* one = pad(c.label, style.ask_height, style.ask_text, style.pad_side, alive,
                                   [host, server_name, id = m.id, c, chosen, alive, answered]() {
                if (chosen) return ui::notify(kit_text::str("messages/answer_same"));
                behind_pin(host, alive, [host, server_name, id, c, alive, answered]() { ask_answer(host, server_name, id, c, alive, answered); });
            });
            float width = text_width(c.label, style.ask_text) + 2 * style.pad_side + 4;
            if (chosen) {
                one->setThemeColor("backgroundColor", "cadran/teal_soft");
                one->setThemeColor("borderColor", "cadran/teal");
                aurore::View* check = cadran::kit::icon("check", style.ask_text, "cadran/teal");
                check->setMarginRight(8);
                one->addView(check, 0);
                one->setAccessibilityLabel(kit_text::str("messages/answer_yours", c.label));
                width += style.ask_text + 8;
            }
            put(one, width, std::exchange(fresh, false));
        }
    }
    return column;
}

aurore::Box* why_me(const Host& host, const server_space::Message& m, const std::shared_ptr<bool>& alive)
{
    if (!m.parts.targeted) return nullptr;
    aurore::Box* row = row_of(0);
    // On two lines where the language needs them, the button right after it.
    const std::string why = kit_text::str("messages/chosen");
    auto* said = new aurore::Box(aurore::Axis::COLUMN);
    said->setAlignItems(aurore::AlignItems::STRETCH);
    said->setWidth(0);
    said->setGrow(1);
    said->setMaxWidth(std::ceil(text_width(why, cadran::kit::TEXT_META)) + 4);
    server_card::add_label(said, why, cadran::kit::TEXT_META, "cadran/text2");
    row->addView(said);
    if (host.stop_targeting) {
        aurore::Box* stop = pad(kit_text::str("messages/chosen_stop"), 36, cadran::kit::TEXT_META, 14, alive, host.stop_targeting);
        stop->setMarginLeft(12);
        stop->setShrink(0);
        row->addView(stop);
    }
    return row;
}

}   // namespace message_view
