// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/log_settings_flow.hpp"

#include <aurore.hpp>
#include <aurore/core/hook_types.hpp>
#include <chrono>
#include <ctime>
#include <optional>
#include <string>

#include "action/log_logic.hpp"
#include "kit_app.hpp"
#include "kit_settings.hpp"
#include "util/klog.hpp"
#include "util/log_config.hpp"
#include "util/session_log.hpp"

namespace log_settings_flow
{

namespace
{
void to_journal(char level, const char* module, const std::string& text, std::time_t t, int ms)
{
    session_log::add(t, ms, level, module, text);
}

// Aurore's lines for the journal (Logger::addSink): the token lasts as long
// as the sink, and apply() replaces it when the level changes.
aurore::HookToken s_sink;

// Every toast's words, for a report that says "a message went by": Aurore
// says them itself at Verbose only. Not taken over, the toast is made; and not
// put in the bell, whose entries have an id, a level and an action that a
// toast has not (action/notices). For the whole run, whichever way it ends:
// detached, so no token is left to unplug from a list already destroyed.
void follow_toasts()
{
    static bool done = false;
    if (done) return;
    done = true;
    aurore::hooks().notice_sink.subscribe([](const aurore::Notice& notice) -> std::optional<bool> {
        klog::debug("toast", "{}", notice.text);
        return std::nullopt;
    }).detach();
}

char level_letter(aurore::LogLevel level)
{
    switch (level) {
        case aurore::LogLevel::LOG_ERROR:   return 'E';
        case aurore::LogLevel::LOG_WARNING: return 'W';
        case aurore::LogLevel::LOG_INFO:    return 'I';
        case aurore::LogLevel::LOG_DEBUG:   return 'D';
        case aurore::LogLevel::LOG_VERBOSE: return 'V';
    }
    return 'I';
}

void from_logger(aurore::Logger::TimePoint when, aurore::LogLevel level, const std::string& module, const std::string& line)
{
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(when.time_since_epoch()).count();
    // The module Aurore found, or the one the app registered for a multi-word
    // prefix ("session pause: "). This sink must not log (it would be called again).
    const log_logic::Routed r = log_logic::from_sink(level_letter(level), module, line);
    const std::time_t t = (std::time_t)(ms / 1000);
    if (r.module.empty()) session_log::add(t, (int)(ms % 1000), r.level, r.text);   // the text's own "<word>: ", if any
    else session_log::add(t, (int)(ms % 1000), r.level, r.module, r.text);
}
}   // namespace

void apply()
{
    auto& cfg = kit_settings::get();
    cfg.log_level = log_config::effective_level(cfg.log_level, app::dev_mode());
    const session_log::Config log = log_config::resolve(cfg.log_level, app::dev_mode(), cfg.log_max_kb, cfg.log_keep_files);
    cfg.log_max_kb = (int)log.max_kb;
    cfg.log_keep_files = (int)log.keep_files;
    session_log::configure(log);
    // Aurore refuses a debug or verbose line before formatting it: under the
    // threshold those calls cost a comparison.
    const int wanted = log_config::logger_level(log);
    // The kit's own lines (util/klog.hpp) take the same threshold.
    klog::install(to_journal, wanted);
    const aurore::LogLevel level = wanted == session_log::VERBOSE ? aurore::LogLevel::LOG_VERBOSE
                                   : wanted == session_log::DEBUG ? aurore::LogLevel::LOG_DEBUG
                                                                  : aurore::LogLevel::LOG_INFO;
    aurore::Logger::setLogLevel(level);
    // Aurore's own lines reach the journal through a sink of their own: it
    // takes the journal's level whatever the output's is, and every module.
    // The sink replaced here is unplugged by its token before the new one is
    // plugged, so a line is never written twice.
    s_sink.reset();
    s_sink = aurore::Logger::addSink("journal", { level, {} }, from_logger);
    follow_toasts();
}

std::vector<std::string> levels()
{
    return log_config::levels(app::dev_mode());
}

std::string level()
{
    return log_config::effective_level(kit_settings::get().log_level, app::dev_mode());
}

}   // namespace log_settings_flow
