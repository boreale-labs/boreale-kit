// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/help_rows.hpp"

#include "action/diagnostic_flow.hpp"
#include "action/github_login_flow.hpp"
#include "action/upload_flow.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/diagnostics.hpp"
#include "util/github_auth.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace help_rows
{

namespace
{
aurore::Label* note(const std::string& text)
{
    auto* label = new aurore::Label();
    label->setText(text);
    label->setSingleLine(false);
    label->setFontSize(20);
    label->setMarginTop(10);
    label->setMarginBottom(6);
    label->setThemeColor("textColor", "cadran/text3");
    return label;
}
}   // namespace

void save_report()
{
    klog::info("help", "A: export the diagnostic report");
    diagnostic_flow::build([](const std::string& report) {
        std::string err;
        const std::string path = diagnostic::save(report, &err);
        if (path.empty()) {
            klog::warn("help", "diagnostic report not saved: {}", err);
            ui::error(kit_text::str("toast/diag_err"), err);
        } else {
            klog::debug("help", "diagnostic report saved in {}", path);
            ui::notify(kit_text::str("toast/diag_saved", path));
        }
    });
}

void add_start(aurore::Box* column, Rows& rows)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("help/section_start"));
    header->setMarginBottom(8);
    column->addView(header);

    // Only reads and the network: also offered in read-only mode.
    rows.upload = new aurore::DetailCell();
    rows.upload->setId(ID_UPLOAD);
    rows.upload->setText(kit_text::str("help/upload"));
    rows.upload->registerClickAction([](aurore::View*) {
        klog::info("help", "A: send a report online");
        upload_flow::choose();
        return true;
    });
    column->addView(rows.upload);
    column->addView(note(kit_text::str("setting_help/upload/what")));
}

void add_diagnostics(aurore::Box* column, Rows& rows, std::function<void()> on_account_change)
{
    auto* header = new aurore::Header();
    header->setTitle(kit_text::str("help/section_diag"));
    header->setMarginTop(24);
    header->setMarginBottom(8);
    column->addView(header);

    rows.export_report = new aurore::DetailCell();
    rows.export_report->setId(ID_EXPORT);
    rows.export_report->setText(kit_text::str("help/export"));
    rows.export_report->registerClickAction([](aurore::View*) {
        save_report();
        return true;
    });
    column->addView(rows.export_report);

    // The account a report goes with: signing out takes it off the console.
    rows.github = new aurore::DetailCell();
    rows.github->setId(ID_GITHUB);
    rows.github->setText(kit_text::str("github/account"));
    rows.github->registerClickAction([on_account_change](aurore::View*) {
        klog::debug("help", "A: GitHub account");
        github_login_flow::open(on_account_change);
        return true;
    });
    column->addView(rows.github);

    column->addView(note(kit_text::str("setting_help/export/what", paths::logs_dir())));
}

void refresh(const Rows& rows, bool github_always)
{
    const bool signed_in = !github_auth::token().empty();
    klog::verbose("help", "refresh: signed in {}, account line always shown {}", signed_in, github_always);
    if (rows.github) {
        ui::set_visible(rows.github, github_always || signed_in);
        rows.github->setDetailText(kit_text::str(signed_in ? "github/signed_in_short" : "github/not_signed_in"));
    }
}

}   // namespace help_rows
