// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/horizon.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/horizon_feast.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/horizon.hpp>

#include "kit_settings.hpp"
#include "ui/festive_overlay.hpp"
#include "ui/ui.hpp"
#include "util/icon_decode.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "view/scene_pictures.hpp"

namespace horizon_feast
{

namespace
{
constexpr aurore::Time SECOND = 1000000;
constexpr aurore::Time IDLE   = 25 * SECOND;        // without input, all rests until the next
constexpr aurore::Time QUICK  = SECOND / 20;        // between two frames while something crosses the sky
constexpr aurore::Time SLOW   = SECOND / 12;        // or while the snow falls
constexpr float  TAU  = 6.2831853f;
constexpr float  UNIT = 0.8f;                       // of the drawings, in px of a screen of 1280: the house's
constexpr double STILL = 9.7, STILL_FIREWORKS = 12.2;   // the moment shown when nothing may move

// The part of its drawing a picture holds: tools/look_feasts.py's FRAMES, 0 the ground under it
struct Frame
{
    float x, y, width, height;
};
constexpr Frame SHORE_FRAME = { -22, -148, 240, 150 }, BOAT_FRAME = { -102, -126, 222, 132 }, SKY_FRAME = { -80, -70, 210, 80 },
                MOON_FRAME = { -48, -48, 96, 96 }, TREE_FRAME = { -66, -210, 132, 212 };
constexpr float TREE_STAR = -178;     // the middle of its star
constexpr float MOON_RADIUS = 46;
constexpr float CLOCK_X = -8, CLOCK_Y = -46;   // the middle of the boat's clock

// On a screen of 1280 x 720
constexpr float SHORE_X = 100, BOAT_X = 372, BOAT_FAR_X = 1120;   // from the left; the last when the house is in the middle
constexpr float MOON_X = 1120, MOON_Y = 212;
constexpr float LANE = 352;           // the height of who crosses the sky, under the large words
constexpr float WATERLINE = 9;        // the boat's, under the shore

enum Kind { SHORE, BOAT, SKY, MOON, TREE, KINDS };
constexpr const char* FOLDER[KINDS] = { "shore", "boat", "sky", "moon", "tree" };

// ---- The feast of the day, and the time it moves by

struct Today
{
    bool          read = false;
    long          minute = 0;
    std::string   language;
    feasts::Feast feast;
    int           hour = 0, minutes = 0;
};
Today today;

double       seconds   = 0;       // how long it has moved
aurore::Time before    = 0;       // the run loop's last pass
aurore::Time asked     = 0;       // the last frame asked for
aurore::Time drawn     = 0;       // a landscape was, on a feast
bool         in_flight = false;   // something crosses the sky

bool may_move()
{
    return !aurore::Application::getReduceMotion() && aurore::getCPUTimeUsec() - aurore::Application::getLastInputTime() < IDLE;
}

double moment()
{
    if (!aurore::Application::getReduceMotion()) return seconds;
    return today.feast.fireworks ? STILL_FIREWORKS : STILL;
}

bool dark()
{
    return aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK;
}

float some(int i, float more = 0)
{
    const float v = std::sin((static_cast<float>(i) + more) * 127.1f + 311.7f) * 43758.5453f;
    return v - std::floor(v);
}

float wave(double turns)
{
    return static_cast<float>(std::sin(std::fmod(turns, 6.283185307179586 * 1000)));
}

// ---- Its pictures

struct Sprite
{
    std::string         file;
    int                 image = 0;
    icon_decode::Pixels pixels;
};
using Sprites = std::array<Sprite, KINDS>;

struct Pictures
{
    feasts::Feast feast;
    bool          night = false, asked = false;
    int           generation = 0;
    Sprites       sprites;
    int           glow = 0;   // a round light, white: each paint gives it its colour
};
Pictures pictures;

void release()
{
    NVGcontext* vg = aurore::Application::getNVGContext();
    size_t freed = 0;
    for (Sprite& sprite : pictures.sprites) {
        if (sprite.image) nvgDeleteImage(vg, sprite.image), freed++;
        sprite = {};
    }
    if (pictures.glow) nvgDeleteImage(vg, std::exchange(pictures.glow, 0));
    pictures.generation++;
    pictures.asked = false;
    if (freed) klog::debug("horizon", "feast: {} pictures freed", freed);
}

// A bright heart in a wide halo, as the websites' lights.
int make_glow(NVGcontext* vg)
{
    constexpr int SIZE = 64;
    constexpr std::pair<float, float> FALL[] = { { 0, 1 }, { 0.07f, 0.95f }, { 0.15f, 0.62f }, { 0.3f, 0.26f }, { 0.55f, 0.08f }, { 1, 0 } };
    std::vector<uint8_t> rgba(SIZE * SIZE * 4);
    for (int i = 0; i < SIZE * SIZE; i++) {
        const float dx = static_cast<float>(i % SIZE) - 31.5f, dy = static_cast<float>(i / SIZE) - 31.5f;
        const float far = std::min(1.0f, std::sqrt(dx * dx + dy * dy) / 31.5f);
        float       a   = 0;
        for (size_t k = 1; k < std::size(FALL); k++)
            if (far <= FALL[k].first) {
                a = FALL[k - 1].second + (FALL[k].second - FALL[k - 1].second) * (far - FALL[k - 1].first) / (FALL[k].first - FALL[k - 1].first);
                break;
            }
        // The colour already times how strong it is, as the pictures below
        std::fill_n(rgba.begin() + i * 4, 4, static_cast<uint8_t>(std::lround(a * 255)));
    }
    return nvgCreateImageRGBA(vg, SIZE, SIZE, NVG_IMAGE_PREMULTIPLIED, rgba.data());
}

void place(std::shared_ptr<Sprites> read, size_t next, int mine)
{
    if (mine != pictures.generation) return;
    if (next >= KINDS) {
        aurore::Application::requestRedraw();
        return;
    }
    Sprite& sprite = (*read)[next];
    if (!sprite.pixels.empty()) {
        sprite.image = nvgCreateImageRGBA(aurore::Application::getNVGContext(), sprite.pixels.width, sprite.pixels.height,
                                          NVG_IMAGE_PREMULTIPLIED, sprite.pixels.rgba.data());
        sprite.pixels = {};
    }
    pictures.sprites[next] = std::move(sprite);
    // One per frame: a texture is copied to the GPU on this thread
    aurore::sync([read, next, mine]() { place(read, next + 1, mine); });
}

void load(const feasts::Feast& feast, bool night)
{
    release();
    pictures.feast = feast;
    pictures.night = night;
    pictures.asked = true;
    pictures.glow  = make_glow(aurore::Application::getNVGContext());
    if (!scene_pictures::allowed(true)) return;

    const std::string names[KINDS] = { feast.town ? "town" : feast.bamboo ? "bamboo" : feast.shore, feast.boat, feast.sky,
                                       !night || feast.moon.empty() ? "" : feast.moon == "great" ? "full" : feast.moon,
                                       !feast.great ? "" : feast.gifts ? "gifts" : "great" };
    auto read = std::make_shared<Sprites>();
    for (int kind = 0; kind < KINDS; kind++)
        if (!names[kind].empty())
            (*read)[static_cast<size_t>(kind)].file = std::string("img/feasts/") + FOLDER[kind] + "_" + names[kind] + (night ? "_dark.png" : "_light.png");
    ui::in_background("Feast pictures", [read, mine = pictures.generation]() {
        size_t bytes = 0;
        for (Sprite& sprite : *read) {
            if (ui::quitting()) return;
            std::string file;
            if (sprite.file.empty()) continue;
            if (paths::read_file(std::string(AURORE_ASSET("")) + sprite.file, file))
                sprite.pixels = icon_decode::decode(reinterpret_cast<const uint8_t*>(file.data()), file.size());
            if (sprite.pixels.empty()) {
                klog::warn("horizon", "feast: {} cannot be read, the landscape goes without", sprite.file);
                continue;
            }
            // Without a dark edge once scaled: the colours times how strong they are
            std::vector<uint8_t>& rgba = sprite.pixels.rgba;
            for (size_t i = 0; i + 3 < rgba.size(); i += 4)
                for (size_t k = 0; k < 3; k++) rgba[i + k] = static_cast<uint8_t>(rgba[i + k] * rgba[i + 3] / 255);
            bytes += rgba.size();
        }
        klog::info("horizon", "feast: {} KB of pictures read", bytes / 1024);
        aurore::sync([read, mine]() { place(read, 0, mine); });
    });
}

// Those of today: asked for when a landscape is drawn, freed when none may be.
void follow()
{
    const feasts::Feast* feast = now();
    if (!feast) {
        if (pictures.asked) release();
        return;
    }
    if (drawn && (!pictures.asked || pictures.night != dark() || pictures.feast != *feast)) load(*feast, dark());
}

// ---- Drawing

void quad(NVGcontext* vg, int image, float x, float y, float width, float height, NVGcolor tint)
{
    NVGpaint paint = nvgImagePattern(vg, x, y, width, height, 0, image, 1);
    paint.innerColor = paint.outerColor = tint;
    nvgBeginPath(vg);
    nvgRect(vg, x, y, width, height);
    nvgFillPaint(vg, paint);
    // The pictures and the glow fade out before their edge, which needs no smoothing
    nvgShapeAntiAlias(vg, 0);
    nvgFill(vg);
    nvgShapeAntiAlias(vg, 1);
}

// One of the pictures, 0 of its drawing at the origin.
bool sprite(NVGcontext* vg, Kind kind, const Frame& frame, float alpha = 1)
{
    const int image = pictures.sprites[kind].image;
    if (!image) return false;
    quad(vg, image, frame.x, frame.y, frame.width, frame.height, nvgRGBAf(1, 1, 1, alpha));
    return true;
}

// The websites' colours: over the night, over the dawn.
struct Tint
{
    NVGcolor night, day;
    NVGcolor get() const { return dark() ? night : day; }
};
const Tint GOLD = { nvgRGB(255, 205, 110), nvgRGB(240, 168, 60) }, STAR = { nvgRGB(255, 232, 176), nvgRGB(255, 205, 110) },
           WARM = { nvgRGB(255, 214, 140), nvgRGB(255, 190, 92) }, FIRE = { nvgRGB(255, 150, 60), nvgRGB(255, 130, 40) },
           LEAF = { nvgRGB(200, 255, 130), nvgRGB(120, 190, 60) }, MIST = { nvgRGB(196, 178, 236), nvgRGB(255, 255, 255) },
           SNOW = { nvgRGB(255, 255, 255), nvgRGB(255, 255, 255) };
const Tint PAINTS[] = { { nvgRGB(255, 160, 190), nvgRGB(236, 84, 128) }, { nvgRGB(110, 240, 214), nvgRGB(30, 176, 152) },
                        { nvgRGB(190, 160, 255), nvgRGB(124, 88, 232) }, { nvgRGB(140, 190, 255), nvgRGB(64, 120, 236) } };

void shine(NVGcontext* vg, const Tint& tint, float x, float y, float radius, float alpha, float flat = 1)
{
    if (alpha <= 0.01f || !pictures.glow) return;
    NVGcolor color = tint.get();
    color.a = std::min(1.0f, alpha);
    quad(vg, pictures.glow, x - radius, y - radius * flat, radius * 2, radius * 2 * flat, color);
}

// Light adds to light; over the dawn it would only turn white.
void add_light(NVGcontext* vg, bool on)
{
    nvgGlobalCompositeOperation(vg, on && dark() ? NVG_LIGHTER : NVG_SOURCE_OVER);
}

// Small lights of one colour, by a few strengths: a fill for each, one shape of one colour after
// the other, which nanovg sends to the GPU as a single call, without a stencil.
class Grains
{
  public:
    void add(float x, float y, float radius, float alpha)
    {
        const int level = static_cast<int>(alpha * LEVELS);
        if (level >= 0 && alpha > 0.06f) this->levels[static_cast<size_t>(std::min(level, LEVELS - 1))].push_back({ x, y, radius });
    }
    void draw(NVGcontext* vg, const Tint& tint) const
    {
        for (int i = 0; i < LEVELS; i++) {
            const auto& all = this->levels[static_cast<size_t>(i)];
            if (all.empty()) continue;
            NVGcolor color = tint.get();
            color.a = (static_cast<float>(i) + 0.6f) / LEVELS;
            nvgFillColor(vg, color);
            for (const auto& [x, y, radius] : all) {
                nvgBeginPath(vg);
                nvgCircle(vg, x, y, radius);
                nvgFill(vg);
            }
        }
    }

  private:
    static constexpr int LEVELS = 3;
    struct Grain
    {
        float x, y, radius;
    };
    std::array<std::vector<Grain>, LEVELS> levels;
};

// A star: its halo, its heart, four long rays and four short ones, thin as a hair.
void star(NVGcontext* vg, float x, float y, float radius, float halo, float ray, float alpha)
{
    shine(vg, GOLD, x, y, halo, alpha * 0.55f);
    shine(vg, STAR, x, y, radius, alpha * 0.8f);
    nvgBeginPath(vg);
    for (int i = 0; i < 8; i++) {
        const float out = i % 2 ? ray * 0.38f : ray, angle = static_cast<float>(i) * TAU / 8, w = std::max(0.5f, ray * 0.014f);
        nvgMoveTo(vg, x + std::cos(angle) * out, y + std::sin(angle) * out);
        nvgLineTo(vg, x - std::sin(angle) * w, y + std::cos(angle) * w);
        nvgLineTo(vg, x + std::sin(angle) * w, y - std::cos(angle) * w);
        nvgClosePath(vg);
    }
    NVGcolor color = STAR.get();
    color.a = alpha * 0.6f;
    nvgFillColor(vg, color);
    nvgFill(vg);
}

// What follows is laid out on a screen of 1280 wide, its shore at 0, up negative.
struct Screen
{
    NVGcontext*          vg;
    const feasts::Feast& feast;
    Place::Kind          kind;
    double               t;
    float                width, top, bottom;   // of the window, from the shore
    float height(float y) const { return this->top + y; }   // y px down the screen
};

void draw_moon(const Screen& at)
{
    const float size = UNIT * (at.feast.moon == "great" ? 1.45f : 1.0f), x = at.width - (1280 - MOON_X), y = at.height(MOON_Y);
    const float radius = MOON_RADIUS * size;
    add_light(at.vg, true);
    shine(at.vg, at.feast.moon == "harvest" ? FIRE : STAR, x, y, radius * 3.6f, 0.5f);
    // Its way on the lake
    for (int i = 0; i < 4; i++) {
        const float f = static_cast<float>(i) / 4;
        shine(at.vg, STAR, x + wave(at.t * 0.8 + i * 2.1) * (3 + 9 * f), 6 + f * 84, (16 + 40 * f) * (0.75f + 0.25f * wave(at.t * 1.2 + i * 1.7)), 0.42f - f * 0.3f, 0.09f);
    }
    add_light(at.vg, false);
    nvgSave(at.vg);
    nvgTranslate(at.vg, x, y);
    nvgScale(at.vg, size, size);
    sprite(at.vg, MOON, MOON_FRAME);
    nvgRestore(at.vg);
}

// The star the kings follow, and the gold that falls from it.
void draw_guide(const Screen& at)
{
    const float x = at.width - (1280 - MOON_X), y = at.height(MOON_Y), swell = 1 + 0.06f * wave(at.t * 0.8);
    add_light(at.vg, true);
    for (int i = 1; i < 12; i++) {
        const float f = static_cast<float>(i) / 12;
        shine(at.vg, GOLD, x + 170 * f, y - 62 * f, 18 + 26 * f, 0.4f * std::pow(1 - f, 1.5f), 0.8f);
    }
    star(at.vg, x, y, 36 * swell, 104 * swell, 88 * swell, 0.95f);
    Grains gold;
    for (int i = 0; i < 48; i++) {
        const float age = static_cast<float>(std::fmod(some(i) * 9 + at.t, 9.0)), a = some(i, 0.5f), f = age / 9;
        const float glint = 0.35f + 0.65f * std::pow(wave(age * 4 + i), 2.0f);
        gold.add(x + (a - 0.5f) * (26 + 220 * f) + wave(age + i) * 4, y + 12 + f * 180, 0.9f + 1.1f * some(i, 0.2f), glint * std::sin(TAU / 2 * f));
    }
    gold.draw(at.vg, GOLD);
    add_light(at.vg, false);
}

// Who crosses the sky, now and then, and the stardust behind.
struct Way
{
    float x, y;
    bool  out;
};
constexpr double EACH = 40, FIRST = 1.4;
constexpr float  SPEED = 66;

Way way(const Screen& at, double t)
{
    const float span = at.width + 280, f = static_cast<float>(t - FIRST) * SPEED / span;
    return { -140 + span * f, at.height(LANE) - 20 * std::sin(TAU / 2 * std::clamp(f, 0.0f, 1.0f)) + 4 * wave(t * 1.1), f < 0 || f > 1 };
}

void draw_flyer(const Screen& at)
{
    const double turn = std::fmod(at.t, EACH);
    const Way    here = way(at, turn), next = way(at, turn + 0.1);
    const bool   dusts = at.feast.sky != "balloon" && at.feast.sky != "cranes" && at.feast.sky != "kites";
    if (dusts) {
        add_light(at.vg, true);
        for (int i = 0; i < 9; i++) {
            const Way   from = way(at, turn - i * 0.24);
            const float f = static_cast<float>(i) / 9;
            if (!from.out) shine(at.vg, GOLD, from.x - 40, from.y - 4 + wave(i * 2.1 - turn * 2) * 1.6f * f, 19 * (1 - f * 0.5f), 0.5f * std::pow(1 - f, 1.5f), 0.5f);
        }
        constexpr float PACE = 20, LIFE = 4.2f;
        Grains gold;
        int glints = 0;
        for (int i = static_cast<int>((turn - LIFE) * PACE); i < static_cast<int>(turn * PACE); i++) {
            const double born = i / static_cast<double>(PACE);
            const Way    from = way(at, born);
            const float  age = static_cast<float>(turn - born), a = some(i), b = some(i, 0.37f), f = age / LIFE;
            if (from.out || age < 0 || f > 1) continue;
            const float x = from.x - 36 - a * 22 - age * 8 * b, y = from.y - 5 + (b - 0.5f) * 13 + age * age * (1.4f + 2.8f * a) + wave(age * 2 + a * TAU) * 2;
            const float glint = (0.45f + 0.55f * std::pow(wave(age * (5 + 7 * b) + a * TAU), 2.0f)) * std::pow(1 - f, 1.4f) * std::min(1.0f, age * 5);
            if (a > 0.92f && glints++ < 8) shine(at.vg, STAR, x, y, 10 * (1 - f * 0.45f), glint);
            else gold.add(x, y, (0.8f + 1.1f * b) * (1 - f * 0.4f), glint);
        }
        gold.draw(at.vg, GOLD);
        add_light(at.vg, false);
    }
    if (here.out) return;
    in_flight = true;
    if (dusts) {
        add_light(at.vg, true);
        shine(at.vg, WARM, here.x - 14, here.y - 18, 62, 0.4f);
        add_light(at.vg, false);
    }
    nvgSave(at.vg);
    nvgTranslate(at.vg, here.x, here.y);
    nvgRotate(at.vg, std::atan2(next.y - here.y, next.x - here.x));
    nvgScale(at.vg, UNIT, UNIT);
    sprite(at.vg, SKY, SKY_FRAME);
    nvgRestore(at.vg);
}

// The fireworks. A shell climbs, opens, and each spark slows down and falls: a formula of the
// time. Volleys of four or five, in gold and one other colour, and a quiet moment after each.
void draw_shell(const Screen& at, int i, float age, int turn, const Tint& volley)
{
    constexpr float RISE = 1.15f, LAST = 3.1f, DRAG = 1.9f;
    if (age < 0 || age > RISE + LAST) return;
    in_flight = true;
    const bool  ring = some(i, 0.5f) > 0.72f, golden = turn % 3 == 0;
    const Tint& paint = golden ? GOLD : volley;
    float x, y;
    if (at.kind == Place::Kind::MIDDLE) {
        const float out = 90 + some(i + 2) * 190;   // on either side of the words
        x = turn % 2 ? out : at.width - out;
        y = at.height(150 + some(i + 3) * 130);
    } else {
        x = at.width * (0.53f + 0.43f * std::fmod(some(i + 2) + static_cast<float>(turn) * 0.381966f, 1.0f));
        y = at.height(172 + some(i + 3) * 96);
    }
    const float power = (at.kind == Place::Kind::MIDDLE ? 74 : 88) * (0.75f + some(i + 4) * 0.5f);
    if (age < RISE) {
        const float f = 1 - std::pow(1 - age / RISE, 2.0f);
        for (int k = 0; k < 5; k++) {
            const float g = f - static_cast<float>(k) * 0.03f;
            if (g > 0) shine(at.vg, GOLD, x + wave(g * 9 + i) * 2, -12 + (y + 12) * g, 5 - static_cast<float>(k) * 0.6f, (1 - static_cast<float>(k) / 5) * (1 - f * 0.45f));
        }
        return;
    }
    const float s = age - RISE, flash = std::exp(-s * 5.5f);
    shine(at.vg, paint, x, y, power * 2.4f, flash * (dark() ? 0.7f : 0.2f));
    shine(at.vg, paint, x, 26, power * 2, flash * (dark() ? 0.5f : 0.15f), 0.2f);
    const auto reach = [](float a) { return 1 - std::exp(-DRAG * a); };
    const auto drop  = [&](float a) { return 20 * (a - reach(a) / DRAG) * 1.2f; };
    const int  count = ring ? 30 : 48;
    const float fade = std::clamp(1.7f * (1 - s / LAST), 0.0f, 1.0f), behind = std::max(0.0f, s - 0.2f);
    // The tails in one stroke, the heads in a few fills
    nvgBeginPath(at.vg);
    Grains heads;
    for (int k = 0; k < count; k++) {
        float dx, dy, far = 1;
        if (ring) {
            const float a = static_cast<float>(k) / static_cast<float>(count) * TAU;
            dx = std::cos(a), dy = std::sin(a) * 0.42f + std::cos(a) * 0.24f;
        } else {
            // Even on a sphere, seen from the front: the edge is denser
            const float up = 1 - 2 * (static_cast<float>(k) + 0.5f) / static_cast<float>(count), a = static_cast<float>(k) * 2.399963f + some(i) * TAU, w = std::sqrt(1 - up * up);
            dx = std::cos(a) * w, dy = up;
            far = 0.9f + 0.16f * some(k + i);
        }
        const float x2 = x + dx * power * far * reach(s), y2 = y + dy * power * far * reach(s) + drop(s);
        nvgMoveTo(at.vg, x + dx * power * far * reach(behind), y + dy * power * far * reach(behind) + drop(behind));
        nvgLineTo(at.vg, x2, y2);
        const float twinkle = s > LAST * 0.5f ? 0.45f + 0.55f * std::pow(wave(s * 23 + k * 2.4f), 2.0f) : 1;
        heads.add(x2, y2, 1.5f, fade * twinkle);
    }
    NVGcolor color = paint.get();
    color.a = fade * 0.55f;
    nvgStrokeColor(at.vg, color);
    nvgStrokeWidth(at.vg, 1.2f);
    nvgStroke(at.vg);
    heads.draw(at.vg, s < 0.8f && dark() ? STAR : paint);
}

void draw_fireworks(const Screen& at)
{
    constexpr double VOLLEY = 7.4;
    const int now = static_cast<int>(at.t / VOLLEY);
    add_light(at.vg, true);
    for (int v = std::max(0, now - 1); v <= now; v++) {
        const int many = 4 + static_cast<int>(some(v + 77) * 2);
        for (int k = 0; k < many; k++)
            draw_shell(at, v * 9 + k, static_cast<float>(at.t - v * VOLLEY - 0.4 - k * 0.62 - some(v * 9 + k) * 0.4), k, PAINTS[static_cast<size_t>(v * 2) % std::size(PAINTS)]);
    }
    add_light(at.vg, false);
}

// The near flakes are larger, in a soft light.
void draw_snow(const Screen& at)
{
    const int   many = std::min(3, at.feast.snow) * 18;
    const float tall = at.bottom - at.top;
    Grains flakes;
    const float strong = dark() ? 0.8f : 0.95f;
    for (int i = 0; i < many; i++) {
        const float deep = std::pow(some(i + 200), 2.2f), speed = 13 + 26 * deep;
        const float y = static_cast<float>(std::fmod(some(i + 71) * tall + at.t * speed, tall));
        const float x = static_cast<float>(std::fmod(some(i + 33) * at.width + at.t * (4 + 7 * deep) + wave(at.t * 0.35 + i) * 14 + 40, at.width + 40)) - 20;
        // In from the top bar, out over the lake
        const float veil = std::clamp((y - 90) / 120, 0.0f, 1.0f) * std::clamp((tall - 70 - y) / 90, 0.0f, 1.0f);
        const float size = 0.9f + deep * 2.9f, how = veil * strong * (1 - deep * 0.35f);
        if (deep > 0.55f) shine(at.vg, SNOW, x, at.top + y, size * 4, how * 0.45f);
        flakes.add(x, at.top + y, size, how);
    }
    flakes.draw(at.vg, SNOW);
}

// Petals, leaves, confetti, turning as they come down.
struct Fall
{
    const char* name;
    unsigned    colours[3];
    float       size, wide;   // wide: how slim
    int         many;
};
constexpr Fall FALLS[] = {
    { "petal", { 0xffb7cf, 0xff8fb3, 0xfdf3f7 }, 3.4f, 0.6f, 30 },    { "rose", { 0xe2475a, 0xff8fb3, 0xffb7cf }, 3.6f, 0.62f, 24 },
    { "white", { 0xffffff, 0xffd3e0, 0xf6f0ff }, 3.1f, 0.6f, 26 },    { "green", { 0x8fce5a, 0x3f9d6b, 0xa9dc7a }, 3.8f, 0.36f, 18 },
    { "maple", { 0xf08a3c, 0xc9502f, 0xf2bd58 }, 4.2f, 0.72f, 18 },   { "marigold", { 0xf59a32, 0xf7c14f, 0xf07f2a }, 3.3f, 0.7f, 30 },
    { "osmanthus", { 0xf7c14f, 0xffdf9a, 0xf0b040 }, 1.9f, 1, 32 },   { "beans", { 0xe6bd72, 0xd8a558, 0xf0cf90 }, 2.1f, 1, 14 },
    { "confetti", { 0xf0566a, 0x3cc9ae, 0xf5c04e }, 3.2f, 0.42f, 54 }, { "clover", { 0x6cc36a, 0x3f9d6b, 0x8fdc86 }, 3.4f, 0.9f, 18 },
};

void draw_falling(const Screen& at)
{
    const Fall* fall = std::ranges::find_if(FALLS, [&](const Fall& one) { return at.feast.fall == one.name; });
    if (fall == std::end(FALLS)) return;
    const float tall = 60 - at.top;   // into the lake
    for (int colour = 0; colour < 3; colour++) {
        const unsigned rgb = fall->colours[colour];
        nvgFillColor(at.vg, nvgRGBA(static_cast<unsigned char>(rgb >> 16), static_cast<unsigned char>(rgb >> 8), static_cast<unsigned char>(rgb), 215));
        for (int i = colour; i < fall->many; i += 3) {
            const float  a = some(i + 40), b = some(i + 90);
            const double s = at.t + a * 90;
            const float  y = static_cast<float>(std::fmod(b * tall + s * (15 + 16 * a), tall));
            if (y < 100 || y > tall - 6) continue;
            const float x = static_cast<float>(std::fmod(a * 9973 + s * 7 + wave(s * 0.7 + b * 6) * 20, at.width));
            // It turns: seen flat, then by its edge
            const float turn = static_cast<float>(std::fmod(s * (0.6 + b), 6.283185)), c = std::cos(turn), sn = std::sin(turn);
            const float rx = fall->size * (0.8f + 0.5f * b), ry = rx * fall->wide * (0.35f + 0.65f * std::abs(wave(s * 1.7 + a * 5)));
            nvgBeginPath(at.vg);
            constexpr int SIDES = 8;
            for (int k = 0; k < SIDES; k++) {
                const float angle = static_cast<float>(k) * TAU / SIDES, px = std::cos(angle) * rx, py = std::sin(angle) * ry;
                const float fx = x + px * c - py * sn, fy = at.top + y + px * sn + py * c;
                k ? nvgLineTo(at.vg, fx, fy) : nvgMoveTo(at.vg, fx, fy);
            }
            nvgClosePath(at.vg);
            nvgFill(at.vg);
        }
    }
}

// Wings that beat: bats at Halloween, butterflies for the Day of the Dead.
void draw_wings(const Screen& at, bool bats)
{
    nvgBeginPath(at.vg);
    for (int i = 0; i < (bats ? 6 : 9); i++) {
        const float  a = some(i + 7), b = some(i + 19), size = (bats ? 9 : 5) * (0.8f + 0.6f * b);
        const double s = at.t * (bats ? 26 + 16 * a : 9 + 8 * a) + a * 1900;
        const float  x = at.width - static_cast<float>(std::fmod(s, at.width * 0.55)), y = at.height((bats ? 170 : 260) + 120 * b) + wave(at.t * 0.9 + a * 9) * 14;
        const float  beat = wave(at.t * 9 + a * 20) * size * 0.55f;
        for (const float side : { -1.0f, 1.0f }) {
            if (!bats) {
                // Two round wings a side, that close as they beat
                const float open = size * (0.35f + 0.65f * std::abs(wave(at.t * 6 + a * 20)));
                nvgEllipse(at.vg, x + side * open * 0.55f, y - size * 0.3f, open * 0.55f, size * 0.55f);
                nvgEllipse(at.vg, x + side * open * 0.42f, y + size * 0.42f, open * 0.4f, size * 0.38f);
                continue;
            }
            nvgMoveTo(at.vg, x, y - size * 0.12f);
            nvgQuadTo(at.vg, x + side * size * 0.6f, y - size * 0.5f - beat, x + side * size * 1.5f, y - beat);
            nvgQuadTo(at.vg, x + side * size * 1.05f, y + size * 0.05f - beat * 0.6f, x + side * size * 0.85f, y + size * 0.42f - beat * 0.4f);
            nvgQuadTo(at.vg, x + side * size * 0.4f, y + size * 0.1f, x, y + size * 0.42f);
            nvgClosePath(at.vg);
        }
    }
    nvgFillColor(at.vg, bats ? dark() ? nvgRGB(0x05, 0x0b, 0x18) : nvgRGB(0x22, 0x37, 0x5f) : nvgRGB(0xf5, 0x9a, 0x32));
    nvgFill(at.vg);
}

// Paper lanterns let go into the sky.
void draw_rising(const Screen& at)
{
    for (int i = 0; i < 11; i++) {
        const float a = some(i + 60), b = some(i + 81), high = -at.height(150);
        const float f = static_cast<float>(std::fmod(a + at.t * (0.012 + 0.01 * b), 1.0)), size = (7 - 3.5f * f) * (0.8f + 0.5f * b);
        const float x = at.width * (0.48f + 0.5f * b) + 40 * f + wave(at.t * 0.5 + a * 9) * 6, y = -10 - high * f;
        const float alpha = std::clamp(f * 9, 0.0f, 1.0f) * std::clamp((1 - f) * 4, 0.0f, 1.0f);
        add_light(at.vg, true);
        shine(at.vg, WARM, x, y, size * 4.4f, alpha * 0.5f);
        add_light(at.vg, false);
        nvgBeginPath(at.vg);
        nvgMoveTo(at.vg, x - size * 0.5f, y + size * 0.8f);
        nvgLineTo(at.vg, x - size * 0.72f, y - size * 0.6f);
        nvgQuadTo(at.vg, x, y - size * 1.25f, x + size * 0.72f, y - size * 0.6f);
        nvgLineTo(at.vg, x + size * 0.5f, y + size * 0.8f);
        nvgClosePath(at.vg);
        nvgFillPaint(at.vg, nvgLinearGradient(at.vg, x, y - size, x, y + size, nvgRGBAf(0.88f, 0.45f, 0.20f, alpha), nvgRGBAf(1, 0.87f, 0.62f, alpha)));
        nvgFill(at.vg);
    }
}

void draw_rainbow(const Screen& at)
{
    constexpr unsigned BANDS[] = { 0xf0566a, 0xf59a32, 0xf7d65a, 0x5ac98a, 0x5a9cf0, 0x9a78ea };
    const float x = at.width - 400;
    float radius = 290;
    for (const unsigned rgb : BANDS) {
        nvgBeginPath(at.vg);
        nvgArc(at.vg, x, 40, radius, TAU / 2, TAU, NVG_CW);
        const auto tone = [rgb](unsigned char a) { return nvgRGBA(static_cast<unsigned char>(rgb >> 16), static_cast<unsigned char>(rgb >> 8), static_cast<unsigned char>(rgb), a); };
        nvgStrokePaint(at.vg, nvgLinearGradient(at.vg, 0, -210, 0, -6, tone(dark() ? 74 : 104), tone(0)));
        nvgStrokeWidth(at.vg, 7.5f);
        nvgStroke(at.vg);
        radius -= 7;
    }
}

// The Milky Way, over the night only.
void draw_milky_way(const Screen& at)
{
    add_light(at.vg, true);
    Grains stars;
    for (int i = 0; i < 90; i++) {
        const float f = some(i + 11), off = (some(i + 23) + some(i + 37) - 1) * 62;
        const float x = at.width * (0.55f + 0.42f * f) + off * 0.5f, y = at.height(330 - 190 * f) + off;
        if (i < 9) shine(at.vg, MIST, x, y, 90, 0.2f, 0.7f);
        stars.add(x, y, 0.6f + 0.9f * some(i + 51), 0.45f + 0.5f * wave(at.t * (0.6 + some(i)) + i));
    }
    stars.draw(at.vg, SNOW);
    add_light(at.vg, false);
}

void draw_fire(NVGcontext* vg, double t)
{
    // On the logs of the fair, in its drawing
    constexpr float X = 98, Y = -10;
    add_light(vg, true);
    shine(vg, FIRE, X, Y - 18, 92 + 5 * wave(t * 7), 0.62f + 0.08f * wave(t * 11));
    add_light(vg, false);
    constexpr unsigned TONES[] = { 0xe8622c, 0xf59a32, 0xffe08a };
    for (int i = 0; i < 3; i++) {
        const float size = 1 - 0.28f * static_cast<float>(i), lean = wave(t * (3.1 + i) + i * 2) * 4, high = (40 + 5 * wave(t * (6.3 + i * 1.7))) * size, w = 13 * size;
        nvgBeginPath(vg);
        nvgMoveTo(vg, X, Y);
        nvgBezierTo(vg, X - w * 1.7f, Y - 2, X - w * 0.9f, Y - high * 0.55f, X + lean, Y - high);
        nvgBezierTo(vg, X + w * 0.7f, Y - high * 0.6f, X + w * 1.8f, Y - 2, X, Y);
        nvgFillColor(vg, nvgRGB(static_cast<unsigned char>(TONES[i] >> 16), static_cast<unsigned char>(TONES[i] >> 8), static_cast<unsigned char>(TONES[i])));
        nvgFill(vg);
    }
}

// The hands of the boat's clock, at the console's time.
void draw_hands(NVGcontext* vg)
{
    const float minutes = static_cast<float>(today.minutes), hours = static_cast<float>(today.hour % 12) + minutes / 60;
    const auto hand = [vg](float turn, float from, float to, float wide) {
        const float x = std::sin(turn), y = -std::cos(turn);
        nvgBeginPath(vg);
        nvgMoveTo(vg, CLOCK_X + x * from, CLOCK_Y + y * from);
        nvgLineTo(vg, CLOCK_X + x * to, CLOCK_Y + y * to);
        nvgStrokeWidth(vg, wide);
        nvgStrokeColor(vg, nvgRGB(0x14, 0x20, 0x38));
        nvgStroke(vg);
    };
    nvgLineCap(vg, NVG_ROUND);
    hand(hours * TAU / 12, 0, 13, 3);
    hand(minutes * TAU / 60, 0, 20, 2.2f);
}

// What stands on the shore, and the same in the water under it.
void draw_on_shore(const Screen& at, float x, float size, float mirror)
{
    if (!pictures.sprites[SHORE].image) return;
    nvgSave(at.vg);
    nvgTranslate(at.vg, x, 2);
    nvgScale(at.vg, size, size);
    if (at.feast.town) {
        // The light of all its windows, on the mountains
        add_light(at.vg, true);
        shine(at.vg, GOLD, 98, -14, 190, dark() ? 0.55f : 0.3f, 0.62f);
        add_light(at.vg, false);
    }
    sprite(at.vg, SHORE, SHORE_FRAME);
    if (at.feast.fire) draw_fire(at.vg, at.t);
    nvgTranslate(at.vg, 0, 5);
    nvgScale(at.vg, 1, -0.5f);
    sprite(at.vg, SHORE, SHORE_FRAME, mirror);
    nvgRestore(at.vg);
}

void draw_boat(const Screen& at, float x, float mirror)
{
    if (!pictures.sprites[BOAT].image) return;
    nvgSave(at.vg);
    nvgTranslate(at.vg, x, WATERLINE);
    nvgScale(at.vg, UNIT, UNIT);
    nvgSave(at.vg);
    nvgTranslate(at.vg, 0, 8);
    nvgScale(at.vg, 1, -0.5f);
    sprite(at.vg, BOAT, BOAT_FRAME, mirror);
    nvgRestore(at.vg);
    nvgTranslate(at.vg, 0, wave(at.t * 0.9) * 0.9f);
    nvgRotate(at.vg, wave(at.t * 0.7 + 1) * 0.012f);
    sprite(at.vg, BOAT, BOAT_FRAME);
    if (at.feast.boat == "clock") draw_hands(at.vg);
    nvgRestore(at.vg);
}

// The day by the console's clock, once a minute.
void read_day()
{
    const std::time_t clock  = std::time(nullptr);
    const long        minute = static_cast<long>(clock / 60);
    // The language of the app's texts: chosen in Preferences, or the console's
    std::string language = kit_settings::get().look.language;
    if (language.empty() || language == "system") language = aurore::Application::getLocale();
    if (today.read && minute == today.minute && language == today.language) return;
    today.minute   = minute;
    today.language = language;
    std::tm local{};
    if (!localtime_r(&clock, &local)) return;
    today.hour    = local.tm_hour;
    today.minutes = local.tm_min;
    feasts::Feast found = feasts::feast(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, language);
    if (!today.read || found != today.feast)
        klog::info("horizon", "feast: {}", !found.any() ? "none today" : "the landscape wears it (boat '" + found.boat + "', shore '" + (found.town ? "town" : found.shore) + "', sky '" + found.sky + "')");
    today.feast = std::move(found);
    today.read  = true;
}

void on_run_loop()
{
    const aurore::Time now_us = aurore::getCPUTimeUsec(), since = now_us - std::exchange(before, now_us);
    // Outside a frame: a texture may be freed here
    follow();
    // Only while a landscape of a feast is on the screen
    if (!drawn || now_us - drawn > SECOND || !may_move()) return;
    seconds += static_cast<double>(std::min(since, SECOND / 10)) / SECOND;
    if (now_us - asked < (in_flight ? QUICK : SLOW)) return;
    asked = now_us;
    aurore::Application::requestRedraw();
}
}   // namespace

void install()
{
    aurore::Application::getRunLoopEvent()->subscribe(on_run_loop);
}

bool in_place()
{
    return cadran::horizon::wanted();
}

const feasts::Feast* now()
{
    if (!in_place() || !ui::festive_on()) return nullptr;
    read_day();
    return today.feast.any() ? &today.feast : nullptr;
}

void draw(NVGcontext* vg, const Place& place)
{
    const feasts::Feast* feast = now();
    if (!feast) return;
    drawn     = aurore::getCPUTimeUsec();
    in_flight = false;
    const float px = aurore::dp(1);
    Screen at{ vg, *feast, place.kind, moment(), place.width / px, -place.shore / px, (place.height - place.shore) / px };
    const bool night = dark(), house = place.kind == Place::Kind::HOUSE, middle = place.kind == Place::Kind::MIDDLE;
    const float mirror = night ? 0.24f : 0.15f;

    nvgSave(vg);
    nvgIntersectScissor(vg, place.x, place.y, place.width, place.height);
    nvgTranslate(vg, place.x, place.y + place.shore);
    nvgScale(vg, px, px);
    nvgGlobalAlpha(vg, place.alpha);
    if (house) {
        if (feast->bow) draw_rainbow(at);
        if (night && !feast->stars.empty()) draw_milky_way(at);
        if (night && !feast->moon.empty()) draw_moon(at);
        if (feast->guide) draw_guide(at);
    }
    if (place.kind != Place::Kind::FIGURES && feast->fireworks) draw_fireworks(at);
    if (house && (feast->rise || feast->dragon)) draw_rising(at);
    if (house && feast->bats) draw_wings(at, true);
    if (house && !feast->sky.empty()) draw_flyer(at);
    if (house || middle) {
        draw_on_shore(at, SHORE_X, UNIT, mirror);
        draw_boat(at, middle ? at.width - (1280 - BOAT_FAR_X) : BOAT_X, mirror);
        if (feast->mist)
            for (int i = 0; i < 5; i++)
                shine(vg, MIST, static_cast<float>(std::fmod(some(i + 3) * at.width + at.t * (5 + 3 * some(i)), at.width + 400)) - 200, -4 - 12 * some(i + 8), 210, night ? 0.3f : 0.5f, 0.13f);
        if (feast->flies) {
            add_light(vg, true);
            for (int i = 0; i < 12; i++)
                shine(vg, LEAF, at.width * some(i + 30) + wave(at.t * 0.4 + i) * 22, -14 - 58 * some(i + 44) + wave(at.t * 0.6 + i * 2) * 9, 7, 0.9f * std::pow(std::max(0.0f, wave(at.t * (0.7 + 0.5 * some(i)) + i * 1.7)), 2.0f));
            add_light(vg, false);
        }
        if (feast->wings) draw_wings(at, false);
    }
    if (place.kind == Place::Kind::PICTURE) {
        // No house here: the great tree stands at the end of the shore by itself
        // (smaller where the shore comes low: a screen lays more over such a picture)
        const bool tree = draw_tree(vg, at.width - 132, -at.top > 470 ? 0.42f : 0.86f, false);
        draw_on_shore(at, at.width - (tree ? 330 : 210), 0.8f, 0);
    }
    if (!feast->fall.empty()) draw_falling(at);
    if (feast->snow) draw_snow(at);
    nvgRestore(vg);
}

bool draw_tree(NVGcontext* vg, float x, float size, bool below)
{
    const feasts::Feast* feast = now();
    if (!drawn) drawn = 1;   // its picture is wanted, though no landscape may be on the screen
    if (!feast || !feast->great || !pictures.sprites[TREE].image) return false;
    nvgSave(vg);
    nvgTranslate(vg, x, 0);
    nvgScale(vg, size, size);
    sprite(vg, TREE, TREE_FRAME);
    if (!below) {
        const double t = moment();
        const float swell = 1 + 0.07f * wave(t * 0.9);
        add_light(vg, true);
        star(vg, 0, TREE_STAR, 24 * swell, 58 * swell, 40 * swell, 0.9f);
        // A few of its lights, brighter in turn
        for (int i = 0; i < 5; i++) {
            const float f = 0.16f + 0.8f * static_cast<float>(i) / 5, y = TREE_STAR * (1 - f);
            shine(vg, i % 3 == 0 ? PAINTS[static_cast<size_t>(i) % 2] : WARM, (some(i + 13) - 0.5f) * 62 * f, y, 13, 0.45f + 0.45f * wave(t * (0.55 + 0.7 * some(i)) + i * 2));
        }
        add_light(vg, false);
    }
    nvgRestore(vg);
    return true;
}

}   // namespace horizon_feast

#endif   // Aurore's horizon
