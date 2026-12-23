// pin_backdrop — see pin_backdrop.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/pin_backdrop.hpp"

#include <aurore.hpp>
#include <aurore/cadran/ui/horizon.hpp>
#include <aurore/cadran/view/cadran_icon.hpp>

#include <memory>

#include "kit_text.hpp"
#include "util/klog.hpp"
#include "view/horizon_scene.hpp"
#include "view/loading_mark.hpp"

namespace
{
constexpr float HEIGHT = 720.0f;   // the layout's
constexpr float LEFT   = 96.0f;    // the icon's and the texts' left edge
constexpr float ICON   = 96.0f;
constexpr float ICON_Y = pin_backdrop::BAND + 48.0f;
constexpr float TITLE_Y  = ICON_Y + ICON + 44.0f;
constexpr float TITLE    = 36.0f;
constexpr float LOCK     = 34.0f;
constexpr float REASON_Y = TITLE_Y + 58.0f;
constexpr float REASON   = 22.0f;
constexpr float HOUSE_WIDE = 400.0f;   // from the right edge

// The dial of the loading screen, the app's own when it registered one.
void draw_dial(aurore::FrameContext* ctx, float width)
{
    const auto create = aurore::Application::getXMLViewCreator("LoadingDial");
    if (!create) return;
    const std::unique_ptr<aurore::View> dial(create());
    dial->draw(ctx->vg, 0.0f, 0.0f, width, HEIGHT, aurore::getStyle(), ctx);
}

void draw_texts(NVGcontext* vg, aurore::Theme theme, float width, const std::string& reason)
{
    nvgSave(vg);
    nvgTranslate(vg, LEFT, TITLE_Y);
    CadranIcon::glyph(vg, "lock", theme["cadran/teal"], LOCK, LOCK);
    nvgRestore(vg);

    nvgFontFaceId(vg, aurore::Application::getDefaultFont());
    nvgTextLetterSpacing(vg, 0.0f);
    nvgTextLineHeight(vg, 1.3f);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    nvgFontSize(vg, TITLE);
    nvgFillColor(vg, theme["aurore/text"]);
    const std::string title = kit_text::str("pin/title");
    nvgText(vg, LEFT + LOCK + 14.0f, TITLE_Y + LOCK / 2.0f, title.c_str(), nullptr);

    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
    nvgFontSize(vg, REASON);
    nvgFillColor(vg, theme["cadran/text2"]);
    nvgTextBox(vg, LEFT, REASON_Y, width * 0.6f, reason.c_str(), nullptr);
}
}   // namespace

namespace pin_backdrop
{

void show(const std::string& reason)
{
    using aurore::Application;
    VideoContext* video = Application::getPlatform() ? Application::getPlatform()->getVideoContext() : nullptr;
    if (!video) {   // before the window (the rollback at start-up): the console is behind, not the app
        klog::debug("pin", "no backdrop: the app has no window yet");
        return;
    }
    const aurore::Time start = aurore::getCPUTimeUsec();
    NVGcontext* vg           = video->getNVGContext();

    aurore::FrameContext ctx;
    ctx.vg    = vg;
    ctx.theme = Application::getTheme();

    video->beginFrame();
    video->clear(ctx.theme["aurore/background"]);
    nvgBeginFrame(vg, Application::framebufferWidth, Application::framebufferHeight, video->getScaleFactor());
    const float scale = Application::framebufferHeight / HEIGHT;
    const float width = Application::framebufferWidth / scale;
    nvgScale(vg, scale, scale);

    // Under the look of a landscape: the house, asleep on its shore
    const bool shore = cadran::horizon::wanted();
    if (shore) {
        cadran::mosaic::Landscape hills;
        hills.set_shore(horizon_scene::SHORE);
        hills.draw(vg, 0.0f, 0.0f, width, HEIGHT, aurore::getStyle(), &ctx);
        horizon_scene::House house;
        house.set_lit(0);
        house.draw(vg, width - HOUSE_WIDE, horizon_scene::SHORE - house.tall(), HOUSE_WIDE, house.tall(), aurore::getStyle(), &ctx);
    } else LoadingMark::draw_aurora(vg, width / 2.0f, BAND / 2.0f, width / 2.0f, BAND * 0.2f, 0.0, 0.5f);
    if (!shore) draw_dial(&ctx, width);
    LoadingMark mark;
    mark.setStill();
    mark.draw(vg, LEFT, ICON_Y, ICON, ICON, aurore::getStyle(), &ctx);
    draw_texts(vg, ctx.theme, width, reason);

    nvgEndFrame(vg);
    video->endFrame();
    // The app's own screen again, once the PIN screen is gone.
    Application::requestRedraw();
    klog::debug("pin", "backdrop drawn in {} us, behind the console's PIN screen", aurore::getCPUTimeUsec() - start);
}

std::string to_open()   { return kit_text::str("pin/to_open"); }
std::string to_change() { return kit_text::str("pin/to_change"); }
std::string to_reveal() { return kit_text::str("pin/to_reveal"); }

}   // namespace pin_backdrop
