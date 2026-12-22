// ui::app_hooks — what the kit's screens and flows (ui/, view/, activity/,
// action/) ask of the app above them, besides what Aurore's Cadran asks
// (ui::hooks): the app fills this in once at start-up, before any screen
// opens. Each hook left empty does nothing (or answers nothing).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "action/log_logic.hpp"
#include "util/log_upload.hpp"
#include "util/update.hpp"

namespace ui::app_hooks
{

struct Hooks
{
    std::function<aurore::View*()>      make_dev_tab;           // Developer screen (help, diagnostics, developer mode), for a screen of its own
    std::function<void(const char* what, bool ok)> note_write;   // a write that failed, for the app to say
    std::function<void()>             mode_changed;           // what runs only in developer mode
    std::function<void()>             open_notices;           // the notification bell's list
    std::function<void()>             open_firmware_screen;   // the firmware screen, when the app has one
    std::function<bool()>             lock_screen_up;         // the app's lock screen is open (the title says so)

    // The key under "kit/error/" to say in place of `key` ("read_only"),
    // or "": an app that has another reason for it.
    std::function<std::string(const std::string& key)> error_key;

    // After each check for the app's own update, on the check's thread
    // (blocking is fine): the app may check more with it, the other
    // homebrews' releases for one. Unset: nothing more.
    std::function<void(const update::Result&)> update_checked;

    // Before replacing the running .nro (an update, another build, going
    // back) or, with `hand_over`, before leaving for another store that
    // does it: false stops it, the app having said why (a PIN to enter…).
    // Unset: allowed.
    std::function<bool(bool hand_over)> may_replace_self;

    // Next to the app's own update check (update_flow::check_now) and
    // start-up check: what else the app looks up at the same time (the system
    // update, other homebrews). Unset: nothing more.
    std::function<void()> also_check;
    std::function<void()> also_at_start;

    // Before the patch report is read (once per run): the app prepares what it
    // reads (the simulated SD card's files). Unset: nothing.
    std::function<void()> before_patch_report;

    // The files an app adds to the diagnostic report it sends (name, text):
    // called on the UI thread, it returns what then runs on the worker thread.
    // They are cleaned with the rest: what only the app knows how to find goes
    // to outgoing::add_words() or add_rule() (util/outgoing.hpp).
    // Unset: none.
    using ReportFiles = std::vector<log_upload::Part>;
    std::function<std::function<ReportFiles()>()> report_files;

    // The app's icon folder (the cache it keeps, BlCache), for the "caches"
    // section of the diagnostic report in developer mode: the number of files
    // and their bytes, false when it cannot say. Called on the UI thread, once
    // per report. Unset: the section says the app gives none.
    std::function<bool(uint64_t* files, uint64_t* bytes)> icon_cache_stats;

    // The journal screen (activity/log_activity): an app with a remote link
    // agent gives the agent's journal file ("config/…/agent.log", its older
    // parts are next to it: util/log_tail), so the screen offers it beside the
    // app's own, and writes the level and the rotation into the agent's
    // settings (`changed` says whether the file changed); an app that can
    // export a table gives the lines shown. Unset: the app's journal only,
    // nothing written for an agent, and the screen's export is a text file
    // in the exports folder. The lines given to export_log are cleaned
    // already (util/outgoing).
    std::function<std::string()> agent_log_file;
    std::function<std::vector<std::string>()> agent_log_lines;   // what the agent answers now over IPC (the file lags)
    std::function<bool(const std::string& level, int max_kb, int keep_files, bool* changed, std::string* error)>
                                                   save_agent_log;
    std::function<void(const std::vector<log_logic::Line>& shown)> export_log;

    // The agent's time server (agent.conf's ntp_server) made `host`: called on
    // the write queue's thread (action/ntp_pick_flow), the app reads the file,
    // leaves it alone when it already says `host` (`changed` false) or was
    // written by a newer version, and writes it otherwise. False with `error`
    // when it could not. Unset: the agent keeps its own server.
    std::function<bool(const std::string& host, bool* changed, std::string* error)> save_agent_ntp;

    // News for the app's notifications, when it has some: `id` names the
    // entry (set again: replaced), `action` is its button (`button` its
    // label; nullptr: none). Unset: nothing is kept.
    // `action_needed`: the entry asks for something to be done (not only news).
    std::function<void(const std::string& id, const std::string& title, const std::string& text,
                       const std::string& button, std::function<void()> action, bool action_needed)>
                                                   notice_set;
    std::function<void(const std::string& id)> notice_clear;
};

// The one set, filled in at start-up.
Hooks& get();

}   // namespace ui::app_hooks
