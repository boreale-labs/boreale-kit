// The "Developer" lines every app shows once developer mode is on, in
// blocks the app strings together with its own: the two modes (developer,
// read-only), the reports (the diagnostic report, clearing the cache and the
// logs), the measures (frame statistics, the background glow, encryption) and
// the build to install. The same words, order and ids in every app.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <memory>
#include <string>

namespace dev_rows
{

// What each app does its own way.
struct Hooks
{
    // Developer mode saved on or off, for every Boréale app
    // (util/developer_mode; the app says if it could not save).
    std::function<void(bool on)> set_dev_mode;
    std::function<void(bool on)> set_read_only;
    // After developer mode was turned off here (a screen only for the mode
    // goes back to About). Unset: nothing.
    std::function<void()> dev_mode_off;
    // Leaving read-only mode: the app asks its own way (a firmware warning)
    // and runs `allow` on yes. Unset: the kit's confirmation.
    std::function<void(std::function<void()> allow)> confirm_read_only_off;
    // The version the build reading shows (the next one for a development
    // build, say). Unset: app::version().
    std::function<std::string()> display_version;
    // The pull request this build is the release candidate of, 0 when it is
    // not one. Unset: not one.
    std::function<int()> release_pr;
};

inline constexpr const char* ID_MODE         = "dv_mode";
inline constexpr const char* ID_READ_ONLY    = "dv_read_only";
inline constexpr const char* ID_REPORT       = "dv_report";
inline constexpr const char* ID_CLEAR_CACHE  = "dv_clear_cache";
inline constexpr const char* ID_CLEAR_LOGS   = "dv_clear_logs";
inline constexpr const char* ID_FRAME_STATS  = "dv_frame_stats";
inline constexpr const char* ID_GLOW         = "dv_glow";
inline constexpr const char* ID_CRYPTO       = "dv_crypto";
inline constexpr const char* ID_CRYPTO_BENCH = "dv_crypto_bench";
inline constexpr const char* ID_BUILD        = "dv_build";
inline constexpr const char* ID_BUILD_ID     = "dv_build_id";

struct Icon
{
    const char* id;
    const char* icon;
};
inline constexpr Icon ICONS[] = { { ID_MODE, "code" }, { ID_READ_ONLY, "eye" }, { ID_REPORT, "file" },
                                  { ID_CLEAR_CACHE, "trash" }, { ID_CLEAR_LOGS, "trash" },
                                  { ID_FRAME_STATS, "activity" }, { ID_GLOW, "sparkle" },
                                  { ID_CRYPTO, "lock" }, { ID_CRYPTO_BENCH, "activity" }, { ID_BUILD, "download" },
                                  { ID_BUILD_ID, "info" } };

// The screen's lines: kept by the app between `add_*` and its refresh.
class Rows
{
  public:
    explicit Rows(Hooks hooks);

    // "Developer": header, the two switches (turning one off asks first).
    void add_modes(aurore::Box* column);
    // "Reports": the diagnostic report, clear the cache, delete the logs.
    void add_reports(aurore::Box* column);
    // "Measures": frame statistics (with its note and last line), glow,
    // encryption and its benchmark.
    void add_measures(aurore::Box* column);
    // Install a development build.
    void add_build(aurore::Box* column);
    // "Build": the version, the commit and, for a release candidate, its pull
    // request, as a reading (not a line). Made here, or the app's own cell
    // (a tile of its list) given to `bind_build_reading`; `refresh` writes it.
    aurore::DetailCell* add_build_reading(aurore::Box* column);
    void                bind_build_reading(aurore::DetailCell* cell);
    // Its title ("Build") and its text ("1.4.0 · 1a2b3c4", then the release
    // candidate's pull request when it is one).
    static std::string build_title();
    std::string        build_text() const;

    // Reads the settings again.
    void refresh();

  private:
    void update_frame_stats();

    Hooks                 hooks;
    aurore::Header*       header = nullptr;
    aurore::BooleanCell*  mode = nullptr;
    aurore::BooleanCell*  read_only = nullptr;
    aurore::BooleanCell*  frame_stats = nullptr;
    aurore::Label*        frame_stats_note = nullptr;
    aurore::Label*        frame_stats_last = nullptr;
    aurore::BooleanCell*  glow = nullptr;
    aurore::DetailCell*   crypto = nullptr;
    aurore::DetailCell*   build_reading = nullptr;
    aurore::RepeatingTimer stats_timer;   // the frame statistics' last line, every second while they run
};

}   // namespace dev_rows
