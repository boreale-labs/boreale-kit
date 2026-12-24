// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/log_prefs_flow.hpp"

#include <aurore.hpp>
#include <utility>

#include "action/log_logic.hpp"
#include "bl_trace.h"
#include "action/log_prune_flow.hpp"
#include "action/log_settings_flow.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/app_hooks.hpp"
#include "ui/ui.hpp"
#include "view/download_progress.hpp"
#include "util/klog.hpp"

using namespace aurore::literals;

namespace log_prefs_flow
{

const int MAX_KB[5]     = { 256, 512, 1024, 1536, 2048 };
const int KEEP_FILES[5] = { 1, 2, 3, 5, 10 };

namespace
{
const char* const NAMES[] = { "error", "warn", "info", "debug", "verbose" };

// The transport library's lines (boreale-link: net, TLS, MQTT, HTTP, NTP, the
// console's readings) go to the session journal, at the level in effect.
void trace_sink(BlLogLevel level, const char* module, const char* text)
{
    klog::emit(bl_log_level_char(level), module, text);
}

std::string note_for(int index)
{
    return kit_text::str("log/level_notes/" + std::to_string(index));
}

const std::vector<int> REPORTS_KEPT = { 0, 5, 10, 20, 50 };
const std::vector<int> REPORTS_DAYS = { 0, 7, 30, 90, 365 };
const std::vector<int> REPORTS_MB   = { 0, 1, 5, 20 };

std::string kept_text(int n) { return n == 0 ? kit_text::str("log/reports_all") : kit_text::str("log/reports_n", n); }
std::string days_text(int n) { return n == 0 ? kit_text::str("log/reports_never") : kit_text::str("log/reports_days_n", n); }
std::string mb_text(int n) { return n == 0 ? kit_text::str("log/reports_no_limit") : kit_text::str("dev/size_mb", n); }

void pick_limit(const std::string& title, const std::vector<int>& values, int kit_settings::Settings::*field,
                std::string (*text)(int), std::function<void()> done)
{
    std::vector<std::string> labels;
    int selected = 0;
    for (size_t i = 0; i < values.size(); i++) {
        labels.push_back(text(values[i]));
        if (values[i] == kit_settings::get().*field) selected = (int)i;
    }
    ui::pick(title, labels, selected, [values, field, done](int i) {
        klog::info("logs", "reports kept: limit {} -> {}", kit_settings::get().*field, values[i]);
        kit_settings::get().*field = values[i];
        ui::save_config();
        log_prune_flow::run();
        if (done) done();
    });
}
}   // namespace

void apply()
{
    log_settings_flow::apply();
    bl_trace_set(trace_sink);
    bl_trace_level_set((BlLogLevel)level_index());
    auto& cfg = kit_settings::get();
    bool changed = false;
    std::string error;
    // The agent has no developer mode: it gets the level in effect.
    const auto& save_agent = ui::app_hooks::get().save_agent_log;
    if (!save_agent) return;
    if (!save_agent(level(), cfg.log_max_kb, cfg.log_keep_files, &changed, &error))
        klog::warn("logs", "agent.conf not updated: {}", error);
    else if (changed)
        klog::debug("logs", "agent journal set to {}, {} KB x {} files", level(), cfg.log_max_kb, cfg.log_keep_files);
}

std::string level()
{
    return log_settings_flow::level();
}

int level_index()
{
    const std::string name = level();
    for (int i = 0; i < 5; i++)
        if (name == NAMES[i]) return i;
    return log_logic::INFO;
}

std::string level_label(int index)
{
    return kit_text::str("log/levels/" + std::to_string(index));
}

std::string size_text(int kb)
{
    if (kb < 1024) return kit_text::str("log/size_kb", kb);
    if (kb % 1024 == 0) return kit_text::str("log/size_mb", kb / 1024);
    return kit_text::str("log/size_mb", DownloadProgress::mb_text((uint64_t)kb * 1024));
}

void pick_level(std::function<void()> done)
{
    // Error, Warning and Info; Debug and Verbose with developer mode.
    const size_t offered = log_settings_flow::levels().size();
    std::vector<std::string> labels, notes;
    for (size_t i = 0; i < offered; i++) {
        labels.push_back(level_label((int)i));
        notes.push_back(note_for((int)i));
    }
    ui::pick(kit_text::str("log/recorded"), labels, level_index(), [done](int i) {
        kit_settings::get().log_level = NAMES[i];
        ui::save_config();
        apply();
        klog::info("logs", "level set to {}", NAMES[i]);
        if (done) done();
    }, true, notes);
}

void pick_max_kb(std::function<void()> done)
{
    std::vector<std::string> labels;
    int selected = 1;
    for (size_t i = 0; i < 5; i++) {
        labels.push_back(size_text(MAX_KB[i]));
        if (MAX_KB[i] == kit_settings::get().log_max_kb) selected = (int)i;
    }
    ui::pick(kit_text::str("log/max_kb"), labels, selected, [done](int i) {
        kit_settings::get().log_max_kb = MAX_KB[i];
        ui::save_config();
        apply();
        if (done) done();
    });
}

void pick_keep_files(std::function<void()> done)
{
    std::vector<std::string> labels;
    int selected = 2;
    for (size_t i = 0; i < 5; i++) {
        labels.push_back(std::to_string(KEEP_FILES[i]));
        if (KEEP_FILES[i] == kit_settings::get().log_keep_files) selected = (int)i;
    }
    ui::pick(kit_text::str("log/keep_files"), labels, selected, [done](int i) {
        kit_settings::get().log_keep_files = KEEP_FILES[i];
        ui::save_config();
        apply();
        if (done) done();
    });
}

std::string reports_kept() { return kept_text(kit_settings::get().logs_keep); }
std::string reports_days() { return days_text(kit_settings::get().logs_keep_days); }
std::string reports_mb() { return mb_text(kit_settings::get().logs_keep_mb); }

void pick_reports_kept(std::function<void()> done)
{
    pick_limit(kit_text::str("log/reports_kept"), REPORTS_KEPT, &kit_settings::Settings::logs_keep, kept_text, std::move(done));
}

void pick_reports_days(std::function<void()> done)
{
    pick_limit(kit_text::str("log/reports_days"), REPORTS_DAYS, &kit_settings::Settings::logs_keep_days, days_text, std::move(done));
}

void pick_reports_mb(std::function<void()> done)
{
    pick_limit(kit_text::str("log/reports_mb"), REPORTS_MB, &kit_settings::Settings::logs_keep_mb, mb_text, std::move(done));
}

}   // namespace log_prefs_flow
