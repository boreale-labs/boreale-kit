// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/horizon.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/horizon_scene.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/mosaic.hpp>
#include <aurore/views/bottom_bar.hpp>

#include "app_id.h"
#include "util/klog.hpp"
#include "view/horizon_feast.hpp"
#include "view/horizon_parts.hpp"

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
constexpr float MARK = 38, NAME = 25;   // the app's, in the top bar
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

// The pines of the place: where, how tall.
constexpr std::pair<float, float> PINES[] = { { -150, 84 }, { -172, 54 }, { 118, 66 } };
constexpr int   LEFT_PINES = 2;       // the first of them: the great tree of a feast takes their place
constexpr float GREAT_TREE = -152;    // where it stands
constexpr float GREAT_LOW  = 0.66f;   // of its height when the words are over the house

// Those the great tree leaves.
std::span<const std::pair<float, float>> pines(bool great)
{
    return std::span(PINES).subspan(great ? LEFT_PINES : 0);
}

// Snow along the ridges and on the pines' tops, then the lights along the eaves: still, as
// the screen draws nothing by itself.
void draw_winter(NVGcontext* vg, bool night, bool great, bool below)
{
    const NVGcolor snow = night ? nvgRGB(0xd6, 0xe4, 0xf7) : nvgRGB(0xff, 0xff, 0xff);
    fill(vg, snow, { { { -71.5f, -73 }, { -67, -76 }, { 78, -76 }, { 83, -71 }, { 86, -62 }, { 72, -66 }, { 48, -63 }, { 26, -67 }, { -2, -64 }, { -28, -66 }, { -52, -63 }, { -76, -62 } },
                     { { 50.5f, -91 }, { 66.5f, -91 }, { 66.5f, -87 }, { 50.5f, -87 } },
                     { { -40, -94 }, { 13, -35 }, { 8, -34 }, { -40, -87 }, { -88, -34 }, { -93, -35 } } });
    nvgBeginPath(vg);
    for (const auto& [x, tall] : pines(great)) {
        // A cap on the top, two tiers under it
        polygon(vg, { { x, -tall - 1 }, { x + tall * 0.055f, -tall * 0.80f }, { x + tall * 0.01f, -tall * 0.83f }, { x - tall * 0.055f, -tall * 0.79f } });
        polygon(vg, { { x - tall * 0.085f, -tall * 0.60f }, { x + tall * 0.02f, -tall * 0.67f }, { x + tall * 0.085f, -tall * 0.59f }, { x, -tall * 0.625f } });
        polygon(vg, { { x - tall * 0.125f, -tall * 0.36f }, { x - tall * 0.01f, -tall * 0.44f }, { x + tall * 0.125f, -tall * 0.35f }, { x, -tall * 0.39f } });
    }
    nvgFillColor(vg, snow);
    nvgFill(vg);
    if (below) return;   // the bulbs are too small to be seen on the water

    static const NVGcolor BULBS[] = { nvgRGB(0xff, 0xd2, 0x7a), nvgRGB(0xff, 0x7d, 0x6b), nvgRGB(0x6f, 0xe0, 0xb4) };
    constexpr int COLOURS = 3;
    for (int colour = 0; colour < COLOURS; colour++) {
        // A fill for each: nanovg sends those of one colour together
        nvgFillColor(vg, BULBS[colour]);
        int n = 0;
        const auto bulb = [&](float x, float y) {
            if (n++ % COLOURS != colour) return;
            nvgBeginPath(vg);
            nvgCircle(vg, x, y, 1.9f);
            nvgFill(vg);
        };
        // Down both sides of the gable, along the long eave
        for (int i = 0; i <= 5; i++) bulb(-88 + 9.6f * static_cast<float>(i), -34 - 9.6f * static_cast<float>(i));
        for (int i = 1; i <= 5; i++) bulb(-40 + 9.6f * static_cast<float>(i), -82 + 9.6f * static_cast<float>(i));
        for (int i = 0; i < 8; i++) bulb(20 + 11.0f * static_cast<float>(i), -32 + (i % 2 ? 1.5f : 0.0f));
        // Zigzag down a pine
        const auto& [x, tall] = pines(great).front();
        for (int i = 1; i <= 8; i++) {
            const float k = static_cast<float>(i) / 9;
            bulb(x + (i % 2 ? 1.0f : -1.0f) * tall * 0.11f * k, -tall * (1 - k * 0.92f));
        }
    }
}

// The dark veil over a picture: behind the words at the left, and behind the bar of the places.
class NightVeil : public aurore::View
{
  public:
    explicit NightVeil(float shore)
    {
        this->setFocusable(false);
        this->setPositionType(aurore::PositionType::ABSOLUTE);
        this->setPositionTop(0);
        this->setPositionLeft(0);
        this->setWidthPercentage(100);
        this->setHeight(mosaic::Landscape::down(shore));
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style, aurore::FrameContext*) override
    {
        const NVGcolor ink = aurore::Theme::getDarkTheme()["aurore/background"];
        const auto shade = [&](float strong, float weak, float x1, float y1, float x2, float y2, float wide, float high) {
            NVGcolor from = ink, to = ink;
            from.a = strong;
            to.a   = weak;
            nvgBeginPath(vg);
            nvgRect(vg, x1, y1, wide, high);
            nvgFillPaint(vg, this->a(nvgLinearGradient(vg, x1, y1, x2, y2, from, to)));
            nvgFill(vg);
        };
        // On whole pixels and without soft edges: the parts meet without a line between them
        const float held = std::round(x + width * 0.22f), gone = std::round(x + width * 0.69f);
        nvgSave(vg);
        nvgShapeAntiAlias(vg, 0);
        shade(0.93f, 0.80f, x, y, held, y, held - x, height);
        shade(0.80f, 0, held, y, gone, y, gone - held, height);
        shade(0.86f, 0, x, y, x, y + aurore::dp(140), width, aurore::dp(140));
        nvgRestore(vg);
    }
};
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

bool Scene::show_picture(const icon_decode::Pixels& picture, PictureLook how)
{
    if (picture.empty() || !scene_pictures::allowed(true)) {
        klog::debug("home", "scene: no picture of the app's to show, the landscape instead");
        this->show_landscape();
        return false;
    }
    this->chosen++;
    this->shown = Shown::PICTURE;
    this->look  = how;
    this->pictures.release();
    this->drop_picture();
    // Across the screen, 16:9, its lower part under the water
    this->own = this->add_picture(0, how.shore + SKY_HEIGHT - SHORE - HEIGHT, WIDTH, HEIGHT);
    this->own->setImageFromRGBA(picture.rgba.data(), picture.width, picture.height);
    this->own_bytes = picture.rgba.size();
    this->set_shore(how.shore);
    this->reflect(this->own);
    if (how.night) {
        this->set_veil(0, PICTURE_VEIL_WIDTH);
        this->shade = new NightVeil(how.shore);   // under the trees, which come next
        this->addView(this->shade);
    } else this->set_veil(PICTURE_VEIL, PICTURE_VEIL_WIDTH);
    klog::debug("home", "scene: a picture of {} x {} over the lake", picture.width, picture.height);
    this->load();
    return true;
}

void Scene::load()
{
    if (this->shown == Shown::LANDSCAPE)
        this->pictures.show({ { "img/horizon/sky_dark.jpg", "img/horizon/sky_light.jpg", 0, 0, WIDTH, SKY_HEIGHT } });
    else if (this->shown == Shown::PICTURE)
        this->pictures.show({ { "img/horizon/trees_dark.png", "img/horizon/trees_light.png", 0, this->look.shore - TREES_HEIGHT, WIDTH, TREES_HEIGHT } });
}

void Scene::drop_picture()
{
    if (!this->own) return;
    this->reflect(nullptr);
    this->removeView(std::exchange(this->own, nullptr));
    this->own_bytes = 0;
    if (this->shade) this->removeView(std::exchange(this->shade, nullptr));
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
    horizon_parts::refresh_night();   // behind the rest: before what is over it reads its colours
    mosaic::Landscape::onThemeChanged();
    if (this->shown == Shown::NOTHING || !this->pictures.outdated()) return;
    // Not the app's picture over the theme's own
    if (this->shown == Shown::PICTURE && !scene_pictures::allowed(true)) this->show_landscape();
    else this->load();
}

void Scene::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx)
{
    // Aurore's landscape has no ground of its own over a theme's picture: under ours, that
    // picture would show again below the shore
    if (this->bytes() && aurore::Theme::getBackground(aurore::Application::getThemeVariant()).hasImage()) {
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillColor(vg, this->a(ctx->theme["aurore/background"]));
        nvgFill(vg);
    }
    mosaic::Landscape::draw(vg, x, y, width, height, style, ctx);
    if (!horizon_feast::now()) return;
    using Kind = horizon_feast::Place::Kind;
    House* house = House::on_screen_of(this);
    const float  line  = this->shown == Shown::PICTURE ? this->look.shore : SHORE;
    horizon_feast::draw(vg, { .kind = this->shown == Shown::PICTURE ? Kind::PICTURE : !house ? Kind::FIGURES : house->in_middle() ? Kind::MIDDLE : Kind::HOUSE,
                              .x = x, .y = y, .width = width, .height = height, .shore = mosaic::Landscape::down(line), .alpha = this->getAlpha() });
}

// ---- House

namespace
{
std::vector<House*> houses;   // all there are: the UI thread's

aurore::View* top_of(aurore::View* view)
{
    while (view->hasParent()) view = view->getParent();
    return view;
}

bool shown(aurore::View* view)
{
    for (; view; view = view->hasParent() ? view->getParent() : nullptr)
        if (view->getVisibility() != aurore::Visibility::VISIBLE) return false;
    return true;
}
}   // namespace

House* House::on_screen_of(aurore::View* view)
{
    const aurore::View* top = top_of(view);
    for (House* house : houses)
        if (top_of(house) == top && shown(house)) return house;
    return nullptr;
}

bool House::in_middle()
{
    return this->getX() + this->getWidth() < aurore::Application::contentWidth * 0.8f;
}

House::~House()
{
    std::erase(houses, this);
}

House::House(float size) : scale(size)
{
    houses.push_back(this);
    this->setFocusable(false);
    this->setPositionType(aurore::PositionType::ABSOLUTE);
    this->setWidth(aurore::dp((RIGHT - LEFT) * size));
    this->setHeight(this->tall());
}

float House::tall() const
{
    return aurore::dp(TALL * this->scale);
}

void House::set_lit(float how)
{
    how = std::clamp(how, 0.0f, 1.0f);
    if (how == this->lit) return;
    this->lit = how;
    aurore::Application::requestRedraw();
}

void House::draw_place(NVGcontext* vg, bool below, bool snowed)
{
    // Behind the house, its foot in the snow
    const bool great = snowed && horizon_feast::draw_tree(vg, GREAT_TREE, this->in_middle() ? GREAT_LOW : 1, below);
    const bool     night = dark();
    const NVGcolor walls = night ? nvgRGB(0x19, 0x32, 0x5a) : nvgRGB(0x3a, 0x56, 0x88);
    const NVGcolor roof  = night ? nvgRGB(0x05, 0x0b, 0x18) : nvgRGB(0x22, 0x37, 0x5f);
    const NVGcolor dim   = nvgLerpRGBA(walls, roof, 0.55f);   // of a window nobody lights
    const NVGcolor panes = nvgLerpRGBA(dim, night ? nvgRGB(0xff, 0xc9, 0x83) : nvgRGB(0xff, 0xe0, 0xa3), this->lit);

    nvgBeginPath(vg);
    for (const auto& [x, tall] : pines(great)) pine(vg, x, tall);
    nvgFillColor(vg, roof);
    nvgFill(vg);
    if (!below && this->lit > 0) {
        NVGcolor glow = nvgRGB(0xff, 0xb4, 0x5e), gone = glow;
        glow.a = 0.45f * this->lit;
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
    fill(vg, panes, { { { -62, -6 }, { -62, -36 }, { -40, -62 }, { -18, -36 }, { -18, -6 } }, { { 49, -26 }, { 76, -26 }, { 76, -12 }, { 49, -12 } } });
    fill(vg, walls, { { { -41.5f, -62 }, { -38.5f, -62 }, { -38.5f, -6 }, { -41.5f, -6 } },
                      { { -62, -33 }, { -18, -33 }, { -18, -30 }, { -62, -30 } },
                      { { 61, -26 }, { 64, -26 }, { 64, -12 }, { 61, -12 } } });
    if (snowed) draw_winter(vg, night, great, below);
}

void House::draw(NVGcontext* vg, float x, float y, float, float height, aurore::Style, aurore::FrameContext*)
{
    const float size = aurore::dp(this->scale);
    const feasts::Feast* feast = horizon_feast::now();
    const bool  snowed = feast && feast->trees;
    nvgSave(vg);
    nvgTranslate(vg, x - LEFT * size, y + height);
    nvgScale(vg, size, size);
    nvgGlobalAlpha(vg, this->getAlpha());
    this->draw_place(vg, false, snowed);
    if (!this->mirrored) {
        nvgRestore(vg);
        return;
    }
    // Under the strip of land
    nvgTranslate(vg, 0, 5 / this->scale);
    nvgScale(vg, 1, -DEEP);
    nvgGlobalAlpha(vg, this->getAlpha() * (dark() ? MIRROR_NIGHT : MIRROR_DAWN));
    this->draw_place(vg, true, snowed);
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

void Headline::set_room(float width)
{
    this->setWidth(aurore::dp(width));
    if (this->figure) this->figure->setFitWidth(aurore::dp(width));
    for (aurore::Label* label : { this->name, this->title, this->note })
        if (label) label->setMaxWidth(aurore::dp(width));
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

// ---- Screen

aurore::View* brand()
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    CadranIcon* mark = cadran::kit::icon("mark", MARK, "cadran/text");
    mark->setId("cadran_mark");
    mark->setMarginRight(aurore::dp(10));
    box->addView(mark);
    auto* name = new CadranDigits();
    name->setFontSize(aurore::dp(NAME));
    name->setText(APP_NAME);
    name->setThemeColor("textColor", "cadran/text");
    box->addView(name);
    return box;
}

const char* behind_landscape()
{
    return aurore::Theme::getBackground(aurore::Application::getThemeVariant()).hasImage() ? "cadran/none" : "aurore/background";
}

Screen::Screen(aurore::View* end) : aurore::Box(aurore::Axis::COLUMN)
{
    this->setAlignItems(aurore::AlignItems::STRETCH);
    this->setGrow(1);
    this->landscape = new Scene();
    this->addView(this->landscape);
    aurore::Box* bar = horizon::top_bar(brand(), nullptr, end);
    bar->setMargins(0, aurore::dp(SIDES), 0, aurore::dp(SIDES));
    this->addView(bar);
    this->laid = new Canvas(aurore::dp(BAR));
    this->addView(this->laid);
    this->addView(new aurore::BottomBar());
    this->onThemeChanged();
}

void Screen::onThemeChanged()
{
    aurore::Box::onThemeChanged();
    this->setThemeColor("backgroundColor", behind_landscape());
}

// ---- Behind the other screens

Hills::Hills(float at, float lit)
{
    this->set_shore(at);
    this->house = new House(0.86f);
    this->house->set_lit(lit);
    this->house->set_mirrored(false);   // the footer is there
    this->house->setPositionType(aurore::PositionType::ABSOLUTE);
    this->house->setPositionTop(down(at) - this->house->tall());
    this->house->setPositionRight(aurore::dp(SIDES));
    this->addView(this->house);
}

namespace
{
// The far hills on a header's line, from the middle of the screen to its right edge.
class HeaderHills : public aurore::Box
{
  public:
    HeaderHills()
    {
        this->setId(HEADER);
        this->setFocusable(false);
        this->setPositionType(aurore::PositionType::ABSOLUTE);
        this->setPositionTop(0);
        this->setPositionLeft(0);
        this->setWidth(aurore::Application::contentWidth);
        this->setHeight(aurore::getStyle().getMetric("aurore/applet_frame/header_height"));
        auto* house = new House(0.34f);
        house->set_mirrored(false);
        house->setPositionType(aurore::PositionType::ABSOLUTE);
        house->setPositionBottom(0);
        house->setPositionRight(aurore::dp(SIDES + 8));
        this->addView(house);
    }

    static constexpr const char* HEADER = "horizon/header";

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx) override
    {
        constexpr int STEPS = 60;
        const NVGcolor ink = ctx->theme[dark() ? "cadran/teal" : "cadran/text2"];
        const float left = x + width * 0.42f, wide = width * 0.58f, ground = y + height;
        for (const int near : { 0, 1 }) {
            NVGcolor tone = ink, gone = ink;
            tone.a = near ? 0.20f : 0.11f;
            gone.a = 0;
            const float high = height * (near ? 0.34f : 0.62f), turn = near ? 1.9f : 0.4f;
            nvgBeginPath(vg);
            nvgMoveTo(vg, left, ground);
            for (int i = 0; i <= STEPS; i++) {
                const float u = static_cast<float>(i) / STEPS;
                // Ridges with points, as the drawn mountains', rising to the right
                const float peak = std::abs(std::sin(u * 7.3f + turn)) * 0.55f + std::abs(std::sin(u * 17.0f + turn * 3)) * 0.22f + 0.2f;
                nvgLineTo(vg, left + wide * u, ground - high * peak * std::min(1.0f, u * 2.4f));
            }
            nvgLineTo(vg, left + wide, ground);
            nvgClosePath(vg);
            nvgFillPaint(vg, this->a(nvgLinearGradient(vg, left, 0, left + wide * 0.6f, 0, gone, tone)));
            nvgFill(vg);
        }
        aurore::Box::draw(vg, x, y, width, height, style, ctx);
    }
};

void hills_of(aurore::View* focus)
{
    if (!focus || !horizon::wanted()) return;
    while (focus->hasParent()) focus = focus->getParent();
    auto* frame = dynamic_cast<aurore::AppletFrame*>(focus);
    if (!frame || !frame->getHeader() || frame->getHeader()->getVisibility() != aurore::Visibility::VISIBLE) return;
    if (!frame->getView("cadran_mark") || frame->getView(HeaderHills::HEADER)) return;
    klog::verbose("horizon", "hills put on a screen's header");
    // Over the light behind the screen, under the header's words
    frame->addView(new HeaderHills(), 1);
}
}   // namespace

void install_headers()
{
    static bool done = false;
    if (std::exchange(done, true)) return;
    aurore::Application::getGlobalFocusChangeEvent()->subscribe(hills_of);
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
