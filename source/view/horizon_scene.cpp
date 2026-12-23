// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/horizon.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/horizon_scene.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/mosaic.hpp>

#include "util/klog.hpp"

namespace horizon = cadran::horizon;
namespace mosaic  = cadran::mosaic;

namespace horizon_scene
{

namespace
{
constexpr float HEAD_TOP    = 98, HEAD_WIDTH = 640;
constexpr float WIDTH = 1280, HEIGHT = 720;
constexpr float SKY_HEIGHT = 586, TREES_HEIGHT = 72;   // of the files of looks/horizon/img
// The words are at the left of the sky: a veil behind them, more of it on a picture of any colour
constexpr float VEIL = 0.62f, VEIL_WIDTH = 0.52f;
constexpr float PICTURE_VEIL = 0.92f, PICTURE_VEIL_WIDTH = 0.85f;
constexpr float LINE_DOWN   = 18;    // of the line, under the shore
constexpr float SMALLEST    = 17;    // of a text shrunk to its room
constexpr float SMALLEST_NAME = 32;    // of a name, before it is cut
constexpr float BUTTON      = 54;
// The house's drawing, its ground at 0: from LEFT to RIGHT, TALL high
constexpr float LEFT = -190, RIGHT = 132, TALL = 96;
constexpr float DEEP = 0.62f;   // of its reflection: how squat
// How strong: less on the pale water, for the words written over it
constexpr float MIRROR_NIGHT = 0.26f, MIRROR_DAWN = 0.17f;

bool dark()
{
    return aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK;
}

using Points = std::initializer_list<std::pair<float, float>>;

void polygon(NVGcontext* vg, Points points)
{
    bool first = true;
    for (const auto& [x, y] : points) {
        if (first) nvgMoveTo(vg, x, y);
        else nvgLineTo(vg, x, y);
        first = false;
    }
    nvgClosePath(vg);
}

// Several shapes of one colour, in one path.
void fill(NVGcontext* vg, NVGcolor color, std::initializer_list<Points> shapes)
{
    nvgBeginPath(vg);
    for (const Points& points : shapes) polygon(vg, points);
    nvgFillColor(vg, color);
    nvgFill(vg);
}

void pine(NVGcontext* vg, float x, float tall)
{
    constexpr int TIERS = 6;
    nvgMoveTo(vg, x, -tall);
    for (const int side : { 1, -1 })
        for (int i = 1; i <= TIERS; i++) {
            // Down one side, then up the other
            const float k    = static_cast<float>(side > 0 ? i : TIERS + 1 - i) / TIERS;
            const float wide = tall * 0.165f * std::pow(k, 0.85f);
            const float at   = -tall + tall * 0.9f * std::pow(k, 0.92f);
            const float out = x + static_cast<float>(side) * wide, in = x + static_cast<float>(side) * wide * 0.45f;
            nvgLineTo(vg, side > 0 ? out : in, at);
            nvgLineTo(vg, side > 0 ? in : out, at - (side > 0 ? 2.0f : 0.0f));
        }
    nvgClosePath(vg);
    nvgRect(vg, x - 1.5f, -tall * 0.12f, 3, tall * 0.12f);
}
}   // namespace

// ---- Scene

Scene::Scene()
{
    this->show_landscape();
}

void Scene::show_landscape()
{
    if (this->shown == Shown::LANDSCAPE) return;
    this->chosen++;
    this->shown = Shown::LANDSCAPE;
    this->drop_picture();
    this->set_shore(SHORE);
    this->set_veil(VEIL, VEIL_WIDTH);
    this->load();
}

bool Scene::show_picture(const icon_decode::Pixels& picture)
{
    if (picture.empty() || !scene_pictures::allowed()) {
        klog::debug("home", "scene: no picture of the app's to show, the landscape instead");
        this->show_landscape();
        return false;
    }
    this->chosen++;
    this->shown = Shown::PICTURE;
    this->pictures.release();
    this->drop_picture();
    // Across the screen, 16:9, its lower part under the water
    this->own = this->add_picture(0, PICTURE_SHORE + SKY_HEIGHT - SHORE - HEIGHT, WIDTH, HEIGHT);
    this->own->setImageFromRGBA(picture.rgba.data(), picture.width, picture.height);
    this->own_bytes = picture.rgba.size();
    this->set_shore(PICTURE_SHORE);
    this->reflect(this->own);
    this->set_veil(PICTURE_VEIL, PICTURE_VEIL_WIDTH);
    klog::debug("home", "scene: a picture of {} x {} over the lake", picture.width, picture.height);
    this->load();
    return true;
}

void Scene::load()
{
    if (this->shown == Shown::LANDSCAPE)
        this->pictures.show({ { "img/horizon/sky_dark.jpg", "img/horizon/sky_light.jpg", 0, 0, WIDTH, SKY_HEIGHT } });
    else if (this->shown == Shown::PICTURE)
        this->pictures.show({ { "img/horizon/trees_dark.png", "img/horizon/trees_light.png", 0, PICTURE_SHORE - TREES_HEIGHT, WIDTH, TREES_HEIGHT } });
}

void Scene::drop_picture()
{
    if (!this->own) return;
    this->reflect(nullptr);
    this->removeView(std::exchange(this->own, nullptr));
    this->own_bytes = 0;
}

void Scene::release()
{
    klog::debug("home", "scene: {} KB of pictures freed", this->bytes() / 1024);
    this->pictures.release();
    this->drop_picture();
    this->set_shore(SHORE);
    this->shown = Shown::NOTHING;
}

void Scene::onThemeChanged()
{
    mosaic::Landscape::onThemeChanged();
    if (this->shown == Shown::NOTHING || !this->pictures.outdated()) return;
    // Not the app's picture over the theme's own
    if (this->shown == Shown::PICTURE && !scene_pictures::allowed()) this->show_landscape();
    else this->load();
}

// ---- House

House::House(float size) : scale(size)
{
    this->setFocusable(false);
    this->setPositionType(aurore::PositionType::ABSOLUTE);
    this->setWidth(aurore::dp((RIGHT - LEFT) * size));
    this->setHeight(this->tall());
}

float House::tall() const
{
    return aurore::dp(TALL * this->scale);
}

void House::draw_place(NVGcontext* vg, bool mirrored)
{
    const bool     night = dark();
    const NVGcolor walls = night ? nvgRGB(0x19, 0x32, 0x5a) : nvgRGB(0x3a, 0x56, 0x88);
    const NVGcolor roof  = night ? nvgRGB(0x05, 0x0b, 0x18) : nvgRGB(0x22, 0x37, 0x5f);
    const NVGcolor lit   = night ? nvgRGB(0xff, 0xc9, 0x83) : nvgRGB(0xff, 0xe0, 0xa3);

    nvgBeginPath(vg);
    for (const auto& [x, tall] : { std::pair{ -150.0f, 84.0f }, std::pair{ -172.0f, 54.0f }, std::pair{ 118.0f, 66.0f } }) pine(vg, x, tall);
    nvgFillColor(vg, roof);
    nvgFill(vg);
    if (!mirrored) {
        NVGcolor glow = nvgRGB(0xff, 0xb4, 0x5e), gone = glow;
        glow.a = 0.45f;
        gone.a = 0;
        nvgBeginPath(vg);
        nvgRect(vg, -140, -125, 200, 125);
        nvgFillPaint(vg, nvgRadialGradient(vg, -40, -30, 0, 95, glow, gone));
        nvgFill(vg);
    }
    // The chimney and the long roof, the wall under it, then the gable in front
    fill(vg, roof, { { { 52, -88 }, { 65, -88 }, { 65, -60 }, { 52, -60 } }, { { -92, -34 }, { -70, -72 }, { 80, -72 }, { 102, -34 } } });
    fill(vg, walls, { { { -82, -34 }, { 92, -34 }, { 92, 0 }, { -82, 0 } } });
    fill(vg, roof, { { { -92, -34 }, { -40, -90 }, { 12, -34 } }, { { 18, -28 }, { 33, -28 }, { 33, 0 }, { 18, 0 } } });
    fill(vg, walls, { { { -74, -35 }, { -40, -76 }, { -6, -35 }, { -6, 0 }, { -74, 0 } } });
    fill(vg, lit, { { { -62, -6 }, { -62, -36 }, { -40, -62 }, { -18, -36 }, { -18, -6 } }, { { 49, -26 }, { 76, -26 }, { 76, -12 }, { 49, -12 } } });
    fill(vg, walls, { { { -41.5f, -62 }, { -38.5f, -62 }, { -38.5f, -6 }, { -41.5f, -6 } },
                      { { -62, -33 }, { -18, -33 }, { -18, -30 }, { -62, -30 } },
                      { { 61, -26 }, { 64, -26 }, { 64, -12 }, { 61, -12 } } });
}

void House::draw(NVGcontext* vg, float x, float y, float, float height, aurore::Style, aurore::FrameContext*)
{
    const float size = aurore::dp(this->scale);
    nvgSave(vg);
    nvgTranslate(vg, x - LEFT * size, y + height);
    nvgScale(vg, size, size);
    nvgGlobalAlpha(vg, this->getAlpha());
    this->draw_place(vg, false);
    // Under the strip of land
    nvgTranslate(vg, 0, 5 / this->scale);
    nvgScale(vg, 1, -DEEP);
    nvgGlobalAlpha(vg, this->getAlpha() * (dark() ? MIRROR_NIGHT : MIRROR_DAWN));
    this->draw_place(vg, true);
    nvgRestore(vg);
}

// ---- Headline

Headline::Headline(Kind kind) : aurore::Box(aurore::Axis::COLUMN)
{
    const bool large = kind == Kind::FIGURE;
    this->setFocusable(false);
    this->setAlignItems(aurore::AlignItems::FLEX_START);
    this->setWidth(aurore::dp(HEAD_WIDTH));
    if (large) {
        this->figure = new CadranDigits();
        this->figure->setFontSize(aurore::dp(124));
        this->figure->setSmallUnits(false);
        this->figure->setFitWidth(aurore::dp(HEAD_WIDTH));
        this->figure->setThemeColor("textColor", "cadran/text");
        this->addView(this->figure);
    } else {
        this->name = words("", 72, "cadran/text", true);
        this->name->setShrinkToFitMin(SMALLEST_NAME);
        this->name->setMaxWidth(aurore::dp(HEAD_WIDTH));
        this->addView(this->name);
    }
    this->title = words("", large ? 26 : 23, "cadran/text", large);
    this->title->setMarginTop(aurore::dp(large ? -6 : 10));
    this->title->setMaxWidth(aurore::dp(HEAD_WIDTH));
    this->addView(this->title);
    this->note = words("");
    this->note->setMarginTop(aurore::dp(6));
    this->note->setMaxWidth(aurore::dp(HEAD_WIDTH));
    this->addView(this->note);
    for (aurore::View* view : this->getChildren())
    {
        // A label is never higher than its parent, whose height comes from its
        // labels here: without this, theirs is 0
        view->setMaxHeight(aurore::View::AUTO);
    }
}

void Headline::set(const std::string& large, const std::string& under, const std::string& more)
{
    const auto shown = [](const std::string& text) { return text.empty() ? aurore::Visibility::GONE : aurore::Visibility::VISIBLE; };
    if (this->figure) this->figure->setText(large);
    else this->name->setText(large);
    this->getChildren().front()->setVisibility(shown(large));
    this->title->setText(under);
    this->title->setVisibility(shown(under));
    this->note->setText(more);
    this->note->setVisibility(shown(more));
}

// ---- Canvas

Canvas::Canvas(float over) : aurore::Box(aurore::Axis::COLUMN), under(over)
{
    this->setGrow(1);
    this->setAlignItems(aurore::AlignItems::STRETCH);
}

void Canvas::put(aurore::View* view, float y)
{
    view->setPositionType(aurore::PositionType::ABSOLUTE);
    view->setPositionTop(mosaic::Landscape::down(y) - this->under);
    view->setPositionLeft(aurore::dp(SIDES));
    view->setPositionRight(aurore::dp(SIDES));
    this->addView(view);
}

Headline* Canvas::headline(Headline::Kind kind)
{
    auto* head = new Headline(kind);
    this->put(head, HEAD_TOP);
    return head;
}

horizon::ShoreLine* Canvas::shore_line()
{
    auto* line = new horizon::ShoreLine(ABOVE_LINE);
    this->put(line, SHORE);
    line->setPositionTop(mosaic::Landscape::down(SHORE) - this->under + aurore::dp(LINE_DOWN - ABOVE_LINE));
    return line;
}

House* Canvas::house()
{
    auto* house = new House();
    house->setPositionTop(mosaic::Landscape::down(SHORE) - this->under - house->tall());
    house->setPositionRight(0);
    this->addView(house);
    return house;
}

aurore::Box* Canvas::row(float y)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setGap(aurore::dp(14));
    this->put(row, y);
    return row;
}

// ---- What a row holds

aurore::Box* button(const std::string& id, const std::string& icon, const std::string& text, std::function<void()> open)
{
    aurore::Box* made = mosaic::shortcut(icon, text, "", BUTTON);
    made->setId("home/" + id);
    made->registerClickAction([id, open = std::move(open)](aurore::View*) {
        klog::info("home", "button '{}' pressed", id);
        if (open) open();
        return true;
    });
    return made;
}

aurore::View* spacer()
{
    auto* room = new aurore::Box();
    room->setGrow(1);
    return room;
}

aurore::Label* words(const std::string& text, float size, const char* ink, bool strong)
{
    aurore::Label* label = cadran::kit::label(text, size, ink);
    label->setSingleLine(true);
    label->setShrinkToFit(true);
    label->setShrinkToFitMin(SMALLEST);
    if (strong) mosaic::make_strong(label);
    return label;
}

}   // namespace horizon_scene

#endif   // Aurore's horizon
