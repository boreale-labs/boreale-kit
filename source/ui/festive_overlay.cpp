// festive_overlay — see festive_overlay.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/festive_overlay.hpp"

#include <aurore.hpp>
#include <aurore/cadran/ui/hooks.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <ctime>
#include <utility>
#include <vector>

#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "util/paths.hpp"
#include "ui/ui.hpp"
#include "util/festive.hpp"
#include "util/look_extra.hpp"
#include "util/klog.hpp"
#if __has_include(<aurore/cadran/ui/horizon.hpp>)
#include "view/horizon_feast.hpp"
#endif

namespace
{

// The look Horizon wears the feasts in its landscape: nothing over the screens then, nor under
bool of_the_landscape()
{
#if __has_include(<aurore/cadran/ui/horizon.hpp>)
    return horizon_feast::in_place();
#else
    return false;
#endif
}

constexpr aurore::Time SECOND   = 1000000;
constexpr aurore::Time PERIOD   = SECOND / 15;      // the lights move 15 times a second (30 asked a redraw of the whole screen, decor included, every other frame at 60)
constexpr aurore::Time IDLE     = 25 * SECOND;      // then they rest, lit, until the next input
constexpr int GREETING_FRAMES   = 240;              // a few seconds in, after the start-up screens
constexpr float GARLAND_SWAG    = 160.0f;
constexpr float GARLAND_SAG     = 12.0f;
constexpr float GARLAND_GAP     = 40.0f;
constexpr float FIR_STEP        = 21.0f;
constexpr float ROAD            = 3.0f;            // the road along the bottom edge
constexpr float LAMP_HEIGHT     = 26.0f;
constexpr float VILLAGE         = 1.2f;             // the houses, 20 % larger than their heights say
constexpr float BIG_TREE        = 44.0f;            // the big tree's height

constexpr float SLEIGH_SCALE    = 1.3f;             // the drawing is made at 1, the screen shows it 30 % larger
constexpr float SLEIGH_SPAN     = 240.0f;           // the extra width the sleigh crosses to enter and leave
constexpr float SLEIGH_LIFT     = 96.0f;            // its runners fly this far above the bottom edge: over the hint bar (about 73 high on 720), not across its buttons

const NVGcolor BULBS[] = { nvgRGB(224, 56, 79), nvgRGB(242, 201, 76), nvgRGB(63, 174, 106), nvgRGB(120, 190, 240) };

bool installed      = false;
bool greeted        = false;     // asked this run (the marker file says the day)
int frames_since    = 0;
aurore::Time asked  = 0;     // when the last redraw was asked for

// What the decor's drawing cost in CPU time since it was last logged (Debug, every 10 s of drawing)
aurore::Time cost_us = 0;
int cost_frames      = 0;

// The day, read once a minute (a console wakes up on another day)
bool gift_day = false;   // 24 and 25 December, read with the day
int hour_now   = 12;      // the console's hour, read with the day (lit windows)

festive::Season today()
{
    static std::time_t minute = -1;
    static festive::Season on = festive::Season::NONE;
    const std::time_t now     = std::time(nullptr);
    if (now / 60 != minute)
    {
        minute = now / 60;
        std::tm local{};
        if (localtime_r(&now, &local))
        {
            on       = festive::season(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
            gift_day = festive::is_gift_day(local.tm_mon + 1, local.tm_mday);
            hour_now = local.tm_hour;
        }
    }
    return on;
}

// The bottom edge as the last frame left it: the hints over it and where the
// big tree goes (festive::ground_for)
festive::Ground edge;

// The ground the frieze is being painted on, by the thread that paints it
// (the drawing code reads it through ground_now(); the live parts read `edge`)
thread_local const festive::Ground* painting = nullptr;

const festive::Ground& ground_now()
{
    return painting ? *painting : edge;
}

NVGcolor faded(NVGcolor color, float alpha)
{
    color.a *= alpha;
    return color;
}

NVGcolor lighter(NVGcolor color, float amount)
{
    return nvgRGBAf(color.r + (1.0f - color.r) * amount, color.g + (1.0f - color.g) * amount, color.b + (1.0f - color.b) * amount, color.a);
}

// Counts the CPU time of a draw into cost_us (the frame once, from the overlay)
struct DrawCost
{
    aurore::Time from = aurore::getCPUTimeUsec();
    bool frame;
    explicit DrawCost(bool counts_frame) : frame(counts_frame) {}
    ~DrawCost()
    {
        cost_us += aurore::getCPUTimeUsec() - from;
        if (frame)
            cost_frames++;
    }
};

// A software canvas for the frieze along the bottom edge: it answers the few
// nvg* calls the frieze's drawing makes (paths of lines, rectangles, circles
// and ellipses, filled in one colour), so the same code can paint it once
// into a bitmap. The bitmap is then one draw call a frame, where the paths
// were more than a thousand. Every subpath counts as solid (as nanovg makes
// them), a fill is their union, edges are anti-aliased by coverage.
struct Raster
{
    static constexpr int SUB = 4;                    // sub-scanlines a pixel row
    float scale = 2.0f;                              // pixels a layout unit
    float left = 0.0f, top = 0.0f;                   // the layout point of the pixel (0, 0)
    int w = 0, h = 0;
    std::vector<float> rgba;                         // premultiplied
    std::vector<float> cover;                        // one row's coverage
    std::vector<std::vector<std::pair<float, int>>> crossings;   // a sub-scanline's edge crossings (x, winding)
    std::vector<std::pair<float, float>> poly;       // the subpath being drawn
    struct Edge
    {
        float x0, y0, x1, y1;
        int dir;
    };
    std::vector<Edge> edges;
    NVGcolor color = nvgRGBA(0, 0, 0, 0);

    void init(float left_, float top_, float width, float height, float scale_)
    {
        scale = scale_;
        left  = left_;
        top   = top_;
        w     = (int)std::ceil(width * scale);
        h     = (int)std::ceil(height * scale);
        rgba.assign((size_t)w * h * 4, 0.0f);
        cover.assign((size_t)w, 0.0f);
        crossings.assign((size_t)h * SUB, {});
    }

    void finish_subpath()
    {
        const size_t n = poly.size();
        if (n >= 3)
        {
            double area = 0.0;
            for (size_t i = 0; i < n; i++)
            {
                const auto& a = poly[i];
                const auto& b = poly[(i + 1) % n];
                area += (double)a.first * b.second - (double)b.first * a.second;
            }
            // A solid subpath whichever way it was drawn: the edges' direction is the winding
            const int flip = area < 0.0 ? -1 : 1;
            for (size_t i = 0; i < n; i++)
            {
                const auto& a = poly[i];
                const auto& b = poly[(i + 1) % n];
                if (a.second == b.second)
                    continue;
                const int dir = (b.second > a.second ? 1 : -1) * flip;
                edges.push_back(a.second < b.second ? Edge{ a.first, a.second, b.first, b.second, dir } : Edge{ b.first, b.second, a.first, a.second, dir });
            }
        }
        poly.clear();
    }

    void begin()
    {
        poly.clear();
        edges.clear();
    }
    void move(float x, float y)
    {
        finish_subpath();
        poly.push_back({ (x - left) * scale, (y - top) * scale });
    }
    void line(float x, float y)
    {
        poly.push_back({ (x - left) * scale, (y - top) * scale });
    }
    void rect(float x, float y, float rw, float rh)
    {
        move(x, y);
        line(x, y + rh);
        line(x + rw, y + rh);
        line(x + rw, y);
        finish_subpath();
    }
    void ellipse(float cx, float cy, float rx, float ry)
    {
        const float biggest = std::max(rx, ry);
        const int n         = biggest < 1.5f ? 10 : (biggest < 5.0f ? 16 : (biggest < 12.0f ? 24 : 36));
        move(cx + rx, cy);
        for (int i = 1; i < n; i++)
        {
            const float a = 6.2831853f * (float)i / (float)n;
            line(cx + rx * std::cos(a), cy + ry * std::sin(a));
        }
        finish_subpath();
    }

    // One pixel of colour (premultiplied: straight rgb, alpha) over the others
    void blend(int x, int y, float r, float g, float b, float a)
    {
        float* px     = &rgba[((size_t)y * w + (size_t)x) * 4];
        const float k = 1.0f - a;
        px[0]         = r * a + px[0] * k;
        px[1]         = g * a + px[1] * k;
        px[2]         = b * a + px[2] * k;
        px[3]         = a + px[3] * k;
    }

    // nanovg's radial gradient over a circle: the colour up to the distance r0,
    // then to nothing at r1, in a line
    void glow(float cx, float cy, float r0, float r1, const NVGcolor& c)
    {
        const float px = (cx - left) * scale, py = (cy - top) * scale;
        const int x0 = std::max(0, (int)std::floor(px - r1 * scale)), x1 = std::min(w - 1, (int)std::ceil(px + r1 * scale));
        const int y0 = std::max(0, (int)std::floor(py - r1 * scale)), y1 = std::min(h - 1, (int)std::ceil(py + r1 * scale));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
            {
                const float dist = std::hypot((float)x + 0.5f - px, (float)y + 0.5f - py) / scale;
                const float t    = std::min(std::max((dist - r0) / (r1 - r0), 0.0f), 1.0f);
                const float a    = c.a * (1.0f - t);
                if (a > 0.0f)
                    blend(x, y, c.r, c.g, c.b, a);
            }
    }

    // The outline of some circles (a stroke of `width`, one colour), by the
    // distance to the circle: a pixel's coverage is the highest of the circles'
    void rings(const std::vector<std::array<float, 3>>& circles, float width, const NVGcolor& c)
    {
        if (circles.empty())
            return;
        float lo_x = 1e9f, hi_x = -1e9f, lo_y = 1e9f, hi_y = -1e9f;
        for (const auto& k : circles)
        {
            lo_x = std::min(lo_x, k[0] - k[2] - width);
            hi_x = std::max(hi_x, k[0] + k[2] + width);
            lo_y = std::min(lo_y, k[1] - k[2] - width);
            hi_y = std::max(hi_y, k[1] + k[2] + width);
        }
        const int x0 = std::max(0, (int)std::floor((lo_x - left) * scale)), x1 = std::min(w - 1, (int)std::ceil((hi_x - left) * scale));
        const int y0 = std::max(0, (int)std::floor((lo_y - top) * scale)), y1 = std::min(h - 1, (int)std::ceil((hi_y - top) * scale));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
            {
                const float lx = left + ((float)x + 0.5f) / scale, ly = top + ((float)y + 0.5f) / scale;
                float best     = 0.0f;
                for (const auto& k : circles)
                {
                    const float d = std::fabs(std::hypot(lx - k[0], ly - k[1]) - k[2]);
                    best          = std::max(best, std::min(std::max((0.5f * width - d) * scale + 0.5f, 0.0f), 1.0f));
                }
                if (best > 0.0f)
                    blend(x, y, c.r, c.g, c.b, best * c.a);
            }
    }

    int lo = 0, hi = 0;                              // the columns the fill has touched (cover to read and clear)

    void add_span(float xa, float xb)
    {
        xa = std::max(xa, 0.0f);
        xb = std::min(xb, (float)w);
        if (xb <= xa)
            return;
        lo = std::min(lo, (int)xa);
        hi = std::max(hi, std::min((int)xb, w - 1));
        const int ia = (int)xa;
        const int ib = std::min((int)xb, w - 1);
        const float k = 1.0f / (float)SUB;
        if (ia == ib)
        {
            cover[ia] += (xb - xa) * k;
            return;
        }
        cover[ia] += ((float)(ia + 1) - xa) * k;
        for (int x = ia + 1; x < ib; x++)
            cover[x] += k;
        cover[ib] += (xb - (float)ib) * k;
    }

    void fill()
    {
        finish_subpath();
        if (edges.empty())
            return;
        for (auto& row : crossings)
            row.clear();
        for (const Edge& e : edges)
        {
            // The sub-scanlines whose centre is in [y0, y1)
            const int ja = std::max(0, (int)std::ceil(e.y0 * SUB - 0.5f));
            const int jb = std::min(h * SUB - 1, (int)std::ceil(e.y1 * SUB - 0.5f) - 1);
            for (int j = ja; j <= jb; j++)
            {
                const float y = ((float)j + 0.5f) / (float)SUB;
                crossings[(size_t)j].push_back({ e.x0 + (e.x1 - e.x0) * (y - e.y0) / (e.y1 - e.y0), e.dir });
            }
        }
        if (color.a <= 0.0f)
            return;
        for (int row = 0; row < h; row++)
        {
            bool any = false;
            lo       = w;
            hi       = -1;
            for (int sub = 0; sub < SUB; sub++)
            {
                auto& cr = crossings[(size_t)row * SUB + sub];
                if (cr.empty())
                    continue;
                std::sort(cr.begin(), cr.end());
                int wind = 0;
                for (size_t i = 0; i + 1 < cr.size(); i++)
                {
                    wind += cr[i].second;
                    if (wind != 0)
                    {
                        add_span(cr[i].first, cr[i + 1].first);
                        any = true;
                    }
                }
            }
            if (!any)
                continue;
            float* px = &rgba[((size_t)row * w + (size_t)lo) * 4];
            for (int x = lo; x <= hi; x++, px += 4)
            {
                const float c = cover[x];
                if (c <= 0.0f)
                    continue;
                cover[x]      = 0.0f;
                const float a = std::min(c, 1.0f) * color.a;
                const float k = 1.0f - a;
                px[0]         = color.r * a + px[0] * k;
                px[1]         = color.g * a + px[1] * k;
                px[2]         = color.b * a + px[2] * k;
                px[3]         = a + px[3] * k;
            }
        }
    }
};

// The nvg* calls of the frieze's drawing, answered by the Raster
void nvgBeginPath(Raster* r) { r->begin(); }
void nvgMoveTo(Raster* r, float x, float y) { r->move(x, y); }
void nvgLineTo(Raster* r, float x, float y) { r->line(x, y); }
void nvgClosePath(Raster* r) { r->finish_subpath(); }
void nvgRect(Raster* r, float x, float y, float w, float h) { r->rect(x, y, w, h); }
void nvgCircle(Raster* r, float x, float y, float rad) { r->ellipse(x, y, rad, rad); }
void nvgEllipse(Raster* r, float x, float y, float rx, float ry) { r->ellipse(x, y, rx, ry); }
void nvgFillColor(Raster* r, NVGcolor c) { r->color = c; }
void nvgFill(Raster* r) { r->fill(); }

float cord_y(float x)
{
    return 2.0f + GARLAND_SAG * std::sin(3.14159265f * (std::fmod(x, GARLAND_SWAG) / GARLAND_SWAG));
}

// The garland. Its cord and sockets never move, the glow and the bulb of each
// light only change in strength, so they are painted once into three bitmaps
// and drawn as one rectangle each (the cord and the sockets, then the glows,
// then the bulbs) where the lights were three shapes a bulb. The lights are in
// five phases (festive::bulb_light follows the index modulo 5): a bitmap holds
// a row for each, painted at full strength, and a phase is drawn with its own
// strength as the paint's alpha. The glow's strength is the alpha as it was;
// the bulb's alpha too, its colour is the full-strength one (the original
// whitens it by a quarter of its strength: a dim bulb is a little lighter in
// its hue than it was, by a shade).
constexpr int   LIGHT_PHASES    = 5;
constexpr float CORD_HEIGHT     = 20.0f;   // the cord and its sockets, from the top edge
constexpr float GLOW_ROW        = 36.0f;   // a glow row: from the top edge, the glow's radius (14) under the lowest bulb (22)
constexpr float GLOW_SCALE      = 1.0f;    // a soft gradient needs no more
constexpr float BULB_TOP        = 4.0f;    // a bulb row: the bulbs span 5 to 27
constexpr float BULB_ROW        = 24.0f;
constexpr float SPRITE_SCALE    = 2.0f;    // the cord and the bulbs, as the frieze (a 1080p screen shows them at 1.5)

struct GarlandSprites
{
    float width = 0.0f;
    bool dark   = false;
    int cord    = 0;   // the cord and the sockets, in the theme's colours
    int glows   = 0;   // LIGHT_PHASES rows
    int bulbs   = 0;   // LIGHT_PHASES rows
};
GarlandSprites garland;

unsigned char to_byte(float v)
{
    return (unsigned char)std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f);
}

// A bitmap painted off the UI thread, to be made an image by it (the images
// belong to its context)
struct Bitmap
{
    int w = 0, h = 0;
    std::vector<unsigned char> pixels;   // RGBA, premultiplied

    int upload(NVGcontext* vg) const { return nvgCreateImageRGBA(vg, w, h, NVG_IMAGE_PREMULTIPLIED, pixels.data()); }
};

void collect_pixels(const Raster& raster, std::vector<unsigned char>& pixels, size_t at)
{
    for (size_t i = 0; i < raster.rgba.size(); i++)
        pixels[at + i] = to_byte(raster.rgba[i]);
}

// Some bitmaps of the same size, one under the other
Bitmap stacked(const Raster* rows, int count)
{
    Bitmap out;
    out.w            = rows[0].w;
    out.h            = rows[0].h * count;
    const size_t one = rows[0].rgba.size();
    out.pixels.resize(one * (size_t)count);
    for (int i = 0; i < count; i++)
        collect_pixels(rows[i], out.pixels, one * (size_t)i);
    return out;
}

// The garland's bitmaps while a thread paints them
struct GarlandPainting
{
    float width = 0.0f;
    bool dark   = false;
    std::atomic<bool> done{ false };
    Bitmap cord, glows, bulbs;
};
std::shared_ptr<GarlandPainting> garland_now;   // the one being painted, if any (the UI thread's)

void forget_garland(NVGcontext* vg)
{
    for (int image : { garland.cord, garland.glows, garland.bulbs })
        if (image)
            nvgDeleteImage(vg, image);
    garland = GarlandSprites{};
}

void paint_garland(GarlandPainting& out)
{
    const float width = out.width;
    const bool dark   = out.dark;
    const aurore::Time from = aurore::getCPUTimeUsec();
    // The cord (a ribbon the stroke's width) and the sockets
    {
        Raster r;
        r.init(0.0f, 0.0f, width, CORD_HEIGHT, SPRITE_SCALE);
        r.begin();
        for (float x = 0.0f; x <= width + 4.0f; x += 4.0f)
            x == 0.0f ? r.move(x, cord_y(x) - 0.9f) : r.line(x, cord_y(x) - 0.9f);
        for (float x = std::floor((width + 4.0f) / 4.0f) * 4.0f; x >= 0.0f; x -= 4.0f)
            r.line(x, cord_y(x) + 0.9f);
        r.finish_subpath();
        r.color = dark ? nvgRGBA(86, 140, 104, 230) : nvgRGBA(24, 70, 48, 235);
        r.fill();
        r.begin();
        for (float x = GARLAND_GAP / 2; x < width; x += GARLAND_GAP)
            r.rect(x - 2.0f, cord_y(x), 4.0f, 3.5f);
        r.color = dark ? nvgRGBA(150, 170, 150, 240) : nvgRGBA(18, 40, 30, 240);
        r.fill();
        out.cord = stacked(&r, 1);
    }
    // The glows: nanovg's radial gradient from 1 to 14 (the colour at half the
    // strength, to nothing), a row for each phase
    {
        const int w    = (int)std::ceil(width * GLOW_SCALE);
        const int rowh = (int)std::ceil(GLOW_ROW * GLOW_SCALE);
        std::vector<unsigned char> pixels((size_t)w * rowh * LIGHT_PHASES * 4, 0);
        int index = 0;
        for (float x = GARLAND_GAP / 2; x < width; x += GARLAND_GAP, index++)
        {
            const NVGcolor c = BULBS[index % 4];
            const float cx = x * GLOW_SCALE, cy = (cord_y(x) + 8.0f) * GLOW_SCALE;
            const int row0 = (index % LIGHT_PHASES) * rowh;
            const int x0 = std::max(0, (int)std::floor(cx - 14.0f * GLOW_SCALE)), x1 = std::min(w - 1, (int)std::ceil(cx + 14.0f * GLOW_SCALE));
            const int y0 = std::max(0, (int)std::floor(cy - 14.0f * GLOW_SCALE)), y1 = std::min(rowh - 1, (int)std::ceil(cy + 14.0f * GLOW_SCALE));
            for (int py = y0; py <= y1; py++)
                for (int px = x0; px <= x1; px++)
                {
                    const float dist = std::hypot(((float)px + 0.5f) - cx, ((float)py + 0.5f) - cy) / GLOW_SCALE;
                    const float t    = std::min(std::max((dist - 1.0f) / 13.0f, 0.0f), 1.0f);
                    const float a    = 0.5f * (1.0f - t);
                    unsigned char* to = &pixels[((size_t)(row0 + py) * w + (size_t)px) * 4];
                    to[0] = to_byte(c.r * a);
                    to[1] = to_byte(c.g * a);
                    to[2] = to_byte(c.b * a);
                    to[3] = to_byte(a);
                }
        }
        out.glows = Bitmap{ w, rowh * LIGHT_PHASES, std::move(pixels) };
    }
    // The bulbs at full strength, a row for each phase
    {
        Raster rows[LIGHT_PHASES];
        for (int p = 0; p < LIGHT_PHASES; p++)
            rows[p].init(0.0f, BULB_TOP, width, BULB_ROW, SPRITE_SCALE);
        int index = 0;
        for (float x = GARLAND_GAP / 2; x < width; x += GARLAND_GAP, index++)
        {
            Raster& r = rows[index % LIGHT_PHASES];
            r.begin();
            r.ellipse(x, cord_y(x) + 8.0f, 3.6f, 5.0f);
            r.color = lighter(BULBS[index % 4], 0.25f);
            r.fill();
        }
        out.bulbs = stacked(rows, LIGHT_PHASES);
    }
    klog::debug("festive", "garland sprites {} wide painted in {} ms", (int)width, (long long)((aurore::getCPUTimeUsec() - from) / 1000));
}

// The garland for this width and theme: kept, or painted on a thread of its
// own (tens of milliseconds on a console) while the last one stays on
void prepare_garland(NVGcontext* vg, float width, bool dark)
{
    if (garland_now && garland_now->done)
    {
        const std::shared_ptr<GarlandPainting> job = garland_now;
        garland_now.reset();
        forget_garland(vg);
        garland.width = job->width;
        garland.dark  = job->dark;
        garland.cord  = job->cord.upload(vg);
        garland.glows = job->glows.upload(vg);
        garland.bulbs = job->bulbs.upload(vg);
    }
    if (garland_now || (garland.cord != 0 && garland.width == width && garland.dark == dark))
        return;
    auto job    = std::make_shared<GarlandPainting>();
    job->width  = width;
    job->dark   = dark;
    garland_now = job;
    ui::in_background("festive garland", [job]()
    {
        paint_garland(*job);
        job->done = true;
    });
}

// One row of a bitmap of LIGHT_PHASES rows, as a rectangle at the top edge
void draw_row(NVGcontext* vg, int image, float width, float top, float row_height, float row_top, int row, float alpha)
{
    nvgBeginPath(vg);
    nvgRect(vg, 0.0f, top, width, row_height);
    nvgFillPaint(vg, nvgImagePattern(vg, 0.0f, row_top - (float)row * row_height, width, row_height * (float)LIGHT_PHASES, 0.0f, image, alpha));
    nvgFill(vg);
}

void draw_garland(NVGcontext* vg, float width, double seconds, bool chase, bool dark)
{
    prepare_garland(vg, width, dark);
    if (garland.cord == 0)
        return;
    nvgBeginPath(vg);
    nvgRect(vg, 0.0f, 0.0f, width, CORD_HEIGHT);
    nvgFillPaint(vg, nvgImagePattern(vg, 0.0f, 0.0f, width, CORD_HEIGHT, 0.0f, garland.cord, 1.0f));
    nvgFill(vg);
    // The five phases' strength, as festive::bulb_light gives it for the index of their first light
    for (int p = 0; p < LIGHT_PHASES; p++)
    {
        const float lit = festive::bulb_light(p, seconds, chase);
        draw_row(vg, garland.glows, width, 0.0f, GLOW_ROW, 0.0f, p, lit);
    }
    for (int p = 0; p < LIGHT_PHASES; p++)
    {
        const float lit = festive::bulb_light(p, seconds, chase);
        draw_row(vg, garland.bulbs, width, BULB_TOP, BULB_ROW, BULB_TOP, p, 0.45f + 0.55f * lit);
    }
}

// The x of what stands at place `index` along the bottom edge: the steps of
// FIR_STEP from `x`, each a little shifted
float place_x(float x, int index)
{
    return x + 5.0f * (festive::fir_height(index + 1000) - 15.0f) / 10.0f;
}

// The far row behind the firs: a low snowy ridge with small firs on it, pale
// (one path, one fill), so that the bottom edge has some depth
template <class V>
void paint_back_row(V* vg, float width, float height, bool dark)
{
    const float ground = height - ROAD;
    const auto ridge   = [ground](float x) { return ground - 7.0f - 3.0f * std::sin(x / 97.0f) - 2.0f * std::sin(x / 41.0f + 1.3f); };
    // The small firs are teeth of the ridge's outline, not paths of their own
    // (a path is two or more draw calls, the outline one)
    nvgBeginPath(vg);
    nvgMoveTo(vg, 0.0f, ground);
    float next_tree = 6.0f;
    int index       = 0;
    for (float x = 0.0f; x <= width + 8.0f; x += 8.0f)
    {
        while (next_tree < x + 8.0f && next_tree < width)
        {
            const float tall = 5.0f + 0.4f * (festive::fir_height(index + 2000) - 15.0f);   // 5 to 9
            const float base = ridge(next_tree) + 1.0f;
            nvgLineTo(vg, next_tree - 4.0f, base);
            nvgLineTo(vg, next_tree, base - tall);
            nvgLineTo(vg, next_tree + 4.0f, base);
            next_tree += 13.0f;
            index++;
        }
        nvgLineTo(vg, x, ridge(x));
    }
    nvgLineTo(vg, width + 8.0f, ground);
    nvgClosePath(vg);
    nvgFillColor(vg, dark ? nvgRGBA(36, 60, 76, 215) : nvgRGBA(160, 186, 182, 215));
    nvgFill(vg);
}

template <class V>
void paint_firs(V* vg, float width, float height, bool dark)
{
    const float ground = height - ROAD;   // the road runs along the bottom edge
    const NVGcolor shades[2] = { dark ? nvgRGBA(21, 74, 48, 235) : nvgRGBA(29, 107, 69, 235), dark ? nvgRGBA(33, 100, 64, 235) : nvgRGBA(47, 130, 86, 235) };
    for (int pass = 0; pass < 2; pass++)
    {
        nvgBeginPath(vg);
        int index = 0;
        for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
        {
            const float cx = place_x(x, index);
            if (index % 2 != pass || festive::skyline_at(index, cx, ground_now()) != festive::Skyline::FIR)
                continue;
            // The three tiers are one outline: the tiers stand a pixel or so
            // apart, so the notch between two is a flat step, and the trunk is
            // hidden by the lowest tier (one subpath a fir, not four)
            const float tall = festive::fir_height(index);
            float top[3], base[3], spread[3];
            for (int tier = 0; tier < 3; tier++)
            {
                top[tier]    = ground - tall * (1.0f - 0.28f * tier) + tier * 3.0f;
                base[tier]   = ground - tall * (0.62f - 0.30f * tier) + tier * 3.0f;
                spread[tier] = 5.0f + 3.0f * (tier + 1);
            }
            nvgMoveTo(vg, cx, top[0]);
            for (int tier = 0; tier < 3; tier++)
            {
                nvgLineTo(vg, cx + spread[tier], base[tier]);
                if (tier < 2)
                    nvgLineTo(vg, cx, top[tier + 1]);
            }
            nvgLineTo(vg, cx - spread[2], base[2]);
            for (int tier = 1; tier >= 0; tier--)
            {
                nvgLineTo(vg, cx, top[tier + 1]);
                nvgLineTo(vg, cx - spread[tier], base[tier]);
            }
            nvgClosePath(vg);
        }
        nvgFillColor(vg, shades[pass]);
        nvgFill(vg);
    }
    // Snow on the firs: a white cap on the upper part of each tier (one path)
    nvgBeginPath(vg);
    int cap_index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, cap_index++)
    {
        const float cx = place_x(x, cap_index);
        if (festive::skyline_at(cap_index, cx, ground_now()) != festive::Skyline::FIR)
            continue;
        const float tall = festive::fir_height(cap_index);
        for (int tier = 0; tier < 3; tier++)
        {
            const float top    = ground - tall * (1.0f - 0.28f * tier) + tier * 3.0f;
            const float base   = ground - tall * (0.62f - 0.30f * tier) + tier * 3.0f;
            const float spread = 5.0f + 3.0f * (tier + 1);
            const float drop   = (base - top) * 0.42f;
            nvgMoveTo(vg, cx, top);
            nvgLineTo(vg, cx + spread * 0.42f, top + drop);
            nvgLineTo(vg, cx + spread * 0.1f, top + drop * 0.8f);
            nvgLineTo(vg, cx - spread * 0.2f, top + drop * 1.05f);
            nvgLineTo(vg, cx - spread * 0.42f, top + drop);
            nvgClosePath(vg);
        }
    }
    nvgFillColor(vg, nvgRGBA(246, 250, 255, 240));
    nvgFill(vg);
}

// The big decorated tree, at festive::BIG_TREE_AT of the width: four snowy
// tiers and a star on top (its bulbs and the star's glow are the lights')
template <class V>
void paint_big_tree(V* vg, float height, bool dark)
{
    const float ground    = height - ROAD;
    const float cx        = ground_now().tree_x;
    const float tops[4]   = { 1.0f, 0.78f, 0.56f, 0.34f };
    const float bases[4]  = { 0.66f, 0.44f, 0.22f, 0.06f };
    const float spreads[4] = { 7.0f, 11.0f, 15.0f, 19.0f };
    nvgBeginPath(vg);
    for (int tier = 0; tier < 4; tier++)
    {
        nvgMoveTo(vg, cx, ground - BIG_TREE * tops[tier]);
        nvgLineTo(vg, cx + spreads[tier], ground - BIG_TREE * bases[tier]);
        nvgLineTo(vg, cx - spreads[tier], ground - BIG_TREE * bases[tier]);
        nvgClosePath(vg);
    }
    nvgRect(vg, cx - 2.0f, ground - 4.0f, 4.0f, 4.0f);
    nvgFillColor(vg, dark ? nvgRGBA(26, 88, 56, 245) : nvgRGBA(36, 118, 76, 245));
    nvgFill(vg);
    nvgBeginPath(vg);
    for (int tier = 0; tier < 4; tier++)
    {
        const float top  = ground - BIG_TREE * tops[tier];
        const float drop = BIG_TREE * (tops[tier] - bases[tier]) * 0.4f;
        const float s    = spreads[tier] * 0.4f;
        nvgMoveTo(vg, cx, top);
        nvgLineTo(vg, cx + s, top + drop);
        nvgLineTo(vg, cx + s * 0.2f, top + drop * 0.8f);
        nvgLineTo(vg, cx - s * 0.4f, top + drop * 1.05f);
        nvgLineTo(vg, cx - s, top + drop);
        nvgClosePath(vg);
    }
    nvgFillColor(vg, nvgRGBA(246, 250, 255, 240));
    nvgFill(vg);
    // The star on top (its glow, while the lights chase, is live)
    const float sy = ground - BIG_TREE - 2.0f;
    nvgBeginPath(vg);
    for (int i = 0; i < 10; i++)
    {
        const float a = -1.5707963f + i * 0.62831853f;
        const float r = i % 2 ? 2.3f : 5.2f;
        i == 0 ? nvgMoveTo(vg, cx + r * std::cos(a), sy + r * std::sin(a)) : nvgLineTo(vg, cx + r * std::cos(a), sy + r * std::sin(a));
    }
    nvgClosePath(vg);
    nvgFillColor(vg, nvgRGB(242, 201, 76));
    nvgFill(vg);
}

// The village among the firs: a road along the bottom edge with snowbanks,
// houses (a snowy roof, a window lit at night, a garland on some, smoke from
// the chimney while motion is allowed), lamp posts lit at night and
// snowmen. Each kind is one path and one fill (the lamps' glow apart),
// nothing allocated.
template <class V>
void paint_village(V* vg, float width, float height, int hour, bool dark)
{
    const float ground = height - ROAD;
    const bool night   = festive::is_night(hour);
    const NVGcolor snow = nvgRGBA(246, 250, 255, 235);
    const NVGcolor warm = nvgRGBA(255, 214, 120, 255);
    nvgBeginPath(vg);
    nvgRect(vg, 0.0f, ground, width, ROAD);
    nvgFillColor(vg, dark ? nvgRGBA(34, 42, 60, 240) : nvgRGBA(120, 128, 145, 240));
    nvgFill(vg);
    // The snow along the road, in banks
    nvgBeginPath(vg);
    nvgRect(vg, 0.0f, ground, width, 1.0f);
    int bank = 0;
    for (float x = 9.0f; x < width; x += 37.0f, bank++)
        nvgEllipse(vg, x, ground + 0.5f, 5.0f + 0.4f * (festive::fir_height(bank + 3000) - 15.0f), 2.2f);
    nvgFillColor(vg, snow);
    nvgFill(vg);

    // Houses: bodies (two shades) and chimneys
    for (int pass = 0; pass < 2; pass++)
    {
        nvgBeginPath(vg);
        int index = 0;
        for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
        {
            const float cx = place_x(x, index);
            if (index % 2 != pass || festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE)
                continue;
            const float tall = festive::house_height(index) * VILLAGE;
            const float body = tall * 0.6f;
            nvgRect(vg, cx - 8.4f, ground - body, 16.8f, body);
            nvgRect(vg, cx + 3.6f, ground - tall + 1.2f, 3.6f, 7.2f);
        }
        nvgFillColor(vg, pass == 0 ? (dark ? nvgRGBA(58, 66, 98, 245) : nvgRGBA(170, 130, 110, 245)) : (dark ? nvgRGBA(72, 60, 96, 245) : nvgRGBA(140, 125, 150, 245)));
        nvgFill(vg);
    }
    // Roofs, the snow on them, the windows (lit at night, not all)
    nvgBeginPath(vg);
    int index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE)
            continue;
        const float tall = festive::house_height(index) * VILLAGE;
        const float eave = ground - tall * 0.6f;
        nvgMoveTo(vg, cx - 11.4f, eave);
        nvgLineTo(vg, cx + 11.4f, eave);
        nvgLineTo(vg, cx, ground - tall);
        nvgClosePath(vg);
    }
    nvgFillColor(vg, dark ? nvgRGBA(112, 58, 68, 245) : nvgRGBA(130, 60, 60, 245));
    nvgFill(vg);
    nvgBeginPath(vg);
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE)
            continue;
        const float tall = festive::house_height(index) * VILLAGE;
        const float peak = ground - tall;
        const float drop = tall * 0.4f * 0.7f;
        nvgMoveTo(vg, cx, peak);
        nvgLineTo(vg, cx + 11.4f * 0.7f, peak + drop);
        nvgLineTo(vg, cx - 11.4f * 0.7f, peak + drop);
        nvgClosePath(vg);
    }
    nvgFillColor(vg, snow);
    nvgFill(vg);
    for (int lit = 0; lit < 2; lit++)
    {
        nvgBeginPath(vg);
        index = 0;
        for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
        {
            const float cx = place_x(x, index);
            if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE || festive::window_lit(index, hour) != (lit == 1))
                continue;
            const float body = festive::house_height(index) * VILLAGE * 0.6f;
            nvgRect(vg, cx - 3.0f, ground - body * 0.7f, 6.0f, 5.4f);
        }
        nvgFillColor(vg, lit ? warm : (dark ? nvgRGBA(26, 32, 48, 245) : nvgRGBA(96, 106, 126, 245)));
        nvgFill(vg);
    }
    // A garland under the eave of one house in three (a path per colour)
    for (int colour = 0; colour < 4; colour++)
    {
        nvgBeginPath(vg);
        index = 0;
        for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
        {
            const float cx = place_x(x, index);
            if (index % 3 != 0 || festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE)
                continue;
            const float eave = ground - festive::house_height(index) * VILLAGE * 0.6f;
            for (int k = 0; k < 4; k++)
                if ((index + k) % 4 == colour)
                    nvgCircle(vg, cx - 6.3f + 4.2f * k, eave + 1.6f, 1.2f);
        }
        nvgFillColor(vg, faded(BULBS[colour], night ? 1.0f : 0.75f));
        nvgFill(vg);
    }
    // Lamp posts: poles in one path, then at night a glow and a bulb each
    nvgBeginPath(vg);
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::LAMP)
            continue;
        nvgRect(vg, cx - 1.0f, ground - LAMP_HEIGHT, 2.0f, LAMP_HEIGHT);
        nvgRect(vg, cx - 2.6f, ground - LAMP_HEIGHT - 3.6f, 5.2f, 1.4f);
        nvgRect(vg, cx - 2.0f, ground - 2.0f, 4.0f, 2.0f);
    }
    nvgFillColor(vg, dark ? nvgRGBA(104, 116, 140, 245) : nvgRGBA(62, 58, 72, 245));
    nvgFill(vg);

    // Snowmen: the snow (with an outline on a light screen), a hat, a scarf
    nvgBeginPath(vg);
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::SNOWMAN)
            continue;
        nvgCircle(vg, cx, ground - 4.4f, 4.6f);
        nvgCircle(vg, cx, ground - 11.0f, 3.3f);
        nvgCircle(vg, cx, ground - 16.0f, 2.4f);
    }
    nvgFillColor(vg, snow);
    nvgFill(vg);
    nvgBeginPath(vg);
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::SNOWMAN)
            continue;
        nvgRect(vg, cx - 1.9f, ground - 21.4f, 3.8f, 3.4f);
        nvgRect(vg, cx - 3.0f, ground - 18.2f, 6.0f, 1.0f);
        nvgCircle(vg, cx - 0.9f, ground - 16.4f, 0.45f);
        nvgCircle(vg, cx + 0.9f, ground - 16.4f, 0.45f);
    }
    nvgFillColor(vg, nvgRGBA(28, 30, 38, 245));
    nvgFill(vg);
    nvgBeginPath(vg);
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::SNOWMAN)
            continue;
        nvgRect(vg, cx - 3.0f, ground - 14.0f, 6.0f, 1.4f);
        nvgRect(vg, cx + 1.2f, ground - 14.0f, 1.4f, 3.6f);
    }
    nvgFillColor(vg, nvgRGB(200, 48, 58));
    nvgFill(vg);
    // The lamps' glow (at night) and bulb, over all of it; the outline of the
    // snowmen on a light screen
    index = 0;
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::LAMP)
            continue;
        const float cy = ground - LAMP_HEIGHT - 1.0f;
        if (night)
            vg->glow(cx, cy, 1.0f, 15.0f, faded(warm, dark ? 0.5f : 0.35f));
        nvgBeginPath(vg);
        nvgCircle(vg, cx, cy, 2.4f);
        nvgFillColor(vg, night ? warm : (dark ? nvgRGBA(150, 158, 176, 245) : nvgRGBA(210, 214, 222, 245)));
        nvgFill(vg);
    }
    if (!dark)
    {
        std::vector<std::array<float, 3>> circles;
        index = 0;
        for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
        {
            const float cx = place_x(x, index);
            if (festive::skyline_at(index, cx, ground_now()) != festive::Skyline::SNOWMAN)
                continue;
            circles.push_back({ cx, ground - 4.4f, 4.6f });
            circles.push_back({ cx, ground - 11.0f, 3.3f });
            circles.push_back({ cx, ground - 16.0f, 2.4f });
        }
        vg->rings(circles, 0.8f, nvgRGBA(140, 156, 178, 220));
    }
}

// The smoke of the chimneys, while motion is allowed: the rest of the village
// is in the frieze
void draw_village_smoke(NVGcontext* vg, float width, float height, double seconds, float fade, bool dark)
{
    const float ground = height - ROAD;
    int index          = 0;
    nvgBeginPath(vg);
    for (float x = -4.0f; x < width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (index % 2 != 0 || festive::skyline_at(index, cx, ground_now()) != festive::Skyline::HOUSE)
            continue;
        const float top = ground - festive::house_height(index) * VILLAGE + 1.2f;
        for (int puff = 0; puff < festive::SMOKE_PUFFS; puff++)
        {
            const float r = festive::smoke_rise(index, puff, seconds);
            nvgCircle(vg, cx + 5.4f + 9.0f * r + 1.5f * std::sin(5.0f * r + (float)index), top - 2.0f - 10.0f * r, 1.6f + 3.6f * r);
        }
    }
    nvgFillColor(vg, dark ? nvgRGBA(205, 214, 228, (unsigned char)(34.0f * fade)) : nvgRGBA(110, 120, 136, (unsigned char)(42.0f * fade)));
    nvgFill(vg);
}

// The frieze as a bitmap. Its shapes only change with the width, the theme,
// the hour (the lit windows) and the ground (the hints over it, which differ
// from screen to screen), so it is painted once for each into a Raster and
// drawn as one rectangle a frame; the lights and the smoke stay live on top.
constexpr float FRIEZE_HEIGHT = 56.0f;   // from the bottom edge up: the big tree's star is the highest (54 and a bit)
constexpr float FRIEZE_SCALE  = 2.0f;    // bitmap pixels a layout unit (a 1080p screen shows it at 1.5)
constexpr int FRIEZE_KEEP     = 3;       // screens' friezes kept

struct FriezeKey
{
    float width = 0.0f, height = 0.0f;
    bool dark   = false;
    int hour    = 0;
    festive::Ground ground;

    bool operator==(const FriezeKey& o) const
    {
        if (width != o.width || height != o.height || dark != o.dark || hour != o.hour || ground.width != o.ground.width || ground.tree_x != o.ground.tree_x || ground.spans != o.ground.spans)
            return false;
        for (int i = 0; i < ground.spans; i++)
            if (ground.from[i] != o.ground.from[i] || ground.to[i] != o.ground.to[i])
                return false;
        return true;
    }
};

struct Frieze
{
    FriezeKey key;
    int image = 0;
    // Its lights
    int firs  = 0;   // FIR_PHASES + 1 rows
    int fir_w = 0, fir_h = 0;   // a row's pixels
    int tree  = 0;   // TREE_PHASES + 1 rows
    int tree_w = 0, tree_h = 0;
};
std::vector<Frieze> friezes;   // the most recent first

template <class V>
void paint_frieze(V* vg, float width, float height, int hour, bool dark)
{
    paint_back_row(vg, width, height, dark);
    paint_firs(vg, width, height, dark);
    paint_big_tree(vg, height, dark);
    paint_village(vg, width, height, hour, dark);
}

// The lit bulbs of the firs and of the big tree. Each shines on its own beat
// (the sine of the second, shifted by its index), so they are painted once
// per ground (with its frieze, off the UI thread: some 20 ms on a console)
// into two small bitmaps at full strength, in a row for each of a few phases
// (a bulb on the phase nearest its own) and a last row with them all, and drawn as one rectangle a phase, with the phase's strength as the
// paint's alpha, where each bulb was a shape. While the lights rest they are
// all lit: that is the last row, one rectangle. The strength is the alpha as
// it was; the colour is the full-strength one (the original whitens it by a
// fifth of the strength: a dim bulb is a shade lighter in its hue than it was).
constexpr int   FIR_PHASES    = 6;
constexpr float FIR_BEAT      = 1.7f;    // seconds a beat
constexpr float FIR_OFFSET    = 0.31f;   // of a beat, a bulb after the other
constexpr float FIR_ROW_TOP   = 14.0f;   // a row: from this far over the road to 4 over it, the firs' bulbs are in
constexpr float FIR_ROW       = 10.0f;
constexpr float FIR_SCALE     = 1.5f;    // a bulb is 4 layout units wide
constexpr int   TREE_PHASES   = 5;
constexpr float TREE_BEAT     = 1.3f;
constexpr float TREE_OFFSET   = 0.27f;
constexpr float TREE_HALF     = 14.0f;   // the tile: this far each side of the trunk
constexpr float TREE_TILE_TOP = 24.0f;   // from this far over the road ...
constexpr float TREE_TILE     = 22.0f;   // ... and this high
constexpr float TREE_SCALE    = 2.0f;

// The row (0 to phases - 1) that a bulb whose beat is shifted by `cycles` follows: the nearest phase
int phase_of(double cycles, int phases)
{
    const double frac = cycles - std::floor(cycles);
    return (int)std::lround(frac * phases) % phases;
}

// A bulb at full strength, in a row of a Raster
void bulb_disc(Raster& r, float x, float y, float radius, int colour)
{
    r.begin();
    r.ellipse(x, y, radius, radius);
    r.color = lighter(BULBS[colour % 4], 0.2f);
    r.fill();
}

// The firs' bulbs: one on a fir in three, at the height of the fir's own
Bitmap paint_fir_lights(const FriezeKey& key)
{
    const float ground = key.height - ROAD;
    Raster rows[FIR_PHASES + 1];
    for (Raster& r : rows)
        r.init(0.0f, ground - FIR_ROW_TOP, key.width, FIR_ROW, FIR_SCALE);
    int index = 0;
    for (float x = -4.0f; x < key.width + FIR_STEP; x += FIR_STEP, index++)
    {
        const float cx = place_x(x, index);
        if (index % 3 != 1 || festive::skyline_at(index, cx, key.ground) != festive::Skyline::FIR)
            continue;
        const float cy = ground - festive::fir_height(index) * 0.45f;
        bulb_disc(rows[phase_of((double)index * FIR_OFFSET, FIR_PHASES)], cx, cy, 2.1f, (index / 3) % 4);
        bulb_disc(rows[FIR_PHASES], cx, cy, 2.1f, (index / 3) % 4);
    }
    return stacked(rows, FIR_PHASES + 1);
}

// The big tree's: three lower tiers, a bulb more on each
Bitmap paint_tree_lights(const FriezeKey& key)
{
    const float ground     = key.height - ROAD;
    const float cx         = key.ground.tree_x;
    const float bases[4]   = { 0.66f, 0.44f, 0.22f, 0.06f };
    const float spreads[4] = { 7.0f, 11.0f, 15.0f, 19.0f };
    Raster rows[TREE_PHASES + 1];
    for (Raster& r : rows)
        r.init(cx - TREE_HALF, ground - TREE_TILE_TOP, 2.0f * TREE_HALF, TREE_TILE, TREE_SCALE);
    for (int tier = 1; tier < 4; tier++)
        for (int k = 0; k <= tier; k++)
        {
            const float bx = cx + spreads[tier] * 0.72f * (-1.0f + 2.0f * (k + 0.5f) / (tier + 1));
            const float by = ground - BIG_TREE * bases[tier] - 2.2f;
            bulb_disc(rows[phase_of((double)(tier * 3 + k) * TREE_OFFSET, TREE_PHASES)], bx, by, 2.0f, tier + k);
            bulb_disc(rows[TREE_PHASES], bx, by, 2.0f, tier + k);
        }
    return stacked(rows, TREE_PHASES + 1);
}

// A frieze and its lights painted off the main thread, and what it needs from it
struct Painting
{
    FriezeKey key;
    std::atomic<bool> done{ false };
    Bitmap frieze, firs, tree;
};
std::shared_ptr<Painting> painting_now;   // the one being painted, if any (the UI thread's)

void paint_in_background(const FriezeKey& key)
{
    auto job = std::make_shared<Painting>();
    job->key = key;
    painting_now = job;
    ui::in_background("festive frieze", [job]()
    {
        const aurore::Time from = aurore::getCPUTimeUsec();
        const FriezeKey& k = job->key;
        Raster raster;
        raster.init(0.0f, k.height - FRIEZE_HEIGHT, k.width, FRIEZE_HEIGHT, FRIEZE_SCALE);
        painting = &k.ground;
        paint_frieze(&raster, k.width, k.height, k.hour, k.dark);
        painting = nullptr;
        job->frieze = stacked(&raster, 1);
        const aurore::Time then = aurore::getCPUTimeUsec();
        job->firs = paint_fir_lights(k);
        job->tree = paint_tree_lights(k);
        klog::debug("festive", "frieze {}x{} painted in {} ms, its lights in {} ms, {} KB of textures", raster.w, raster.h, (long long)((then - from) / 1000),
            (long long)((aurore::getCPUTimeUsec() - then) / 1000), (job->frieze.pixels.size() + job->firs.pixels.size() + job->tree.pixels.size()) / 1024);
        job->done = true;
    });
}

// Takes the painted frieze, if the thread is done, into an image (the UI
// thread's: the images belong to its context). True when there is a new one.
bool collect_frieze(NVGcontext* vg)
{
    if (!painting_now || !painting_now->done)
        return false;
    const std::shared_ptr<Painting> job = painting_now;
    painting_now.reset();
    Frieze f;
    f.key   = job->key;
    f.image = job->frieze.upload(vg);
    if (f.image == 0)
        return false;
    f.firs   = job->firs.upload(vg);
    f.fir_w  = job->firs.w;
    f.fir_h  = job->firs.h / (FIR_PHASES + 1);
    f.tree   = job->tree.upload(vg);
    f.tree_w = job->tree.w;
    f.tree_h = job->tree.h / (TREE_PHASES + 1);
    friezes.insert(friezes.begin(), f);
    while ((int)friezes.size() > FRIEZE_KEEP)
    {
        for (int old : { friezes.back().image, friezes.back().firs, friezes.back().tree })
            if (old)
                nvgDeleteImage(vg, old);
        friezes.pop_back();
    }
    return true;
}

// The frieze for this ground: kept, or painted on a thread of its own while the
// last one that was kept stays on (the first time, neither frieze nor lights
// for a few frames)
void draw_frieze(NVGcontext* vg, float width, float height, int hour, bool dark)
{
    collect_frieze(vg);
    FriezeKey key;
    key.width  = width;
    key.height = height;
    key.dark   = dark;
    key.hour   = hour;
    key.ground = edge;
    bool have = false;
    for (size_t i = 0; i < friezes.size(); i++)
        if (friezes[i].key == key)
        {
            std::rotate(friezes.begin(), friezes.begin() + (long)i, friezes.begin() + (long)i + 1);
            have = true;
            break;
        }
    if (!have && (!painting_now || !(painting_now->key == key)) && (!painting_now || painting_now->done))
        paint_in_background(key);
    if (friezes.empty())
        return;
    nvgBeginPath(vg);
    nvgRect(vg, 0.0f, height - FRIEZE_HEIGHT, width, FRIEZE_HEIGHT);
    nvgFillPaint(vg, nvgImagePattern(vg, 0.0f, height - FRIEZE_HEIGHT, width, FRIEZE_HEIGHT, 0.0f, friezes.front().image, 1.0f));
    nvgFill(vg);
}

float light_at(int phase, int phases, float beat, double seconds, bool chase)
{
    if (!chase)
        return 1.0f;
    return 0.45f + 0.55f * (0.5f + 0.5f * std::sin((float)(6.283185307179586 * (seconds / beat + (double)phase / phases))));
}

// One row of a bitmap of rows, as a rectangle (left, top, w x h) in layout units
void draw_light_row(NVGcontext* vg, int image, float left, float top, float w, float h, int rows, int row, float alpha)
{
    nvgBeginPath(vg);
    nvgRect(vg, left, top, w, h);
    nvgFillPaint(vg, nvgImagePattern(vg, left, top - (float)row * h, w, h * (float)rows, 0.0f, image, alpha));
    nvgFill(vg);
}

// The lights of the frieze that is on
void draw_lights(NVGcontext* vg, float height, double seconds, bool chase)
{
    if (friezes.empty() || friezes.front().firs == 0 || friezes.front().tree == 0)
        return;
    const Frieze& lights = friezes.front();
    const float ground   = height - ROAD;
    const float fw       = (float)lights.fir_w / FIR_SCALE, fh = (float)lights.fir_h / FIR_SCALE;
    const float tw       = (float)lights.tree_w / TREE_SCALE, th = (float)lights.tree_h / TREE_SCALE;
    const float tree_x   = lights.key.ground.tree_x;
    const float ftop     = ground - FIR_ROW_TOP, ttop = ground - TREE_TILE_TOP;
    if (!chase)
    {
        draw_light_row(vg, lights.firs, 0.0f, ftop, fw, fh, FIR_PHASES + 1, FIR_PHASES, 1.0f);
        draw_light_row(vg, lights.tree, tree_x - TREE_HALF, ttop, tw, th, TREE_PHASES + 1, TREE_PHASES, 1.0f);
        return;
    }
    for (int p = 0; p < FIR_PHASES; p++)
        draw_light_row(vg, lights.firs, 0.0f, ftop, fw, fh, FIR_PHASES + 1, p, 0.5f + 0.5f * light_at(p, FIR_PHASES, FIR_BEAT, seconds, true));
    for (int p = 0; p < TREE_PHASES; p++)
        draw_light_row(vg, lights.tree, tree_x - TREE_HALF, ttop, tw, th, TREE_PHASES + 1, p, 0.5f + 0.5f * light_at(p, TREE_PHASES, TREE_BEAT, seconds, true));
    // The star's glow
    const float cx      = tree_x;
    const float sy      = ground - BIG_TREE - 2.0f;
    const NVGcolor gold = nvgRGB(242, 201, 76);
    const float glow    = 0.3f + 0.15f * std::sin((float)(6.283185307179586 * seconds / 2.4));
    nvgBeginPath(vg);
    nvgCircle(vg, cx, sy, 15.0f);
    nvgFillPaint(vg, nvgRadialGradient(vg, cx, sy, 1.0f, 15.0f, faded(gold, glow), faded(gold, 0.0f)));
    nvgFill(vg);
}

// A small car driving along the road from right to left, its headlights on
// (a beam at night), now and then while motion is allowed
void draw_car(NVGcontext* vg, float width, float height, double seconds, float fade, int hour)
{
    const float p = festive::car_progress(seconds);
    if (p < 0.0f)
        return;
    const float ground = height - ROAD;
    const float x      = width + 50.0f - (width + 100.0f) * p;
    const NVGcolor warm = nvgRGBA(255, 226, 150, 255);
    nvgSave(vg);
    nvgGlobalAlpha(vg, fade);
    nvgBeginPath(vg);
    nvgMoveTo(vg, x - 11.0f, ground - 5.6f);
    nvgLineTo(vg, x - 44.0f, ground - 10.0f);
    nvgLineTo(vg, x - 44.0f, ground - 0.5f);
    nvgClosePath(vg);
    nvgFillPaint(vg, nvgLinearGradient(vg, x - 11.0f, 0.0f, x - 44.0f, 0.0f, faded(warm, festive::is_night(hour) ? 0.45f : 0.15f), faded(warm, 0.0f)));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 11.0f, ground - 7.6f, 22.0f, 5.2f, 1.6f);
    nvgRoundedRect(vg, x - 5.0f, ground - 11.4f, 11.0f, 4.4f, 1.6f);
    nvgFillColor(vg, nvgRGB(52, 110, 170));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x - 3.8f, ground - 10.6f, 3.6f, 2.8f);
    nvgRect(vg, x + 0.8f, ground - 10.6f, 3.6f, 2.8f);
    nvgFillColor(vg, nvgRGB(196, 222, 240));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, x - 6.4f, ground - 2.0f, 2.0f);
    nvgCircle(vg, x + 6.4f, ground - 2.0f, 2.0f);
    nvgFillColor(vg, nvgRGB(22, 24, 30));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x - 11.0f, ground - 6.6f, 1.4f, 1.8f);
    nvgFillColor(vg, warm);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x + 9.8f, ground - 6.6f, 1.2f, 1.8f);
    nvgFillColor(vg, nvgRGB(224, 56, 60));
    nvgFill(vg);
    nvgRestore(vg);
}

// Snow: a few small flakes falling in front of the screen (one path, one fill
// and, on a light screen where white would vanish, one outline).
void draw_snow(NVGcontext* vg, float width, float height, double seconds, float fade, bool dark)
{
    const int count = festive::flake_count(width);
    for (int pass = 0; pass < 2; pass++)
    {
        // Two strengths of flake, so the paint is set twice and not once a flake
        nvgBeginPath(vg);
        float alpha = 0.0f;
        for (int i = pass; i < count; i += 2)
        {
            const festive::Flake f = festive::snowflake(i, seconds, width, height);
            nvgCircle(vg, f.x, f.y, f.radius);
            alpha += f.alpha;
        }
        if (count <= pass)
            continue;
        const float mean = alpha / (float)((count - pass + 1) / 2);
        nvgFillColor(vg, nvgRGBAf(1.0f, 1.0f, 1.0f, mean * fade));
        nvgFill(vg);
        if (!dark)
        {
            nvgStrokeColor(vg, nvgRGBAf(0.45f, 0.58f, 0.74f, 0.55f * fade));
            nvgStrokeWidth(vg, 0.8f);
            nvgStroke(vg);
        }
    }
}

// Stars twinkling over a dark screen (one path of dots, one of small crosses for the bigger ones)
void draw_stars(NVGcontext* vg, float width, float height, double seconds, float fade)
{
    const int count = festive::star_count(width);
    for (int pass = 0; pass < 2; pass++)
    {
        nvgBeginPath(vg);
        float alpha = 0.0f;
        int used    = 0;
        for (int i = 0; i < count; i++)
        {
            const festive::Star st = festive::star(i, seconds, width, height);
            const bool big         = st.radius > 1.5f;
            if ((pass == 1) != big)
                continue;
            if (big)
            {
                const float arm = st.radius * 2.6f * (0.6f + 0.4f * st.alpha);
                nvgMoveTo(vg, st.x - arm, st.y);
                nvgLineTo(vg, st.x + arm, st.y);
                nvgMoveTo(vg, st.x, st.y - arm);
                nvgLineTo(vg, st.x, st.y + arm);
            }
            else
                nvgCircle(vg, st.x, st.y, st.radius);
            alpha += st.alpha;
            used++;
        }
        if (!used)
            continue;
        const float mean = alpha / (float)used;
        if (pass == 0)
        {
            nvgFillColor(vg, nvgRGBAf(0.86f, 0.92f, 1.0f, mean * fade));
            nvgFill(vg);
        }
        else
        {
            nvgStrokeColor(vg, nvgRGBAf(0.9f, 0.94f, 1.0f, mean * fade));
            nvgStrokeWidth(vg, 1.0f);
            nvgStroke(vg);
        }
    }
}

// One reindeer, facing right, its legs in a gallop (phase 0 to 1); origin at its chest.
void draw_reindeer(NVGcontext* vg, float phase, bool dark)
{
    const NVGcolor coat = dark ? nvgRGB(176, 128, 92) : nvgRGB(120, 78, 50);
    const float swing   = 5.0f * std::sin(6.2831853f * phase);
    nvgStrokeColor(vg, coat);
    nvgStrokeWidth(vg, 1.8f);
    nvgLineCap(vg, NVG_ROUND);
    // Legs, then antlers
    nvgBeginPath(vg);
    nvgMoveTo(vg, -6.0f, 3.0f);
    nvgLineTo(vg, -6.0f - swing, 10.0f);
    nvgMoveTo(vg, -2.0f, 3.0f);
    nvgLineTo(vg, -2.0f + swing, 10.0f);
    nvgMoveTo(vg, 8.0f, 3.0f);
    nvgLineTo(vg, 8.0f + swing, 10.0f);
    nvgMoveTo(vg, 12.0f, 3.0f);
    nvgLineTo(vg, 12.0f - swing, 10.0f);
    nvgMoveTo(vg, 18.0f, -9.0f);
    nvgLineTo(vg, 16.0f, -15.0f);
    nvgLineTo(vg, 18.0f, -18.0f);
    nvgMoveTo(vg, 16.0f, -13.0f);
    nvgLineTo(vg, 19.5f, -14.0f);
    nvgStroke(vg);
    // Body, neck and head
    nvgBeginPath(vg);
    nvgEllipse(vg, 3.0f, 0.0f, 10.0f, 4.6f);
    nvgMoveTo(vg, 10.0f, -2.0f);
    nvgLineTo(vg, 16.0f, -9.0f);
    nvgLineTo(vg, 19.0f, -7.0f);
    nvgLineTo(vg, 13.0f, 1.0f);
    nvgClosePath(vg);
    nvgEllipse(vg, 19.0f, -7.0f, 3.6f, 2.6f);
    nvgFillColor(vg, coat);
    nvgFill(vg);
}

// The sleigh with its two reindeer, facing right, origin where the sleigh sits.
void draw_sleigh(NVGcontext* vg, double seconds, bool dark)
{
    const NVGcolor red   = nvgRGB(200, 48, 58);
    const NVGcolor gold  = dark ? nvgRGB(236, 196, 96) : nvgRGB(196, 150, 40);
    const float gallop   = (float)std::fmod(seconds * 2.2, 1.0);
    // Harness
    nvgBeginPath(vg);
    nvgMoveTo(vg, -4.0f, -4.0f);
    nvgLineTo(vg, 34.0f, -2.0f);
    nvgMoveTo(vg, 34.0f, -2.0f);
    nvgLineTo(vg, 64.0f, -2.0f);
    nvgStrokeColor(vg, gold);
    nvgStrokeWidth(vg, 1.0f);
    nvgStroke(vg);
    nvgSave(vg);
    nvgTranslate(vg, 38.0f, -2.0f);
    draw_reindeer(vg, gallop, dark);
    nvgRestore(vg);
    nvgSave(vg);
    nvgTranslate(vg, 66.0f, -3.0f);
    draw_reindeer(vg, gallop + 0.5f, dark);
    nvgRestore(vg);
    // The sack, behind the seat
    nvgBeginPath(vg);
    nvgEllipse(vg, -22.0f, -15.0f, 8.0f, 7.5f);
    nvgFillColor(vg, nvgRGB(142, 98, 62));
    nvgFill(vg);
    // The body of the sleigh, its prow curling up at the front, and the runner
    nvgBeginPath(vg);
    nvgMoveTo(vg, -30.0f, -14.0f);
    nvgLineTo(vg, -26.0f, -3.0f);
    nvgLineTo(vg, 2.0f, -3.0f);
    nvgBezierTo(vg, 8.0f, -3.0f, 11.0f, -9.0f, 10.0f, -14.0f);
    nvgBezierTo(vg, 6.0f, -10.0f, 3.0f, -10.0f, -2.0f, -10.0f);
    nvgLineTo(vg, -30.0f, -14.0f);
    nvgClosePath(vg);
    nvgFillColor(vg, red);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgMoveTo(vg, -32.0f, 1.0f);
    nvgLineTo(vg, 4.0f, 1.0f);
    nvgBezierTo(vg, 12.0f, 1.0f, 14.0f, -4.0f, 12.0f, -8.0f);
    nvgStrokeColor(vg, gold);
    nvgStrokeWidth(vg, 1.6f);
    nvgLineCap(vg, NVG_ROUND);
    nvgStroke(vg);
    nvgBeginPath(vg);
    nvgMoveTo(vg, -22.0f, 1.0f);
    nvgLineTo(vg, -22.0f, -3.0f);
    nvgMoveTo(vg, -4.0f, 1.0f);
    nvgLineTo(vg, -4.0f, -3.0f);
    nvgStroke(vg);
    // The driver: coat, head, beard, hat with its bobble
    nvgBeginPath(vg);
    nvgCircle(vg, -10.0f, -13.0f, 6.5f);
    nvgFillColor(vg, red);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, -9.0f, -22.0f, 3.6f);
    nvgFillColor(vg, nvgRGB(240, 202, 170));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgMoveTo(vg, -12.0f, -21.0f);
    nvgLineTo(vg, -9.0f, -15.0f);
    nvgLineTo(vg, -6.0f, -21.0f);
    nvgClosePath(vg);
    nvgFillColor(vg, nvgRGB(250, 250, 250));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgMoveTo(vg, -13.0f, -23.0f);
    nvgLineTo(vg, -9.0f, -31.0f);
    nvgLineTo(vg, -4.5f, -23.0f);
    nvgClosePath(vg);
    nvgFillColor(vg, red);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, -9.0f, -31.5f, 1.8f);
    nvgRect(vg, -13.5f, -24.0f, 9.5f, 1.8f);
    nvgFillColor(vg, nvgRGB(250, 250, 250));
    nvgFill(vg);
}

// A wrapped gift falling from the sleigh into the firs (on 24 and 25 December)
void draw_gift(NVGcontext* vg, float x, float y, float turn, int slot)
{
    const NVGcolor wrap = BULBS[slot % 4];
    nvgSave(vg);
    nvgTranslate(vg, x, y);
    nvgRotate(vg, turn);
    nvgBeginPath(vg);
    nvgRect(vg, -5.0f, -4.5f, 10.0f, 9.0f);
    nvgFillColor(vg, wrap);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, -1.0f, -4.5f, 2.0f, 9.0f);
    nvgRect(vg, -5.0f, -0.8f, 10.0f, 1.6f);
    nvgFillColor(vg, nvgRGB(250, 250, 250));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgEllipse(vg, -2.2f, -5.6f, 2.2f, 1.4f);
    nvgEllipse(vg, 2.2f, -5.6f, 2.2f, 1.4f);
    nvgFillColor(vg, nvgRGB(250, 250, 250));
    nvgFill(vg);
    nvgRestore(vg);
}

void draw_sleigh_flight(NVGcontext* vg, float width, float height, double seconds, float fade, bool dark)
{
    const float p = festive::sleigh_progress(seconds, gift_day);
    if (p < 0.0f)
        return;
    const float x = -110.0f + (width + SLEIGH_SPAN) * p;
    const float y = height - SLEIGH_LIFT + 4.0f * std::sin(6.2831853f * p * 3.0f);
    if (gift_day)
    {
        nvgSave(vg);
        nvgGlobalAlpha(vg, fade);
        for (int slot = 0; slot < festive::GIFT_SLOTS; slot++)
        {
            const float fall = festive::gift_fall(p, slot);
            if (fall < 0.0f)
                continue;
            const float at = festive::gift_drop_at(slot);
            const float x0 = -110.0f + (width + SLEIGH_SPAN) * at - 14.0f * SLEIGH_SCALE;
            const float y0 = height - SLEIGH_LIFT + 4.0f * std::sin(6.2831853f * at * 3.0f) - 6.0f;
            // it keeps a little of the sleigh's speed while it falls
            draw_gift(vg, x0 + 70.0f * fall, y0 + (height - ROAD - 11.0f - y0) * fall, 1.6f * fall * (slot % 2 ? 1.0f : -1.0f), slot);
        }
        nvgRestore(vg);
    }
    nvgSave(vg);
    nvgGlobalAlpha(vg, fade);
    nvgTranslate(vg, x, y);
    nvgRotate(vg, -0.03f * std::sin(6.2831853f * p * 3.0f));
    nvgScale(vg, SLEIGH_SCALE, SLEIGH_SCALE);
    draw_sleigh(vg, seconds, dark);
    nvgRestore(vg);
}

// Halloween: cobwebs in the two top corners (static, one stroke each)
void draw_cobweb(NVGcontext* vg, float corner_x, float dir, bool dark)
{
    const float size = 96.0f;
    nvgBeginPath(vg);
    for (int ray = 0; ray < 4; ray++)
    {
        const float a = 0.12f + ray * 0.42f;   // from nearly along the top edge to nearly down the side
        nvgMoveTo(vg, corner_x, 0.0f);
        nvgLineTo(vg, corner_x + dir * size * std::cos(a), size * std::sin(a));
    }
    for (int ring = 1; ring <= 3; ring++)
    {
        const float r = size * ring / 3.0f;
        for (int ray = 0; ray < 4; ray++)
        {
            const float a = 0.12f + ray * 0.42f;
            const float x = corner_x + dir * r * std::cos(a), y = r * std::sin(a);
            if (ray == 0)
                nvgMoveTo(vg, x, y);
            else
            {
                const float b  = 0.12f + (ray - 0.5f) * 0.42f;
                const float cx = corner_x + dir * r * 0.86f * std::cos(b), cy = r * 0.86f * std::sin(b);
                nvgQuadTo(vg, cx, cy, x, y);
            }
        }
    }
    nvgStrokeColor(vg, dark ? nvgRGBA(214, 214, 230, 120) : nvgRGBA(90, 90, 110, 130));
    nvgStrokeWidth(vg, 0.9f);
    nvgStroke(vg);
}

// Halloween: a row of pumpkins along the bottom, a few with a face lit by a flickering candle
void draw_pumpkins(NVGcontext* vg, float width, float height, double seconds, bool chase, bool dark)
{
    const float step = 46.0f;
    for (int pass = 0; pass < 2; pass++)
    {
        nvgBeginPath(vg);
        int index = 0;
        for (float x = 10.0f; x < width + step; x += step, index++)
        {
            if (index % 2 != pass)
                continue;
            const float r = 9.0f + 0.4f * (festive::fir_height(index) - 15.0f);   // 9 to 13
            nvgEllipse(vg, x, height - r * 0.75f, r * 1.2f, r * 0.9f);
            nvgRect(vg, x - 1.2f, height - r * 0.75f - r * 0.9f - 3.5f, 2.4f, 4.0f);
        }
        nvgFillColor(vg, pass ? (dark ? nvgRGB(214, 98, 20) : nvgRGB(205, 88, 14)) : (dark ? nvgRGB(236, 124, 28) : nvgRGB(240, 130, 30)));
        nvgFill(vg);
    }
    // The ribs, one stroke for all
    nvgBeginPath(vg);
    int index = 0;
    for (float x = 10.0f; x < width + step; x += step, index++)
    {
        const float r = 9.0f + 0.4f * (festive::fir_height(index) - 15.0f);
        const float cy = height - r * 0.75f;
        nvgMoveTo(vg, x - r * 0.45f, cy - r * 0.8f);
        nvgQuadTo(vg, x - r * 0.75f, cy, x - r * 0.45f, cy + r * 0.8f);
        nvgMoveTo(vg, x + r * 0.45f, cy - r * 0.8f);
        nvgQuadTo(vg, x + r * 0.75f, cy, x + r * 0.45f, cy + r * 0.8f);
    }
    nvgStrokeColor(vg, nvgRGBA(140, 56, 8, 150));
    nvgStrokeWidth(vg, 0.9f);
    nvgStroke(vg);
    // Faces on every third, lit by a candle (steady when motion is off)
    index = 0;
    for (float x = 10.0f; x < width + step; x += step, index++)
    {
        if (index % 3 != 1)
            continue;
        const float r  = 9.0f + 0.4f * (festive::fir_height(index) - 15.0f);
        const float cy = height - r * 0.75f;
        const float lit = festive::bulb_light(index, seconds, chase);
        nvgBeginPath(vg);
        nvgMoveTo(vg, x - r * 0.6f, cy - r * 0.2f);
        nvgLineTo(vg, x - r * 0.2f, cy - r * 0.2f);
        nvgLineTo(vg, x - r * 0.4f, cy - r * 0.6f);
        nvgClosePath(vg);
        nvgMoveTo(vg, x + r * 0.2f, cy - r * 0.2f);
        nvgLineTo(vg, x + r * 0.6f, cy - r * 0.2f);
        nvgLineTo(vg, x + r * 0.4f, cy - r * 0.6f);
        nvgClosePath(vg);
        nvgMoveTo(vg, x - r * 0.55f, cy + r * 0.2f);
        nvgLineTo(vg, x - r * 0.25f, cy + r * 0.5f);
        nvgLineTo(vg, x, cy + r * 0.25f);
        nvgLineTo(vg, x + r * 0.25f, cy + r * 0.5f);
        nvgLineTo(vg, x + r * 0.55f, cy + r * 0.2f);
        nvgLineTo(vg, x, cy + r * 0.6f);
        nvgClosePath(vg);
        nvgFillColor(vg, nvgRGBAf(1.0f, 0.84f, 0.35f, 0.55f + 0.45f * lit));
        nvgFill(vg);
    }
}

// Halloween: a bat, wings beating (flap -1 to 1), origin at its body
void draw_bat(NVGcontext* vg, float x, float y, float flap, bool dark)
{
    const float lift = 6.0f * flap;
    nvgBeginPath(vg);
    nvgEllipse(vg, x, y, 3.2f, 4.2f);
    nvgMoveTo(vg, x - 2.0f, y - 3.0f);
    nvgLineTo(vg, x - 3.0f, y - 7.0f);
    nvgLineTo(vg, x - 0.5f, y - 4.0f);
    nvgMoveTo(vg, x + 2.0f, y - 3.0f);
    nvgLineTo(vg, x + 3.0f, y - 7.0f);
    nvgLineTo(vg, x + 0.5f, y - 4.0f);
    for (int side = -1; side <= 1; side += 2)
    {
        const float s = (float)side;
        nvgMoveTo(vg, x + s * 2.5f, y - 1.0f);
        nvgBezierTo(vg, x + s * 8.0f, y - 6.0f - lift, x + s * 14.0f, y - 5.0f - lift, x + s * 19.0f, y - 2.0f - lift);
        nvgQuadTo(vg, x + s * 15.0f, y - 1.0f - lift * 0.5f, x + s * 13.0f, y + 2.0f);
        nvgQuadTo(vg, x + s * 10.0f, y, x + s * 8.0f, y + 3.0f);
        nvgQuadTo(vg, x + s * 5.0f, y + 0.5f, x + s * 2.5f, y + 2.0f);
        nvgClosePath(vg);
    }
    nvgFillColor(vg, dark ? nvgRGB(150, 128, 176) : nvgRGB(46, 30, 66));
    nvgFill(vg);
}

// The Lunar New Year: red lanterns hanging along the top, swinging a little
void draw_lanterns(NVGcontext* vg, float width, double seconds, bool chase, bool dark)
{
    const float gap = 96.0f;
    int index       = 0;
    for (float x = gap / 2; x < width; x += gap, index++)
    {
        const float len   = 18.0f + 12.0f * (festive::fir_height(index) - 15.0f) / 10.0f;   // 18 to 30
        const float swing = chase ? festive::lantern_sway(index, seconds) : 0.0f;
        nvgSave(vg);
        nvgTranslate(vg, x, 0.0f);
        nvgRotate(vg, swing);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 0.0f, 0.0f);
        nvgLineTo(vg, 0.0f, len);
        nvgStrokeColor(vg, dark ? nvgRGBA(214, 180, 90, 230) : nvgRGBA(120, 80, 20, 230));
        nvgStrokeWidth(vg, 1.2f);
        nvgStroke(vg);
        const float cy = len + 15.0f;
        nvgBeginPath(vg);
        nvgCircle(vg, 0.0f, cy, 24.0f);
        nvgFillPaint(vg, nvgRadialGradient(vg, 0.0f, cy, 4.0f, 24.0f, nvgRGBA(255, 120, 60, dark ? 90 : 50), nvgRGBA(255, 120, 60, 0)));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgEllipse(vg, 0.0f, cy, 13.0f, 15.0f);
        nvgFillColor(vg, nvgRGB(210, 36, 38));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgEllipse(vg, 0.0f, cy, 5.5f, 15.0f);
        nvgMoveTo(vg, -13.0f, cy);
        nvgLineTo(vg, 13.0f, cy);
        nvgStrokeColor(vg, nvgRGBA(150, 20, 24, 200));
        nvgStrokeWidth(vg, 0.9f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRect(vg, -6.0f, cy - 17.0f, 12.0f, 3.5f);
        nvgRect(vg, -6.0f, cy + 13.5f, 12.0f, 3.5f);
        nvgFillColor(vg, nvgRGB(232, 184, 64));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 0.0f, cy + 17.0f);
        nvgLineTo(vg, 0.0f, cy + 27.0f);
        nvgMoveTo(vg, -2.0f, cy + 17.0f);
        nvgLineTo(vg, -2.5f, cy + 25.0f);
        nvgMoveTo(vg, 2.0f, cy + 17.0f);
        nvgLineTo(vg, 2.5f, cy + 25.0f);
        nvgStrokeColor(vg, nvgRGB(232, 184, 64));
        nvgStrokeWidth(vg, 1.1f);
        nvgStroke(vg);
        nvgRestore(vg);
    }
}

// Out of season, or with the decor off: the bitmaps go back (a few MB of textures that nothing draws)
void release_images(NVGcontext* vg)
{
    if (garland.cord)
        forget_garland(vg);
    if (painting_now && painting_now->done)
        painting_now.reset();
    for (const Frieze& f : friezes)
        for (int image : { f.image, f.firs, f.tree })
            if (image != 0)
                nvgDeleteImage(vg, image);
    friezes.clear();
}

void on_overlay(NVGcontext* vg)
{
    const festive::Season season = ui::festive_on() && !of_the_landscape() ? today() : festive::Season::NONE;
    if (season == festive::Season::NONE)
    {
        release_images(vg);
        return;
    }
    const DrawCost cost(true);
    const aurore::Time now = aurore::getCPUTimeUsec();
    const bool chase       = !aurore::Application::getReduceMotion() && now - aurore::Application::getLastInputTime() < IDLE;
    const bool dark        = aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK;
    const double seconds   = (double)(now / PERIOD * PERIOD) / (double)SECOND;
    const float width      = aurore::Application::contentWidth;
    const float height     = aurore::Application::contentHeight;
    if (season == festive::Season::LUNAR_NEW_YEAR)
    {
        draw_lanterns(vg, width, seconds, chase, dark);
        return;
    }
    if (season == festive::Season::HALLOWEEN)
    {
        if (chase)
        {
            const float fade = festive::motion_fade((double)(now - aurore::Application::getLastInputTime()) / (double)SECOND, (double)IDLE / (double)SECOND);
            nvgSave(vg);
            nvgGlobalAlpha(vg, fade);
            for (int i = 0; i < festive::BATS; i++)
            {
                const festive::Bat b = festive::bat(i, seconds, width, height);
                if (b.visible)
                    draw_bat(vg, b.x, b.y, b.flap, dark);
            }
            nvgRestore(vg);
        }
        draw_cobweb(vg, 0.0f, 1.0f, dark);
        draw_cobweb(vg, width, -1.0f, dark);
        draw_pumpkins(vg, width, height, seconds, chase, dark);
        return;
    }
    // Snow (and, under the screens, sleigh, smoke and car) only where motion is allowed (Preferences >
    // Visual effects "full", or "auto" on the dock), and only while the
    // console is used: they fade out before the chase of the lights rests
    const float fade = chase ? festive::motion_fade((double)(now - aurore::Application::getLastInputTime()) / (double)SECOND, (double)IDLE / (double)SECOND) : 0.0f;
    if (chase)
    {
        if (dark)
            draw_stars(vg, width, height, seconds, fade);
        draw_snow(vg, width, height, seconds, fade, dark);
    }
    draw_garland(vg, width, seconds, chase, dark);
}

// The village along the bottom edge and the sleigh over it, under the screens: the hints stand over
// it on their backdrop, and its houses, lamp posts, snowmen and big tree keep
// out from under them
void on_underlay(NVGcontext* vg)
{
    const bool christmas = ui::festive_on() && !of_the_landscape() && today() == festive::Season::CHRISTMAS;
    aurore::setHintsBackdrop(christmas);
    if (!christmas)
        return;
    const DrawCost cost(false);
    const aurore::Time now = aurore::getCPUTimeUsec();
    const bool chase       = !aurore::Application::getReduceMotion() && now - aurore::Application::getLastInputTime() < IDLE;
    const bool dark        = aurore::Application::getThemeVariant() == aurore::ThemeVariant::DARK;
    const double seconds   = (double)(now / PERIOD * PERIOD) / (double)SECOND;
    const float width      = aurore::Application::contentWidth;
    const float height     = aurore::Application::contentHeight;
    const float fade       = chase ? festive::motion_fade((double)(now - aurore::Application::getLastInputTime()) / (double)SECOND, (double)IDLE / (double)SECOND) : 0.0f;
    // The hints of the last frame that reach down to the frieze
    float from[festive::GROUND_SPANS];
    float to[festive::GROUND_SPANS];
    int spans = 0;
    for (const aurore::Rect& hint : aurore::getDrawnHintFrames())
    {
        if (spans == festive::GROUND_SPANS || hint.getMaxY() < height - BIG_TREE - ROAD - 12.0f)
            continue;
        from[spans] = hint.getMinX();
        to[spans]   = hint.getMaxX();
        spans++;
    }
    // Left to right, as ground_for takes them
    for (int i = 1; i < spans; i++)
        for (int j = i; j > 0 && from[j] < from[j - 1]; j--)
        {
            std::swap(from[j], from[j - 1]);
            std::swap(to[j], to[j - 1]);
        }
    edge = festive::ground_for(width, from, to, spans);
    draw_frieze(vg, width, height, hour_now, dark);
    draw_lights(vg, height, seconds, chase);
    if (chase)
    {
        draw_village_smoke(vg, width, height, seconds, fade, dark);
        draw_car(vg, width, height, seconds, fade, hour_now);
        // Behind the cards and every text, seen between them
        draw_sleigh_flight(vg, width, height, seconds, fade, dark);
    }
}

void on_run_loop()
{
    if (!ui::festive_on() || today() == festive::Season::NONE)
        return;
    // A frieze or a garland that a thread has painted wants a redraw to show (redraw on demand draws none of its own)
    if ((painting_now && painting_now->done) || (garland_now && garland_now->done))
        aurore::Application::requestRedraw();
    if (cost_frames >= 200)
    {
        klog::debug("festive", "decor: {} frames drawn, {} us of CPU a frame", cost_frames, (long long)(cost_us / cost_frames));
        cost_us     = 0;
        cost_frames = 0;
    }
    const aurore::Time now = aurore::getCPUTimeUsec();
    // The frames the chase needs (redraw on demand draws none of its own)
    if (!of_the_landscape() && !aurore::Application::getReduceMotion() && now - aurore::Application::getLastInputTime() < IDLE && now - asked >= PERIOD)
    {
        asked = now;
        aurore::Application::requestRedraw();
    }
    // The greeting: a few seconds in, once on each of 24, 25 and 26 December
    // (the marker file keeps the last day it was said)
    if (!greeted && ++frames_since >= GREETING_FRAMES)
    {
        greeted = true;
        const std::time_t t = std::time(nullptr);
        std::tm local{};
        if (localtime_r(&t, &local))
        {
            const std::string file = paths::data_dir() + "/festive_greeted";
            std::string last;
            paths::read_file(file, last);
            while (!last.empty() && (last.back() == '\n' || last.back() == '\r'))
                last.pop_back();
            if (festive::greeting_due(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, last))
            {
                ui::notify(kit_text::str("festive/greeting"));
                ui::save_later("festive greeting", file, festive::day_key(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) + "\n");
            }
        }
    }
}

}   // namespace

namespace ui
{

std::string festive_setting_label()
{
    return kit_text::str("festive/setting");
}

std::string festive_setting_hint()
{
    return kit_text::str("festive/setting_hint");
}

bool festive_on()
{
    return installed && look_extra::festive(kit_settings::get().look);
}

void festive_install()
{
    if (installed)
        return;
    installed = true;
    aurore::Application::getOverlayDrawEvent()->subscribe(on_overlay);
    aurore::Application::getUnderlayDrawEvent()->subscribe(on_underlay);
    aurore::Application::getRunLoopEvent()->subscribe(on_run_loop);
#if __has_include(<aurore/cadran/ui/horizon.hpp>)
    horizon_feast::install();
#endif
    // Its line in the − menu (Aurore's quick settings), after the look's own
    // and after any line the app adds: A turns it on or off and saves.
    const auto before = hooks::get().quick_lines;
    hooks::get().quick_lines = [before]()
    {
        std::vector<hooks::QuickLine> lines = before ? before() : std::vector<hooks::QuickLine>{};
        const bool on = look_extra::festive(kit_settings::get().look);
        lines.push_back({ festive_setting_label() + " · " + kit_text::str(on ? "festive/on" : "festive/off"), "sparkle",
            [](std::function<void()> after)
            {
                if (look_extra::set_festive(kit_settings::get().look, !look_extra::festive(kit_settings::get().look)))
                    save_config();
                if (after)
                    after();
            },
            "festive" });
        return lines;
    };
}

}   // namespace ui
