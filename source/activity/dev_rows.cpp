// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/dev_rows.hpp"

#include "action/cleanup_flow.hpp"
#include "action/crypto_flow.hpp"
#include "action/dev_build_flow.hpp"
#include "action/frame_stats_flow.hpp"
#include "activity/diagnostic_activity.hpp"
#include "kit_app.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/developer_mode.hpp"
#include "util/frame_stats.hpp"
#include "util/klog.hpp"
#include "view/setting_help.hpp"

namespace dev_rows
{

namespace
{
aurore::Header* section_header(aurore::Box* column, const char* key, bool first)
{
    auto* h = new aurore::Header();
    h->setTitle(kit_text::str(key));
    if (!first) h->setMarginTop(24);
    h->setMarginBottom(8);
    column->addView(h);
    return h;
}

aurore::DetailCell* action(aurore::Box* column, const char* id, const std::string& title, std::function<void()> act)
{
    auto* cell = new aurore::DetailCell();
    cell->setId(id);
    cell->setText(title);
    cell->registerClickAction([act](aurore::View*) {
        act();
        return true;
    });
    column->addView(cell);
    return cell;
}

aurore::Label* note(aurore::Box* column, const std::string& text)
{
    auto* label = new aurore::Label();
    label->setText(text);
    label->setSingleLine(false);
    label->setFontSize(20);
    label->setMarginTop(10);
    label->setMarginBottom(6);
    label->setThemeColor("textColor", "cadran/text3");
    column->addView(label);
    return label;
}
}   // namespace

Rows::Rows(Hooks h)
    : hooks(std::move(h))
{
    this->stats_timer.setPeriod(1000);
    this->stats_timer.setCallback([this]() { this->update_frame_stats(); });
}

void Rows::add_modes(aurore::Box* column)
{
    this->header = section_header(column, "dev/section", true);

    // Turning a developer switch off asks first: the switch goes back on
    // until it is confirmed. Turning one on does not ask.
    this->mode = new aurore::BooleanCell();
    this->mode->setId(ID_MODE);
    this->mode->init(kit_text::str("dev/mode"), app::dev_mode(), [this](bool on) {
        klog::info("dev", "developer mode asked: {}", on);
        if (on) {
            if (this->hooks.set_dev_mode) this->hooks.set_dev_mode(true);
            ui::on_mode_changed();
            return;
        }
        this->mode->setOn(true, false);
        std::string body = kit_text::str("dev/mode_off_body");
        if (developer_mode::followed()) body += "\n\n" + kit_text::str("dev/mode_off_all");
        ui::confirm(body, kit_text::str("dev/mode_off_confirm"), [this]() {
            klog::info("dev", "developer mode turned off");
            if (this->hooks.set_dev_mode) this->hooks.set_dev_mode(false);
            ui::on_mode_changed();
            if (this->hooks.dev_mode_off) this->hooks.dev_mode_off();
        });
    });
    column->addView(this->mode);

    this->read_only = new aurore::BooleanCell();
    this->read_only->setId(ID_READ_ONLY);
    this->read_only->init(kit_text::str("dev/read_only"), app::read_only(), [this](bool on) {
        klog::info("dev", "read-only mode asked: {}", on);
        if (on) {
            if (this->hooks.set_read_only) this->hooks.set_read_only(true);
            ui::on_mode_changed();
            return;
        }
        this->read_only->setOn(true, false);
        const auto allow = [this]() {
            klog::info("dev", "read-only mode turned off");
            if (this->hooks.set_read_only) this->hooks.set_read_only(false);
            ui::on_mode_changed();
        };
        if (this->hooks.confirm_read_only_off) this->hooks.confirm_read_only_off(allow);
        else ui::confirm(kit_text::str("dev/read_only_off_body"), kit_text::str("dev/read_only_off_confirm"), allow);
    });
    column->addView(this->read_only);
}

void Rows::add_reports(aurore::Box* column)
{
    section_header(column, "dev/section_reports", false);
    action(column, ID_REPORT, kit_text::str("dev/report"), []() {
        klog::debug("dev", "A: show the diagnostic report");
        aurore::Application::pushActivity(new DiagnosticActivity());
    });
    action(column, ID_CLEAR_CACHE, kit_text::str("dev/clear_cache"), []() { cleanup_flow::clear_cache(); });
    action(column, ID_CLEAR_LOGS, kit_text::str("dev/clear_logs"), []() { cleanup_flow::clear_logs(); });
}

void Rows::add_measures(aurore::Box* column)
{
    section_header(column, "dev/section_measure", false);

    this->frame_stats = new aurore::BooleanCell();
    this->frame_stats->setId(ID_FRAME_STATS);
    this->frame_stats->init(kit_text::str("dev/frame_stats"), kit_settings::get().frame_stats, [this](bool on) {
        klog::info("dev", "frame statistics: {}", on);
        kit_settings::get().frame_stats = on;
        ui::save_config();
        frame_stats_flow::apply();
        if (on) ui::notify(kit_text::str("dev/frame_stats_on", frame_stats::path()));
        this->update_frame_stats();
    });
    column->addView(this->frame_stats);
    setting_help::attach(this->frame_stats, "kit/setting_help/frame_stats");
    this->frame_stats_last = note(column, "");
    this->frame_stats_last->setFontSize(18);
    this->frame_stats_last->setMarginTop(0);
    this->frame_stats_last->setMarginBottom(10);

    // Cadran's background glow, off to weigh it with the frame statistics.
    this->glow = new aurore::BooleanCell();
    this->glow->setId(ID_GLOW);
    this->glow->init(kit_text::str("dev/glow"), kit_settings::get().look.glow, [](bool on) {
        klog::info("dev", "background glow: {}", on);
        kit_settings::get().look.glow = on;
        ui::save_config();
    });
    column->addView(this->glow);

    this->crypto = action(column, ID_CRYPTO, kit_text::str("crypto/title"), [this]() { crypto_flow::choose([this]() { this->refresh(); }); });
    action(column, ID_CRYPTO_BENCH, kit_text::str("crypto/bench_title"), []() { crypto_flow::benchmark(); });
}

void Rows::add_build(aurore::Box* column)
{
    action(column, ID_BUILD, kit_text::str("dev/build"), []() { dev_build_flow::open(); });
}

aurore::DetailCell* Rows::add_build_reading(aurore::Box* column)
{
    auto* cell = new aurore::DetailCell();
    cell->setId(ID_BUILD_ID);
    cell->setText(build_title());
    cell->setFocusable(false);
    column->addView(cell);
    this->bind_build_reading(cell);
    return cell;
}

void Rows::bind_build_reading(aurore::DetailCell* cell)
{
    this->build_reading = cell;
    if (cell) cell->setDetailText(this->build_text());
}

std::string Rows::build_title()
{
    return kit_text::str("dev/build_id");
}

std::string Rows::build_text() const
{
    const std::string version = this->hooks.display_version ? this->hooks.display_version() : app::version();
    std::string       text    = app::commit().empty() ? version : version + " · " + app::commit();
    // A build of the release pull request is not the release.
    const int rc = this->hooks.release_pr ? this->hooks.release_pr() : 0;
    if (rc > 0) text += " · " + kit_text::str("dev/release_candidate", rc);
    return text;
}

void Rows::refresh()
{
    klog::verbose("dev", "refresh: developer {}, read-only {}", app::dev_mode(), app::read_only());
    if (this->mode) this->mode->setOn(app::dev_mode(), false);
    if (this->read_only) this->read_only->setOn(app::read_only(), false);
    const auto& cfg = kit_settings::get();
    if (this->frame_stats) this->frame_stats->setOn(cfg.frame_stats, false);
    if (this->glow) this->glow->setOn(cfg.look.glow, false);
    if (this->crypto) this->crypto->setDetailText(crypto_flow::text());
    if (this->build_reading) this->build_reading->setDetailText(this->build_text());
    this->update_frame_stats();
}

// The last second's line under the switch, while the statistics run (hidden
// otherwise); refreshed every second while the screen is up.
void Rows::update_frame_stats()
{
    if (!this->frame_stats_last) return;
    const bool on = frame_stats_flow::running();
    if (on && !this->stats_timer.isRunning()) this->stats_timer.start();
    else if (!on && this->stats_timer.isRunning()) this->stats_timer.stop();
    const std::string last = on ? frame_stats_flow::last() : std::string();
    this->frame_stats_last->setText(last.empty() ? kit_text::str("dev/frame_stats_wait") : last);
    ui::set_visible(this->frame_stats_last, on);
}

}   // namespace dev_rows
