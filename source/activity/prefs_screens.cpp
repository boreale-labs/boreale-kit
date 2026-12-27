// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "core/sys_platform.h"
#include "activity/prefs_screens.hpp"

#include <aurore.hpp>
#include <optional>
#include <utility>
#include <vector>

#include "action/appearance_flow.hpp"
#include "action/log_prefs_flow.hpp"
#include "activity/log_activity.hpp"
#include "activity/settings_activity.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"
#include "util/look_extra.hpp"
#include "util/paths.hpp"

using settings_lines::Line;
using settings_lines::Lines;

namespace prefs_screens
{

namespace
{
// What makes every screen again when it changes (Aurore's live_prefs).
std::string rebuilds()
{
    const auto& look = kit_settings::get().look;
    return look.language + "/" + look_extra::appearance(look);
}

// The line of a short screen whose picker was opened last, and rebuilds() then.
struct Asked
{
    std::string section;
    std::string line;
    std::string before;
};
std::optional<Asked> s_asked;

// `line`, on the screen `section`, remembered when A opens its picker.
Line remembered(Line line, const std::string& section)
{
    line.act = [act = std::move(line.act), section, id = line.id](std::function<void()> after) {
        s_asked = Asked{ section, id, rebuilds() };
        if (act) act(std::move(after));
    };
    return line;
}

void open(const Section& s, const std::string& focus = "")
{
    SettingsActivity::open({ .id = s.id, .title = s.title, .lines = s.lines ? s.lines() : Lines{}, .focus = focus, .closed = []() {
        if (s_asked && s_asked->before == rebuilds()) s_asked.reset();   // left as it was: nothing to come back to
    } });
}

// The short screen the language or the look was changed on, once the menu is
// made again: over it, on the same line.
void open_again(const std::vector<Section>& sections)
{
    const std::optional<Asked> asked = std::exchange(s_asked, std::nullopt);
    if (!asked || asked->before == rebuilds()) return;
    for (const Section& s : sections) {
        if (s.id != asked->section) continue;
        klog::debug("prefs", "every screen made again: back to '{}', {}", s.id, asked->line);
        aurore::sync([s, line = asked->line]() {
            // The menu's own line first, which B comes back to
            const auto stack = aurore::Application::getActivitiesStack();
            if (aurore::View* menu = stack.empty() ? nullptr : stack.back()->getContentView())
                if (aurore::View* from = menu->getView(s.id)) aurore::Application::giveFocus(from);
            open(s, line);
        });
    }
}

// The one line of a screen that would have no other, or the line that opens it.
Line in_menu(const Section& s)
{
    Lines  lines = s.lines ? s.lines() : Lines{};
    if (lines.size() != 1) return section(s);
    Line only = std::move(lines.front());
    if (s.applies) only.applies = [mine = std::move(only.applies), whole = s.applies]() { return whole() && (!mine || mine()); };
    return only;
}

std::string says(const std::function<std::string()>& what)
{
    return what ? what() : std::string();
}

Lines made(const std::function<Lines()>& lines)
{
    return lines ? lines() : Lines{};
}

std::string count(const Lines& lines)
{
    const settings_lines::Count c = settings_lines::switches(lines);
    return kit_text::str("prefs/count", c.on, c.total);
}

Section look_screen(const App& app)
{
    return { .id = ID_LOOK, .icon = "palette", .title = kit_text::str("prefs/appearance"),
             .lines = [app]() {
                 return Lines{ remembered(prefs_rows::appearance(), ID_LOOK), prefs_rows::palette(), prefs_rows::theme(), prefs_rows::effects(),
                               prefs_rows::festive(), prefs_rows::look_shared(app.hooks) };
             },
             .says = []() {
                 const Line look = prefs_rows::appearance();
                 return settings_lines::summary({ settings_lines::applies(look) ? look.value() : "", ui::theme_name(true) });
             } };
}

Section language_screen(const App& app)
{
    return { .id = ID_LANGUAGE, .icon = "globe", .title = kit_text::str("prefs/screen_language"),
             .lines = [app]() { return settings_lines::join({ remembered(prefs_rows::language(), ID_LANGUAGE) }, made(app.calendar)); },
             .says = [app]() { return settings_lines::summary({ ui::language_name(true), says(app.calendar_says) }); } };
}

Section start_screen(const App& app)
{
    return { .id = ID_START, .icon = "home", .title = kit_text::str("prefs/screen_start"),
             .lines = [app]() { return settings_lines::join(made(app.start), { prefs_rows::intro(app.hooks) }); },
             .says = [app]() {
                 const bool intro = app.hooks.intro && app.hooks.intro();
                 return settings_lines::summary({ says(app.start_says), kit_text::str(intro ? "prefs/intro_on" : "prefs/intro_off") });
             } };
}

Section controllers_screen()
{
    return { .id = ID_CONTROLLERS, .icon = "gamepad", .title = kit_text::str("prefs/screen_controllers"),
             .lines = []() { return Lines{ prefs_rows::controller_led(), prefs_rows::haptics(), prefs_rows::keep_awake() }; },
             .says = []() {
                 const auto&       cfg = kit_settings::get();
                 const std::string on = settings_lines::summary({ cfg.controller_led && !sys_platform_get_is_switch2() ? kit_text::str("prefs/light_short") : "",
                                                                  cfg.haptics ? kit_text::str("prefs/haptics_short") : "",
                                                                  cfg.keep_awake ? kit_text::str("prefs/awake_short") : "" });
                 return on.empty() ? kit_text::str("prefs/all_off") : on;
             } };
}

Section notices_screen(const App& app)
{
    const auto lines = [app]() {
        return settings_lines::join(made(app.notices), { prefs_rows::notices_remind(), prefs_rows::notices_others(), prefs_rows::support() });
    };
    return { .id = ID_NOTICES, .icon = "bell", .title = kit_text::str("prefs/screen_notices"), .lines = lines,
             .says = [lines]() { return count(lines()); } };
}

Section sidebar_screen(const App& app)
{
    return { .id = ID_SIDEBAR, .icon = "rail-auto", .title = aurore::getStr("cadran/prefs/rail"),
             .lines = [app]() {
                 return settings_lines::join({ settings_lines::value("pf_rail", "rail-auto", aurore::getStr("cadran/prefs/rail"), ui::rail_name, ui::pick_rail) },
                                             made(app.tabs));
             },
             .says = [app]() { return count(made(app.tabs)); },
             .applies = []() { return appearance::has_sidebar(aurore::Application::getProfileId()); } };
}

Section logs_screen()
{
    return { .id = ID_LOGS, .icon = "list", .title = kit_text::str("log/screen"),
             .lines = []() {
                 namespace log = log_prefs_flow;
                 Lines lines{
                     settings_lines::opens("pf_log_open", "list", kit_text::str("log/open"), {},
                                           []() { aurore::Application::pushActivity(new LogActivity(LogActivity::Source::App)); }),
                     settings_lines::value("pf_log_level", "list", kit_text::str("log/recorded"), []() { return log::level_label(log::level_index()); }, log::pick_level),
                     settings_lines::value("pf_log_max_kb", "save", kit_text::str("log/max_kb"), []() { return log::size_text(kit_settings::get().log_max_kb); }, log::pick_max_kb),
                     settings_lines::value("pf_log_keep_files", "folder", kit_text::str("log/keep_files"), []() { return std::to_string(kit_settings::get().log_keep_files); }, log::pick_keep_files),
                     settings_lines::value("pf_logs_keep", "folder", kit_text::str("log/reports_kept"), log::reports_kept, log::pick_reports_kept),
                     settings_lines::value("pf_logs_days", "calendar", kit_text::str("log/reports_days"), log::reports_days, log::pick_reports_days),
                     settings_lines::value("pf_logs_mb", "save", kit_text::str("log/reports_mb"), log::reports_mb, log::pick_reports_mb),
                 };
                 // Once for the journal's lines, once for the reports': on the first of each.
                 lines[1].help       = "kit/setting_help/log";
                 lines[1].help_title = kit_text::str("log/title");
                 lines[4].help       = "kit/setting_help/reports";
                 lines[4].help_arg   = paths::logs_dir();
                 return lines;
             },
             .says = []() { return log_prefs_flow::level_label(log_prefs_flow::level_index()); } };
}
}   // namespace

Lines menu(App app)
{
    const Section look = look_screen(app), language = language_screen(app), start = start_screen(app), controllers = controllers_screen(),
                  notices = notices_screen(app), sidebar = sidebar_screen(app);
    open_again({ look, language });
    return { in_menu(look), in_menu(language), prefs_rows::text_size(), prefs_rows::density(), in_menu(start), in_menu(controllers), in_menu(notices), in_menu(sidebar) };
}

void open_logs()
{
    open(logs_screen());
}

Line logs_line()
{
    return section(logs_screen());
}

Line section(Section s)
{
    Line line = settings_lines::opens(s.id, s.icon, s.title, s.says, [s]() { open(s); });
    line.applies = s.applies;
    return line;
}

}   // namespace prefs_screens
