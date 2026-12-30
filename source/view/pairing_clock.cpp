// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/pairing_clock.hpp"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float  PI = 3.14159265f;
constexpr double ROUND_S = 2.4;    // one turn of the dot
constexpr double BREATH_S = 2.0;   // one breath of the mark
constexpr float  LOW = 0.1f;       // the last tenth is said in amber
constexpr float  CATCH_UP = 6.0f;  // how fast the ring joins what it is told, per second

NVGcolor with_alpha(NVGcolor c, float a)
{
    c.a *= a;
    return c;
}
}   // namespace

PairingClock::PairingClock(float side)
{
    this->setWidth(side);
    this->setHeight(side);
    this->setShrink(0);
}

void PairingClock::set(float share, Mood next)
{
    this->target = std::clamp(share, 0.0f, 1.0f);
    this->mood   = next;
}

void PairingClock::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx)
{
    (void)style;
    const double now = (double)aurore::getCPUTimeUsec() / 1e6;
    if (this->first || this->still) this->shown = this->target;
    else {
        const float step = (float)std::clamp(now - this->last, 0.0, 0.1) * CATCH_UP;
        this->shown += (this->target - this->shown) * std::min(step, 1.0f);
    }
    this->first = false;
    this->last  = now;

    const float size = std::fmin(width, height);
    const float cx = x + width / 2.0f, cy = y + height / 2.0f;
    const float stroke = std::fmax(size * 0.09f, 3.0f);
    const float r = size / 2.0f - stroke;
    const float seen = this->getAlpha();
    const bool  low = this->mood == Mood::TROUBLE || this->shown <= LOW;
    const NVGcolor ink = with_alpha(ctx->theme[low ? "cadran/amber" : "cadran/teal"], seen);
    const NVGcolor track = with_alpha(ctx->theme["cadran/surf2"], seen);

    // The whole life of the code, then what is left of it, from the top.
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgStrokeWidth(vg, stroke);
    nvgStrokeColor(vg, track);
    nvgStroke(vg);
    if (this->shown > 0.004f) {
        const float from = -PI / 2.0f;
        nvgBeginPath(vg);
        nvgArc(vg, cx, cy, r, from, from + this->shown * 2.0f * PI, NVG_CW);
        nvgLineCap(vg, NVG_ROUND);
        nvgStrokeWidth(vg, stroke);
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
        nvgLineCap(vg, NVG_BUTT);
    }

    if (this->mood == Mood::SEEN) {
        // Given on the server's side: a mark that breathes, and its tick.
        const float breath = this->still ? 1.0f : 0.5f - 0.5f * std::cos((float)std::fmod(now / BREATH_S, 1.0) * 2.0f * PI);
        const float inner = r * (0.52f + 0.06f * breath);
        nvgBeginPath(vg);
        nvgCircle(vg, cx, cy, inner);
        nvgFillColor(vg, with_alpha(ink, (0.16f + 0.10f * breath) * seen));
        nvgFill(vg);
        const float t = r * 0.26f;
        nvgBeginPath(vg);
        nvgMoveTo(vg, cx - t, cy + t * 0.05f);
        nvgLineTo(vg, cx - t * 0.25f, cy + t * 0.75f);
        nvgLineTo(vg, cx + t, cy - t * 0.65f);
        nvgLineCap(vg, NVG_ROUND);
        nvgLineJoin(vg, NVG_ROUND);
        nvgStrokeWidth(vg, std::fmax(stroke * 0.7f, 2.5f));
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
        nvgLineCap(vg, NVG_BUTT);
        nvgLineJoin(vg, NVG_MITER);
        return;
    }
    // Waited for: three dots that follow each other round the middle.
    const float turn = this->still ? 0.0f : (float)std::fmod(now / ROUND_S, 1.0);
    for (int k = 0; k < 3; k++) {
        const float a = (turn - (float)k * 0.09f) * 2.0f * PI - PI / 2.0f;
        const float d = r * 0.5f;
        nvgBeginPath(vg);
        nvgCircle(vg, cx + std::cos(a) * d, cy + std::sin(a) * d, std::fmax(stroke * (0.55f - 0.12f * (float)k), 1.5f));
        nvgFillColor(vg, with_alpha(ink, (1.0f - 0.3f * (float)k) * seen));
        nvgFill(vg);
    }
}
