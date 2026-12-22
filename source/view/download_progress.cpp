// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/download_progress.hpp"

#include <algorithm>
#include <format>

#include "kit_text.hpp"
#include "ui/ui.hpp"

using namespace aurore::literals;

std::string DownloadProgress::mb_text(uint64_t bytes)
{
    std::string text = std::format("{:.1f}", (double)bytes / (1024.0 * 1024.0));
    const size_t dot = text.find('.');
    if (dot != std::string::npos) text.replace(dot, 1, kit_text::str("games/decimal_mark"));
    return text;
}

DownloadProgress::DownloadProgress(const Texts& said, uint64_t bytes) : texts(said), size(bytes)
{
    this->body = cadran::progress_body(texts.downloading, texts.name, texts.note);
    // Its own button, not the dialog's: a dialog's button acts once the
    // dialog is gone, and the download must stop updating it before.
    this->button = new aurore::Button();
    this->button->setText("hints/cancel"_i18n);
    cadran::style_button(this->button);
    this->button->setWidth(260);
    this->button->setMarginTop(28);
    this->button->setAlignSelf(aurore::AlignSelf::CENTER);
    this->button->registerClickAction([this](aurore::View*) {
        this->cancel();
        return true;
    });
    this->body.box->addView(this->button);
    this->dialog = new aurore::Dialog(this->body.box);
    this->dialog->setCancelable(false);   // B: below, through cancel()
    this->dialog->getAppletFrame()->registerAction(
        "hints/cancel"_i18n, aurore::BUTTON_B, [this](aurore::View*) {
            this->cancel();
            return true;
        },
        false, false, aurore::SOUND_BACK);
    this->show(0, bytes);
    this->dialog->open();
}

void DownloadProgress::received(uint64_t done, uint64_t total)
{
    if (!total) total = this->size;
    const int now = total ? (int)std::min<uint64_t>(100, done * 100 / total) : 0;
    if (now == this->percent.exchange(now)) return;
    // `this` outlives every update: the shared_ptr is held by the
    // close() task, queued after them.
    aurore::sync([this, done, total]() { this->show(done, total); });
}

void DownloadProgress::installing()
{
    if (!this->dialog) return;
    this->placing = true;
    this->body.heading->setText(texts.installing);
    this->body.show(1.0f, "");
    // The focus stays in the dialog, on nothing: left on the button, it draws a dot in the corner.
    this->body.box->setFocusable(true);
    this->body.box->setHideHighlight(true);
    aurore::Application::giveFocus(this->body.box);
    ui::set_visible(this->button, false);
    // No way out any more, and no hint of one.
    this->dialog->getAppletFrame()->registerAction("", aurore::BUTTON_B, [](aurore::View*) { return true; }, true);
}

void DownloadProgress::close()
{
    if (this->dialog) this->dialog->close();
    this->dialog = nullptr;
}

void DownloadProgress::cancel()
{
    if (!this->dialog || this->placing) return;
    this->cancelled = true;
    this->close();
}

void DownloadProgress::show(uint64_t done, uint64_t total)
{
    if (!this->dialog || this->placing) return;
    const float part = total ? std::min(1.0f, (float)done / (float)total) : 0.0f;
    // Everything in: what follows is the checks (the digest, the zip, the NRO header).
    if (total && done >= total) this->body.heading->setText(kit_text::str("dev_build/verifying"));
    std::string detail = total ? kit_text::str("dev_build/downloaded_mb", mb_text(std::min(done, total)), mb_text(total)) : "";
    // The speed, once a second has gone by and while it is coming in.
    const auto now = std::chrono::steady_clock::now();
    if (!this->first_seen && done > 0) {
        this->first_seen = true;
        this->first_done = done;
        this->first_at = now;
    }
    const double elapsed = this->first_seen ? std::chrono::duration<double>(now - this->first_at).count() : 0;
    if (elapsed >= 1 && done > this->first_done && done < total)
        detail += " · " + kit_text::str("dev_build/speed", mb_text((uint64_t)((double)(done - this->first_done) / elapsed)));
    this->body.show(part, detail);
}
