// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/diagnostic_activity.hpp"
#include "kit_text.hpp"

#include <sstream>

#include "action/diagnostic_flow.hpp"
#include "action/report_qr_flow.hpp"
#include "action/upload_flow.hpp"
#include "ui/ui.hpp"
#include "util/diagnostics.hpp"

using namespace aurore::literals;

namespace
{
// Lines per focusable chunk: small enough to stay on screen whole.
constexpr int CHUNK_LINES = 12;
}

DiagnosticActivity::~DiagnosticActivity()
{
    *this->alive = false;
}

void DiagnosticActivity::onContentAvailable()
{
    // The keys first, the report when it is built (off the UI thread: a
    // frame does not wait for the console's queries); the screen may be left
    // before it arrives.
    this->registerKeys();
    const auto here = this->alive;
    diagnostic_flow::build([this, here](const std::string& built) {
        if (!*here) return;
        this->report = built;
        this->fill();
    });
}

void DiagnosticActivity::fill()
{
    // First, apart from the report (English, for the bug trackers): a restart
    // the console needs is for the person, in their language.
    if (const std::string restart = ui::restart_needed_text(); !restart.empty()) {
        auto* label = new aurore::Label();
        label->setText(restart);
        label->setFontSize(20);
        label->setSingleLine(false);
        label->setFocusable(true);
        label->setMarginBottom(12);
        this->list->addView(label);
    }
    std::istringstream in(this->report);
    std::string line, chunk;
    int lines = 0;
    auto flush = [this, &chunk, &lines]() {
        if (chunk.empty()) return;
        if (chunk.back() == '\n') chunk.pop_back();
        auto* label = new aurore::Label();
        label->setText(chunk);
        label->setFontSize(18);
        label->setSingleLine(false);
        label->setFocusable(true);
        label->setMarginBottom(8);
        this->list->addView(label);
        chunk.clear();
        lines = 0;
    };
    while (std::getline(in, line)) {
        chunk += line + "\n";
        if (++lines >= CHUNK_LINES) flush();
    }
    flush();
    // Built after the screen opened: the focus goes to its first lines, as
    // when it was there from the start (unless the person moved on already).
    if (ui::has_focus(this) && this->list->getChildren().size() > 0)
        aurore::Application::giveFocus(this->list->getChildren()[0]);
}

void DiagnosticActivity::registerKeys()
{
    this->getContentView()->registerAction(kit_text::str("dev/report_save"), aurore::BUTTON_Y, [this](aurore::View*) {
        if (this->report.empty()) return true;   // still being built
        std::string err;
        const std::string path = diagnostic::save(this->report, &err);
        if (path.empty()) ui::error(kit_text::str("toast/diag_err"), err);
        else ui::notify(kit_text::str("toast/diag_saved", path));
        return true;
    });
    this->getContentView()->registerAction(kit_text::str("dev/report_qr"), aurore::BUTTON_RB, [this](aurore::View*) {
        if (this->report.empty()) return true;
        report_qr_flow::open(this->report);
        return true;
    });
    this->getContentView()->registerAction(kit_text::str("dev/report_upload"), aurore::BUTTON_X, [this](aurore::View*) {
        if (this->report.empty()) return true;
        upload_flow::send_report(this->report);
        return true;
    });
}
