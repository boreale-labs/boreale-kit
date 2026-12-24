// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/updates_rows.hpp"

#include "action/update_flow.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace updates_rows
{

std::string last_checked_text()
{
    const std::string& checked = kit_settings::get().update_checked;
    return checked.empty() ? std::string() : kit_text::str("tools/update_last", ui::day_text(checked));
}

Rows add(aurore::Box* column, std::function<void()> refresh_screen)
{
    Rows rows;
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("tools/section_update"));
    header->setMarginBottom(8);
    column->addView(header);

    rows.check = new aurore::DetailCell();
    rows.check->setId(ID_CHECK);
    rows.check->setText(kit_text::str("tools/update"));
    rows.check->registerClickAction([](aurore::View*) {
        klog::info("updates", "A: update check asked");
        update_flow::check_now();
        return true;
    });
    column->addView(rows.check);

    rows.daily = new aurore::BooleanCell();
    rows.daily->setId(ID_DAILY);
    rows.daily->init(kit_text::str("tools/update_daily"), kit_settings::get().update_daily, [](bool on) {
        klog::info("updates", "check every day: {} -> {}", kit_settings::get().update_daily, on);
        kit_settings::get().update_daily = on;
        ui::save_config();
    });
    column->addView(rows.daily);

    rows.via = new aurore::DetailCell();
    rows.via->setId(ID_VIA);
    rows.via->setText(kit_text::str("tools/update_via"));
    rows.via->registerClickAction([refresh_screen](aurore::View*) {
        klog::debug("updates", "A: choose how an update is installed");
        update_flow::choose_method(refresh_screen);
        return true;
    });
    column->addView(rows.via);

    rows.sphaira = new aurore::BooleanCell();
    rows.sphaira->setId(ID_SPHAIRA);
    rows.sphaira->init(kit_text::str("tools/sphaira_entry"), kit_settings::get().sphaira_entry, [](bool on) {
        klog::info("updates", "entry in sphaira: {} -> {}", kit_settings::get().sphaira_entry, on);
        kit_settings::get().sphaira_entry = on;
        ui::save_config();
        update_flow::sync_sphaira_entry();
    });
    column->addView(rows.sphaira);

    refresh(rows);
    return rows;
}

void refresh(const Rows& rows)
{
    const auto& cfg = kit_settings::get();
    klog::verbose("updates", "refresh: last check \"{}\", every day {}, entry in sphaira {}, way \"{}\"", cfg.update_checked,
                  cfg.update_daily, cfg.sphaira_entry, cfg.update_via);
    if (rows.check) rows.check->setDetailText(last_checked_text());
    if (rows.daily) rows.daily->setOn(cfg.update_daily, false);
    if (rows.via) rows.via->setDetailText(update_flow::method_text());
    if (rows.sphaira) rows.sphaira->setOn(cfg.sphaira_entry, false);
}

}   // namespace updates_rows
