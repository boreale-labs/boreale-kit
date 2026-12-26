// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/about_screens.hpp"

#include <utility>

#include "action/diagnostic_flow.hpp"
#include "action/github_login_flow.hpp"
#include "action/pack_keep_flow.hpp"
#include "action/update_flow.hpp"
#include "action/upload_flow.hpp"
#include "activity/prefs_screens.hpp"
#include "activity/settings_activity.hpp"
#include "kit_app.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/diagnostics.hpp"
#include "util/github_auth.hpp"
#include "util/klog.hpp"
#include "util/launcher.hpp"
#include "util/paths.hpp"
#include "util/pack_keep.hpp"
#include "util/sphaira_entry.hpp"
#include "view/funding.hpp"

using settings_lines::Line;
using settings_lines::Lines;

namespace about_screens
{

namespace
{
// "Last checked 2 December", or "" before the first check.
std::string last_checked_text()
{
    const std::string& checked = kit_settings::get().update_checked;
    return checked.empty() ? std::string() : kit_text::str("tools/update_last", ui::day_text(checked));
}

// The diagnostic report built, saved on the SD card, and where it is said.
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

Lines updates()
{
    Line check = settings_lines::value("ab_update", "refresh", kit_text::str("tools/update"), last_checked_text,
                                       [](std::function<void()>) {
                                           klog::info("updates", "A: update check asked");
                                           update_flow::check_now();
                                       });
    Line daily = settings_lines::toggle("ab_update_daily", "calendar", kit_text::str("tools/update_daily"),
                                        []() { return kit_settings::get().update_daily; }, [](bool on) {
                                            kit_settings::get().update_daily = on;
                                            ui::save_config();
                                        });
    Line via = settings_lines::value("ab_update_via", "server", kit_text::str("tools/update_via"), update_flow::method_text,
                                     [](std::function<void()> after) { update_flow::choose_method(std::move(after)); });
    via.help    = "kit/setting_help/update_via";
    // Without a store the app does it: nothing to choose, unless another way is.
    via.applies = [any = launcher::find("auto").store != launcher::Store::None]() {
        const std::string& way = kit_settings::get().update_via;
        return any || (!way.empty() && way != "inplace");
    };
    Line sphaira = settings_lines::toggle("ab_sphaira_entry", "download", kit_text::str("tools/sphaira_entry"),
                                          []() { return kit_settings::get().sphaira_entry; }, [](bool on) {
                                              kit_settings::get().sphaira_entry = on;
                                              ui::save_config();
                                              update_flow::sync_sphaira_entry();
                                          });
    sphaira.help    = "kit/setting_help/sphaira_entry";
    sphaira.applies = [there = sphaira_entry::sphaira_found()]() { return there; };
    Line keep = settings_lines::toggle("ab_pack_keep", "shield", kit_text::str("tools/pack_keep"),
                                       []() { return kit_settings::get().pack_keep; }, [](bool on) {
                                           klog::info("updates", "A: kept when a pack is installed {}", on ? "on" : "off");
                                           kit_settings::get().pack_keep = on;
                                           ui::save_config();
                                           pack_keep_flow::sync();
                                       });
    keep.help    = "kit/setting_help/pack_keep";
    // Only with such an installer on the SD card: without one there is no list.
    keep.applies = [there = pack_keep::tool_found()]() { return there; };
    return { check, daily, via, sphaira, keep };
}

bool signed_in()
{
    return !github_auth::token().empty();
}

Lines help(const std::function<Lines()>& own)
{
    // Only reads and the network: also offered in read-only mode.
    Line upload = settings_lines::value("hp_upload", "upload", kit_text::str("help/upload"), {}, [](std::function<void()>) {
        klog::info("help", "A: send a report online");
        upload_flow::choose();
    });
    upload.help = "kit/setting_help/upload";
    Line save = settings_lines::value("hp_export", "file", kit_text::str("help/export"), {},
                                      [](std::function<void()>) { save_report(); });
    save.help     = "kit/setting_help/export";
    save.help_arg = paths::logs_dir();
    // The account a report goes with. Signed out, sending one signs in: the
    // line is then only for the development builds.
    Line github = settings_lines::value("hp_github", "user", kit_text::str("github/account"),
                                        []() { return kit_text::str(signed_in() ? "github/signed_in_short" : "github/not_signed_in"); },
                                        [](std::function<void()> after) {
                                            klog::debug("help", "A: GitHub account");
                                            github_login_flow::open(std::move(after));
                                        });
    github.help    = "kit/setting_help/github";
    github.applies = []() { return signed_in() || app::dev_mode(); };
    return settings_lines::join(settings_lines::join({ upload }, own ? own() : Lines{}), { save, github });
}
}   // namespace

Line updates_line(std::function<std::string()> newest)
{
    const auto known = [newest = std::move(newest)]() { return newest ? newest() : std::string(); };
    Line line = prefs_screens::section({ .id = ID_UPDATES, .icon = "download", .title = kit_text::str("tools/section_update"), .lines = updates,
                                         .says = [known]() {
                                             const std::string news = known();
                                             return news.empty() ? last_checked_text() : news;
                                         } });
    line.todo = [known]() { return !known().empty(); };
    return line;
}

void open_updates()
{
    SettingsActivity::open({ .id = ID_UPDATES, .title = kit_text::str("tools/section_update"), .lines = updates() });
}

Line help_line(std::function<Lines()> own)
{
    return prefs_screens::section({ .id = ID_HELP, .icon = "tools", .title = kit_text::str("prefs/help"),
                                    .lines = [own = std::move(own)]() { return help(own); } });
}

Line credits_line(about_rows::Credits more)
{
    return settings_lines::value(ID_CREDITS, "user", kit_text::str("about/credits_open"), []() { return std::string("GPLv3"); },
                                 [more = std::move(more)](std::function<void()>) { about_rows::open_credits(more); });
}

Line support_line()
{
    return settings_lines::value(ID_SUPPORT, "heart", kit_text::str("about/section_support"), {}, [](std::function<void()>) {
        klog::info("about", "A: support opened");
        funding::open_dialog();
    });
}

}   // namespace about_screens
