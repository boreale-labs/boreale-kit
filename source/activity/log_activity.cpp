// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/keys.hpp"
#include "activity/log_activity.hpp"

#include <algorithm>
#include <set>
#include <utility>

#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/export_flow.hpp"
#include "action/log_prefs_flow.hpp"
#include "action/upload_flow.hpp"
#include "app_id.h"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/app_hooks.hpp"
#include "ui/ui.hpp"
#include "util/log_files.hpp"
#include "util/log_tail.hpp"
#include "util/outgoing.hpp"
#include "util/paths.hpp"
#include "util/perf.hpp"
#include "util/session_log.hpp"

using namespace aurore::literals;

namespace
{
// What the screen reads at most, and what is built per row.
constexpr size_t MAX_LINES = 1500;
constexpr float  ROW_HEIGHT = 30;

// What a share of the whole file reads at most (a run's files: up to 10 parts
// of 2 MB under the logs' largest setting); the gist then keeps the newest
// 1 MB (log_upload::journal_parts).
constexpr size_t WHOLE_BYTES = 4 * 1024 * 1024;

// What was last chosen, kept while the app runs.
int  s_level = -1;      // -1: every level the screen offers (log_logic::default_view_level)
bool s_live  = false;   // live reading

// How often live reading looks for new lines.
constexpr int LIVE_MS = 1500;

// One colour per level, the same in every app: the level's letter in its
// own, the text in the same family (red for an error, amber for a warning,
// the plain ink for Info, quieter for Debug and Verbose).
const char* level_color(int level, bool alert)
{
    if (alert) return "cadran/coral";
    switch (level) {
        case log_logic::ERROR: return "cadran/coral";
        case log_logic::WARN: return "cadran/amber";
        case log_logic::INFO: return "cadran/text";
        case log_logic::DEBUG: return "cadran/text2";
        default: return "cadran/text3";
    }
}

const char* letter_color(int level, bool alert)
{
    if (alert) return "cadran/coral";
    switch (level) {
        case log_logic::ERROR: return "cadran/coral";
        case log_logic::WARN: return "cadran/amber";
        case log_logic::INFO: return "cadran/teal";
        case log_logic::DEBUG: return "cadran/blue";
        default: return "cadran/violet";
    }
}

// One line of the terminal: the time, the level's letter, the module, the text.
class LogCell : public aurore::RecyclerCell
{
  public:
    LogCell()
    {
        this->setFocusable(true);
        this->setAxis(aurore::Axis::ROW);
        this->setAlignItems(aurore::AlignItems::CENTER);
        this->setPadding(0, 10, 0, 10);
        this->setHeight(ROW_HEIGHT);   // not the list items' default
        this->growWithText();
        this->when   = piece(138, false);
        this->origin = piece(22, false);
        this->letter = piece(26, false);
        this->module = piece(110, false);
        this->text   = piece(0, true);
    }

    void set(const log_logic::Line& l)
    {
        const bool marker = log_logic::is_marker(l);
        const char* color = marker ? "cadran/violet" : level_color(l.level, l.alert);
        ui::set_visible(this->origin, l.origin != 0);
        this->origin->setText(l.origin ? std::string(1, l.origin) : std::string(" "));
        this->origin->setThemeColor("textColor", l.origin == 'A' ? "cadran/blue" : "cadran/teal");
        this->when->setText(l.time.empty() ? " " : l.time);
        this->when->setThemeColor("textColor", "cadran/text3");
        this->letter->setText(std::string(1, marker ? '*' : log_logic::level_char(l.level)));
        this->letter->setThemeColor("textColor", marker ? "cadran/violet" : letter_color(l.level, l.alert));
        this->module->setText(l.module.empty() ? " " : l.module);
        this->module->setThemeColor("textColor", "cadran/text2");
        this->text->setText(l.text.empty() ? " " : l.text);
        this->text->setThemeColor("textColor", color);
    }

    static aurore::RecyclerCell* create() { return new LogCell(); }

  private:
    aurore::Label* piece(float width, bool grow)
    {
        auto* label = new aurore::Label();
        label->setFontSize(17);
        label->setSingleLine(true);
        if (grow) {
            label->setGrow(1);
            label->setWidth(0);
        } else {
            label->setWidth(width);
            label->setShrink(0);
            label->setMarginRight(8);
        }
        this->addView(label);
        return label;
    }

    aurore::Label* when;
    aurore::Label* origin;
    aurore::Label* letter;
    aurore::Label* module;
    aurore::Label* text;
};

std::string source_label(LogActivity::Source s)
{
    return kit_text::str(std::string("log/sources/") + (s == LogActivity::Source::Agent ? "0" : s == LogActivity::Source::App ? "1" : "2"));
}

// The lines of this run's session file (or what memory holds when the card
// refused it), oldest first; the whole file with its rotated parts when `whole`
// (a share), else the last MAX_LINES.
std::vector<log_logic::Line> read_app(bool whole)
{
    session_log::flush();
    const std::string name = session_log::current_name();
    std::string text;
    if (!name.empty()) {
        const std::string path = paths::sessions_dir() + "/" + name;
        text = whole ? log_tail::read_all(path, WHOLE_BYTES, log_files::MAX_PARTS) : log_tail::read(path, MAX_LINES);
    }
    if (text.empty()) text = session_log::recent();
    std::vector<log_logic::Line> lines = log_logic::parse_text(text);
    // The run's start, as a marker on top of what this run wrote.
    if (!lines.empty() && !log_logic::is_marker(lines.front())) {
        log_logic::Line start;
        start.time = lines.front().time;
        start.module = "session";
        start.text = kit_text::str("log/session_start");
        lines.insert(lines.begin(), std::move(start));
    }
    return lines;
}

// The agent's file (its history) and what it answers now over IPC (the file
// lags by a few seconds), without the lines both hold.
std::vector<log_logic::Line> read_agent(bool whole)
{
    const auto& hooks = ui::app_hooks::get();
    std::vector<log_logic::Line> out;
    if (hooks.agent_log_file) {
        const std::string path = hooks.agent_log_file();
        out = log_logic::parse_text(whole ? log_tail::read_all(path, WHOLE_BYTES, log_files::MAX_PARTS)
                                          : log_tail::read(path, MAX_LINES));
    }
    std::set<std::string> known;
    for (size_t i = out.size() > 300 ? out.size() - 300 : 0; i < out.size(); i++) known.insert(log_logic::render(out[i]));
    if (hooks.agent_log_lines) {
        for (const std::string& raw : hooks.agent_log_lines()) {
            log_logic::Line l = log_logic::parse(raw);
            if (known.insert(log_logic::render(l)).second) out.push_back(std::move(l));
        }
    }
    return out;
}
}   // namespace

class LogActivity::Lines : public aurore::RecyclerDataSource
{
  public:
    explicit Lines(LogActivity* screen) : owner(screen) {}

    int numberOfRows(aurore::RecyclerFrame*, int) override { return (int)owner->shown.size(); }
    float heightForRow(aurore::RecyclerFrame*, aurore::IndexPath) override
    {
        return ROW_HEIGHT * std::max(1.0f, aurore::Application::getTextScale());
    }
    aurore::RecyclerCell* cellForRow(aurore::RecyclerFrame* recycler, aurore::IndexPath path) override
    {
        auto* cell = (LogCell*)recycler->dequeueReusableCell("line");
        cell->set(owner->shown[path.row]);
        return cell;
    }
    void didSelectRowAt(aurore::RecyclerFrame*, aurore::IndexPath path) override { owner->show((size_t)path.row); }

  private:
    LogActivity* owner;
};

std::vector<log_logic::Line> LogActivity::read_source(bool whole)
{
    switch (source) {
        case Source::Agent: return read_agent(whole);
        case Source::App: return read_app(whole);
        default: return log_logic::merge(read_agent(whole), 'A', read_app(whole), 'P');
    }
}

LogActivity::LogActivity(Source first)
    : source(ui::app_hooks::get().agent_log_file ? first : Source::App), level(s_level), live(s_live)
{
}

void LogActivity::onContentAvailable()
{
    perf::Timed open_timer("log: open screen");
    count->setSingleLine(true);
    counts->setSingleLine(true);
    empty->setSingleLine(false);
    if (level < 0) level = log_logic::default_view_level(app::dev_mode());
    list->estimatedRowHeight = ROW_HEIGHT;
    list->registerCell("line", LogCell::create);
    list->setDataSource(new Lines(this));

    // The agent's journal is there only for an app with a remote link agent.
    if (ui::app_hooks::get().agent_log_file)
        source_cell->registerClickAction([this](aurore::View*) { this->choose_source(); return true; });
    else
        ui::set_visible(source_cell.getView(), false);
    level_cell->registerClickAction([this](aurore::View*) { this->choose_level(); return true; });
    module_cell->registerClickAction([this](aurore::View*) { this->choose_module(); return true; });
    recorded_cell->registerClickAction([this](aurore::View*) {
        log_prefs_flow::pick_level([this]() { this->update_cells(); });
        return true;
    });
    search_cell->registerClickAction([this](aurore::View*) { this->choose_search(); return true; });
    error_cell->registerClickAction([this](aurore::View*) { this->next_error(); return true; });
    share_cell->registerClickAction([this](aurore::View*) { this->share_shown(); return true; });
    live_cell->registerClickAction([this](aurore::View*) { this->toggle_live(); return true; });
    pause_cell->registerClickAction([this](aurore::View*) { this->toggle_pause(); return true; });
    bottom_cell->registerClickAction([this](aurore::View*) { this->to_bottom(); return true; });
    export_cell->registerClickAction([this](aurore::View*) { this->export_shown(); return true; });
    // The controller's shortcuts, in the hints: the two filters on ZL (the
    // level) and ZR (the module), X reads the lines again (ui/keys).
    this->getContentView()->registerAction(kit_text::str("log/level"), keys::NEXT_FILTER, [this](aurore::View*) {
        this->choose_level();
        return true;
    });
    this->getContentView()->registerAction(kit_text::str("log/module"), keys::NEXT_SORT, [this](aurore::View*) {
        this->choose_module();
        return true;
    });
    this->getContentView()->registerAction(kit_text::str("log/refresh"), keys::REFRESH, [this](aurore::View*) {
        this->reload();
        return true;
    });
    // The controls as every list of the app: one card, an icon a line.
    if (auto* column = dynamic_cast<aurore::Box*>(this->getView("lg_head"))) {
        cadran::List(this->getContentView(), column)
            .apply({ { "lg_source", "server" }, { "lg_level", "eye" }, { "lg_search", "search" }, { "lg_module", "tag" },
                     { "lg_recorded", "pencil" }, { "lg_live", "activity" }, { "lg_pause", "pause" }, { "lg_bottom", "caret-down" },
                     { "lg_error", "alert" }, { "lg_export", "save" }, { "lg_share", "upload" } });
        // A narrow column: a long name goes on two lines rather than cut.
        for (aurore::DetailCell* cell : { source_cell.getView(), level_cell.getView(), search_cell.getView(), module_cell.getView(),
                                          recorded_cell.getView(), live_cell.getView(), pause_cell.getView(), bottom_cell.getView(),
                                          error_cell.getView(), export_cell.getView(), share_cell.getView() }) {
            cell->title->setSingleLine(false);
            cell->setMinHeight(aurore::dp(60));
            cell->setHeight(aurore::View::AUTO);
        }
    }
    this->reload();
    if (live) this->schedule_tick();
}

// Live reading: while it is on, the lines are read again every LIVE_MS and the
// new ones appended, the list following the newest (a terminal's tail -f).
void LogActivity::toggle_live()
{
    live = s_live = !live;
    if (!live && paused) toggle_pause();   // leaving live reading releases what was held
    update_cells();
    if (live) {
        this->reload();   // up to date at once, then the ticks
        this->schedule_tick();
    }
}

// Pause: the lines that come are counted, not shown, so what is being read
// stays where it is; resuming shows them and goes to the end.
void LogActivity::toggle_pause()
{
    if (!live) return;
    paused = !paused;
    if (!paused && pending > 0) {
        all = std::move(held);
        held.clear();
        modules = log_logic::modules(all);
        pending = 0;
        this->refilter(false);
        return;
    }
    pending = 0;
    held.clear();
    update_cells();
}

void LogActivity::schedule_tick()
{
    std::weak_ptr<bool> weak = this->alive;
    aurore::delay(LIVE_MS, [this, weak]() {
        if (weak.expired() || !this->live) return;
        this->tick();
        this->schedule_tick();
    });
}

void LogActivity::tick()
{
    std::vector<log_logic::Line> fresh = read_source();
    if (fresh.size() > MAX_LINES) fresh.erase(fresh.begin(), fresh.end() - (long)MAX_LINES);
    if (paused) {
        const int more = (int)fresh.size() - (int)all.size();
        if (more > 0 && more != pending) {
            pending = more;
            held = std::move(fresh);
            update_cells();
        }
        return;
    }
    // Nothing new: the same count and the same last line (a full ring slides,
    // so the count alone would not say).
    if (fresh.size() == all.size() &&
        (fresh.empty() || log_logic::render(fresh.back()) == log_logic::render(all.back())))
        return;
    all = std::move(fresh);
    modules = log_logic::modules(all);
    this->refilter(false);
}

void LogActivity::choose_search()
{
    ui::prompt_text(kit_text::str("log/search"), search, 60, [this](std::string text) {
        this->search = std::move(text);
        this->refilter(false);
    });
}

// The next error or alert below the row last jumped to (the first after the
// end), the list centred on it.
void LogActivity::next_error()
{
    const int n = (int)shown.size();
    for (int step = 1; step <= n; step++) {
        const int i = (error_at + step) % n;
        if (shown[(size_t)i].level == log_logic::ERROR || shown[(size_t)i].alert) {
            error_at = i;
            list->selectRowAt(aurore::IndexPath(0, i), false);
            return;
        }
    }
    ui::notify(kit_text::str("log/no_error"));
}

// A share as a secret gist (the same sign-in and confirmation as a report sent
// online), the lines as the journal writes them: what is shown (at most the
// last MAX_LINES, which a Verbose run fills in seconds), or the whole file read
// again from the SD card, through the screen's filters or at every level, and
// the previous run's when it ended with no end line (a crash, the console
// turned off), whose last lines are the ones that tell why.
void LogActivity::share_shown()
{
    session_log::Unfinished previous;
    const bool has_previous = session_log::unfinished(paths::sessions_dir(), session_log::current_name(), &previous);
    std::vector<std::string> labels = { kit_text::str("log/share_shown", (int)shown.size()),
                                        kit_text::str("log/share_whole_filtered"), kit_text::str("log/share_whole_all") };
    if (has_previous) labels.push_back(kit_text::str("log/share_previous"));
    const std::string previous_name = previous.name;
    ui::pick(kit_text::str("log/share_pick"), labels, 0, [this, previous_name](int i) {
        const std::string what = kit_text::str("log/share_what");
        if (i == 0) {
            if (this->shown.empty()) {
                ui::notify(kit_text::str("log/none_shown"));
                return;
            }
            std::string text;
            for (const log_logic::Line& l : this->shown) text += log_logic::render(l) + "\n";
            upload_flow::send_journal("journal", text, what);
            return;
        }
        log_logic::Filter f;
        f.max_level = log_logic::VERBOSE;
        std::vector<log_logic::Line> lines;
        std::string stem = "journal";
        if (i == 3) {
            // The previous run's file, with its rotated parts.
            const std::string base = paths::sessions_dir() + "/" + previous_name;
            lines = log_logic::parse_text(log_tail::read_all(base, WHOLE_BYTES, log_files::MAX_PARTS));
            stem = "journal_previous";
        } else {
            lines = this->read_source(true);
            if (i == 1) {
                f.max_level = level;
                f.module = module;
                f.search = search;
            }
        }
        size_t kept = 0;
        const std::string text = log_logic::render_lines(lines, f, &kept);
        aurore::Logger::info("journal: share {} of {} lines of the whole file", kept, lines.size());
        if (text.empty()) {
            ui::notify(kit_text::str("log/none_shown"));
            return;
        }
        upload_flow::send_journal(stem, text, what);
    });
}

void LogActivity::choose_source()
{
    const std::vector<std::string> labels = { source_label(Source::Agent), source_label(Source::App), source_label(Source::Both) };
    ui::pick(kit_text::str("log/source"), labels, (int)source, [this](int i) {
        this->source = i == 0 ? Source::Agent : i == 1 ? Source::App : Source::Both;
        this->paused = false;
        this->pending = 0;
        this->held.clear();
        this->module.clear();
        this->reload();
    });
}

void LogActivity::choose_level()
{
    // Debug and Verbose are offered in developer mode only.
    const int offered = app::dev_mode() ? 5 : 3;
    std::vector<std::string> labels;
    for (int i = 0; i < offered; i++) labels.push_back(log_prefs_flow::level_label(i));
    ui::pick(kit_text::str("log/level"), labels, std::min(level, offered - 1), [this](int i) {
        this->level = s_level = i;
        this->refilter();
    });
}

void LogActivity::choose_module()
{
    std::vector<std::string> labels = { kit_text::str("log/module_all") };
    int selected = 0;
    for (size_t i = 0; i < modules.size(); i++) {
        labels.push_back(modules[i]);
        if (modules[i] == module) selected = (int)i + 1;
    }
    ui::pick(kit_text::str("log/module"), labels, selected, [this](int i) {
        this->module = i == 0 ? std::string() : this->modules[(size_t)i - 1];
        this->refilter();
    });
}

int LogActivity::bottom_row()
{
    // The list centres the row it is given and then keeps the end of the
    // content in view; a row at the very end would leave the half above it
    // unbuilt. One half a window before the last puts the window right at the
    // end (the list is about 400 high; its own height once it has one).
    const float rows = (list->getHeight() > 0 ? list->getHeight() : 400.0f) / (ROW_HEIGHT * std::max(1.0f, aurore::Application::getTextScale()));
    const int last = (int)shown.size() - 1;
    return std::max(0, last - (int)(rows / 2) - 1);
}

void LogActivity::to_bottom()
{
    if (shown.empty()) return;
    const int row = bottom_row();
    list->selectRowAt(aurore::IndexPath(0, row), false);
    // A jump builds the rows below the one chosen only; once the frame is drawn
    // a short move the other way makes the list build those above it.
    std::weak_ptr<bool> weak = this->alive;
    aurore::sync([this, weak, row]() {
        if (weak.expired()) return;
        list->selectRowAt(aurore::IndexPath(0, std::max(0, row - 1)), false);
        list->selectRowAt(aurore::IndexPath(0, row), false);
    });
}

void LogActivity::show(size_t index)
{
    if (index >= shown.size()) return;
    const log_logic::Line& l = shown[index];
    std::string head = l.time.empty() ? std::string() : l.time + " · ";
    head += log_logic::level_name(l.level);
    if (!l.module.empty()) head += " · " + l.module;
    ui::info(head + "\n\n" + l.text);
}

void LogActivity::export_shown()
{
    if (this->shown.empty()) {
        ui::notify(kit_text::str("log/none_shown"));
        return;
    }
    std::string text;
    for (const log_logic::Line& l : this->shown) text += log_logic::render(l) + "\n";
    text = outgoing::clean(text);   // an export is made to be given
    table_export::Table t;
    t.title    = APP_NAME " — " + kit_text::str("log/title");
    t.subtitle = ui::now_stamp();
    t.sheet    = kit_text::str("log/title");
    t.columns  = {
        { "when", kit_text::str("log/when"), false },
        { "level", kit_text::str("log/level"), false },
        { "module", kit_text::str("log/module"), false },
        { "text", kit_text::str("log/details"), false },
    };
    for (const log_logic::Line& l : log_logic::with_texts(this->shown, text))
        t.rows.push_back({ l.time, log_logic::level_name(l.level), l.module, l.text });
    export_flow::choose("export journal", "journal", [t]() { return t; });
}

void LogActivity::reload()
{
    // Read once per opening or choice, not per frame: the agent's answer can
    // take a moment.
    {
        perf::Timed timed("log: read lines");
        all = read_source(false);
    }
    if (all.size() > MAX_LINES) all.erase(all.begin(), all.end() - (long)MAX_LINES);
    {
        perf::Timed timed("log: modules");
        modules = log_logic::modules(all);
    }
    if (!module.empty() && std::find(modules.begin(), modules.end(), module) == modules.end()) module.clear();
    this->refilter();
}

void LogActivity::refilter(bool say)
{
    log_logic::Filter f;
    f.max_level = level;
    f.module = module;
    f.search = search;
    shown.clear();
    error_at = -1;
    {
        perf::Timed timed("log: filter lines");
        for (const log_logic::Line& l : all)
            if (log_logic::matches(l, f)) shown.push_back(l);
    }
    update_cells();
    list->setDefaultCellFocus(aurore::IndexPath(0, bottom_row()));
    {
        perf::Timed timed("log: reload list");
        list->reloadData();
    }
    ui::set_visible(empty.getView(), shown.empty());
    empty->setText(all.empty() ? kit_text::str("log/empty") : kit_text::str("log/none_shown"));
    if (!shown.empty()) this->to_bottom();
    if (say) aurore::Logger::info("journal: {} of {} lines", shown.size(), all.size());
}

void LogActivity::update_cells()
{
    source_cell->setDetailText(source_label(source));
    level_cell->setDetailText(log_prefs_flow::level_label(level));
    module_cell->setDetailText(module.empty() ? kit_text::str("log/module_all") : module);
    recorded_cell->setDetailText(log_prefs_flow::level_label(log_prefs_flow::level_index()));
    live_cell->setDetailText(kit_text::str(live ? "log/on" : "log/off"));
    ui::set_visible(pause_cell.getView(), live);
    pause_cell->setDetailText(paused ? kit_text::str("log/paused", pending) : kit_text::str("log/following"));
    search_cell->setDetailText(search.empty() ? kit_text::str("log/search_none") : search);
    int errors = 0, warnings = 0;
    for (const log_logic::Line& l : all) {
        if (l.level == log_logic::ERROR || l.alert) errors++;
        else if (l.level == log_logic::WARN) warnings++;
    }
    count->setText(kit_text::str("log/count", (int)shown.size(), (int)all.size()));
    counts->setText(kit_text::str("log/counts", errors, warnings));
    counts->setThemeColor("textColor", errors ? "cadran/coral" : warnings ? "cadran/amber" : "cadran/text3");
}
