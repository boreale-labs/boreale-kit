// kit_settings — the settings the kit reads and writes, the same in every
// app: an app's Config derives from Settings (so its own config.json code
// keeps its names) and gives the kit the one instance and the way to save it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore/cadran/ui/prefs.hpp>
#include <functional>
#include <string>
#include <vector>

namespace kit_settings
{

// The look a fresh install starts with: Aurore's defaults, but the visual
// effects "full" (Aurore's own default stays "auto", lighter on battery).
// Only what the app has not saved: a saved choice, "auto" included, is kept.
inline ui::Prefs default_look()
{
    ui::Prefs p;
    p.effects = "full";
    return p;
}

struct Settings
{
    // The look Aurore's Cadran draws (ui::use_prefs): the language, the theme
    // and its palette, the text size, the effects and the screens' glow.
    ui::Prefs   look = default_look();
    // Preferences › Seasonal decor: the garland, firs, snow and sleigh of the
    // holidays (ui/festive_overlay, kit text festive/setting). On by default;
    // off draws and says nothing of them, whatever the day.
    bool        festive = true;
    // Preferences › Appearance: the platform profile of Aurore the app wears
    // (util/appearance, action/appearance_flow): "aurore" (the app's own look,
    // the default) or "native" (the system's, when Aurore has one). An id of
    // a profile is kept as it is. Saved by the app; an unreadable value is "aurore".
    std::string appearance = "aurore";
    // Preferences › Controller light: the HOME light of a right Joy-Con or a
    // Pro Controller as a status (work, done, error, restart; core/led,
    // action/led_flow). Off until the console test shows it works everywhere.
    bool        controller_led = false;
    // Preferences › Haptic feedback: a short vibration of the controller for
    // a confirmation, a task done or an error (ui/haptics). Off by default.
    bool        haptics = false;
    std::string crypto = "auto";       // Developer › Encryption: auto, software or hardware (util/crypto_backend)
    // Preferences › Keep the console awake (util/keep_awake): the automatic
    // sleep stays off while the app runs. Off by default; long jobs hold it
    // on their own whatever this says.
    bool        keep_awake = false;
    bool        frame_stats = false;   // Developer › frame statistics (action/frame_stats_flow)
    // How an update is installed: "" (not chosen yet: asked on the first
    // update), "inplace" (the app downloads it and replaces itself), "auto",
    // "sphaira", "appstore", "manual".
    std::string update_via;
    bool        update_daily = false;  // check for updates at start-up, once a day
    // About › Entry in sphaira: the app's own entry in sphaira's GitHub menu
    // (util/sphaira_entry.hpp), kept up to date at start-up, removed when off.
    bool        sphaira_entry = true;
    std::string update_checked;        // "YYYY-MM-DD" of the last check, any kind
    // The latest release the last check found ("1.2.0"): a newer one than the
    // running version is offered at each start-up (action/update_flow) until
    // installed or postponed. update_snooze_version / _until: "Later" on that
    // screen, for that version until that day ("YYYY-MM-DD", 30 days at most).
    std::string update_latest;
    std::string update_snooze_version;
    std::string update_snooze_until;
    // Preferences › Logs. What is kept, each folder of logs/ on its own
    // (util/log_files.hpp; 0: no limit): the newest logs_keep files, those of
    // the last logs_keep_days days, the newest that fit in logs_keep_mb MB.
    int         logs_keep       = 20;
    int         logs_keep_days  = 0;
    int         logs_keep_mb    = 0;
    // The journal's level ("error", "warn", "info", "debug" or "verbose":
    // debug and verbose only while developer mode is on, else "info";
    // util/log_config) and its rotation: a
    // session file is cut at log_max_kb (256-2048) and log_keep_files older
    // parts (1-10) stay (util/session_log, action/log_settings_flow).
    std::string log_level       = "info";
    int         log_max_kb      = 512;
    int         log_keep_files  = 3;
    // The time server the network clock is measured against, and that the
    // agent follows (action/ntp_pick_flow): empty is the pool of the console's
    // region (util/ntp_servers). custom_servers: the ones the user saved.
    std::string ntp_server;
    std::vector<std::string> custom_servers;
    // The format an export was last written in (action/export_flow), selected
    // the next time: a table_export::Format (0 CSV, 1 JSON, 2 XLSX, 3 PDF).
    int         export_format = 0;
    std::string dev_builds_order = "newest";   // Install another build's pull requests: "newest" or "number"
    // The monthly "Support the app" reminder (off stays off, updates
    // included) and "What's new" once after each update (util/support.hpp).
    // support_reminded: "YYYY-MM-DD" of the last reminder (or of when the
    // month started); seen_version: the version whose "What's new" was handled.
    bool        support_reminder = true;
    std::string support_reminded;
    std::string seen_version;
    // The notification bell (action/notices). notices_read: the entries for
    // information marked as read ("id:hash of the text"); notices_acked: those
    // to do that the user ignores ("id:print:YYYY-MM-DD"); both the newest
    // last (notice_logic::tidy bounds them when the app reads its file).
    // notices_ack_remind: one ignored counts again after 30 days;
    // notices_others: the other Boréale homebrews' notices are listed and counted.
    std::vector<std::string> notices_read;
    std::vector<std::string> notices_acked;
    bool        notices_ack_remind = true;
    bool        notices_others     = true;
};

// The app's instance (its config::get()).
Settings& get();

// What ui::save_config writes: the app's settings as they are now, taken on
// the calling (UI) thread, returned as the call that writes them (on the
// write queue's thread; true when written). Empty when they cannot be saved
// at all (the app's previous file could not be moved aside).
std::function<bool()> snapshot();

}   // namespace kit_settings
