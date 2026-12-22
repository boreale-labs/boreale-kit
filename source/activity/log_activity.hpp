// LogActivity — the journal as a terminal: one line per record
// ("12:00:05.042 D net took 12 ms"), small, the newest at the bottom, in a
// list that scrolls (a RecyclerFrame: only the lines on screen are built, so
// a thousand cost as few as ten). Two journals, one analyser (log_logic):
// the remote link's agent (when the app has one: ui::app_hooks; its file, and
// what the agent answers over IPC) and this run of the app (util/session_log's file).
// On top: the journal, the level shown (Error up to Verbose, Debug and
// Verbose only in developer mode), the module, what is recorded now
// (Preferences › Logs) and an export of what is shown (action/export_flow:
// CSV, JSON, XLSX or PDF, in exports/). A on a line says it whole. The lines
// are read when the screen opens and when a choice changes; with Live reading on they are read again
// every second and a half and the list follows the newest. One colour per
// level, the same in every app.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <memory>
#include <vector>

#include "action/log_logic.hpp"

class LogActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/log.xml");

    enum class Source
    {
        Agent,   // the remote link's agent
        App,     // this run of the app
        Both,    // the two on one timeline, each line badged with its source
    };
    explicit LogActivity(Source first = Source::Agent);

    void onContentAvailable() override;

  private:
    class Lines;   // the list's data source

    void reload();
    void refilter(bool say = true);
    void choose_search();
    void next_error();
    void share_shown();
    void toggle_live();
    void toggle_pause();
    std::vector<log_logic::Line> read_source(bool whole = false);
    void schedule_tick();
    void tick();
    void choose_source();
    void choose_level();
    void choose_module();
    void to_bottom();
    int  bottom_row();
    void export_shown();
    void show(size_t index);
    void update_cells();

    std::shared_ptr<bool> alive = std::make_shared<bool>(true);   // the screen is up, for what runs later

    Source source;
    int    level;
    std::string module;
    std::string search;   // "" for every line
    int         error_at = -1;   // the row last jumped to
    bool live;   // live reading
    bool paused = false;   // live reading held: new lines wait in `held`
    std::vector<log_logic::Line> held;
    int  pending = 0;      // lines that came while paused
    std::vector<log_logic::Line> all;     // oldest first
    std::vector<log_logic::Line> shown;   // what the list holds, oldest first
    std::vector<std::string>     modules;

    AURORE_BIND(aurore::DetailCell,  source_cell, "lg_source");
    AURORE_BIND(aurore::DetailCell,  level_cell,  "lg_level");
    AURORE_BIND(aurore::DetailCell,  module_cell, "lg_module");
    AURORE_BIND(aurore::DetailCell,  recorded_cell, "lg_recorded");
    AURORE_BIND(aurore::DetailCell,  search_cell, "lg_search");
    AURORE_BIND(aurore::DetailCell,  live_cell,   "lg_live");
    AURORE_BIND(aurore::DetailCell,  pause_cell,  "lg_pause");
    AURORE_BIND(aurore::DetailCell,  error_cell,  "lg_error");
    AURORE_BIND(aurore::DetailCell,  share_cell,  "lg_share");
    AURORE_BIND(aurore::DetailCell,  bottom_cell, "lg_bottom");
    AURORE_BIND(aurore::DetailCell,  export_cell, "lg_export");
    AURORE_BIND(aurore::Label,       count,       "lg_count");
    AURORE_BIND(aurore::Label,       counts,      "lg_counts");
    AURORE_BIND(aurore::RecyclerFrame, list,      "lg_list");
    AURORE_BIND(aurore::Label,       empty,       "lg_empty");
};
