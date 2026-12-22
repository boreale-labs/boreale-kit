// The general preferences every app shows, in two blocks the app strings
// together with its own rows: "App" (language, theme, palette, text size,
// visual effects, appearance (where Aurore has another one to offer), the look shared with the other Boréale homebrews) and the
// start-up and reminder switches (intro, seasonal decor, controller light, the monthly support
// reminder); and the notification bell's two switches, for the app's own "Notifications". The same words, order and ids in every app: the app puts its own
// rows (start tab, week start, sidebar) between the two.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>

namespace prefs_rows
{

inline constexpr const char* ID_LANGUAGE  = "pf_language";
inline constexpr const char* ID_THEME     = "pf_theme";
inline constexpr const char* ID_PALETTE   = "pf_palette";
inline constexpr const char* ID_TEXT_SIZE = "pf_text_size";
inline constexpr const char* ID_EFFECTS   = "pf_effects";
inline constexpr const char* ID_APPEARANCE = "pf_appearance";
inline constexpr const char* ID_LOOK      = "pf_look_shared";
inline constexpr const char* ID_INTRO     = "pf_intro";
inline constexpr const char* ID_FESTIVE   = "pf_festive";
inline constexpr const char* ID_LED       = "pf_controller_led";
inline constexpr const char* ID_HAPTICS   = "pf_haptics";
inline constexpr const char* ID_SUPPORT   = "pf_support_reminder";
inline constexpr const char* ID_AWAKE     = "pf_keep_awake";
inline constexpr const char* ID_NOTICES_REMIND = "pf_notices_ack_remind";
inline constexpr const char* ID_NOTICES_OTHERS = "pf_notices_others";

struct Icon
{
    const char* id;
    const char* icon;
};
// The four pickers as tiles (cadran::List::tiles), the rest as lines (apply).
inline constexpr Icon TILES[] = { { ID_LANGUAGE, "language" }, { ID_THEME, "contrast" }, { ID_PALETTE, "palette" },
                                  { ID_TEXT_SIZE, "eye" } };
inline constexpr Icon ICONS[] = { { ID_EFFECTS, "sparkle" }, { ID_APPEARANCE, "palette" }, { ID_LOOK, "palette" }, { ID_INTRO, "bolt" },
                                  { ID_FESTIVE, "sparkle" }, { ID_HAPTICS, "bolt" }, { ID_LED, "bolt" }, { ID_SUPPORT, "heart" },
                                  { ID_AWAKE, "bolt" }, { ID_NOTICES_REMIND, "alert" }, { ID_NOTICES_OTHERS, "list" } };

// Two switches live in the app's own settings.
struct Hooks
{
    std::function<bool()>     intro;                // show the intro (LoadingActivity::INTRO_US)
    std::function<void(bool)> set_intro;
    std::function<bool()>     look_shared;          // the look shared with the other homebrews
    std::function<void(bool)> set_look_shared;      // saved with the look (ui::save_prefs)
};

class Rows
{
  public:
    explicit Rows(Hooks hooks);

    // Header "App", language, theme, palette, text size, effects, shared look.
    void add_look(aurore::Box* column);
    // Intro, seasonal decor, controller light, the monthly support reminder, keep the console awake.
    void add_reminders(aurore::Box* column);
    // The notification bell's (action/notices), under the app's own header and
    // the kinds of entries it lets turn off: an ignored warning counted again
    // after 30 days, the other homebrews' notices listed and counted.
    void add_notices(aurore::Box* column);

    // Reads the settings again; `then` (the screen's own refresh) runs after
    // a picker changed something.
    void refresh();
    void set_on_change(std::function<void()> then) { this->on_change = std::move(then); }

  private:
    Hooks                 hooks;
    std::function<void()> on_change;
    aurore::DetailCell*   language = nullptr;
    aurore::DetailCell*   theme = nullptr;
    aurore::DetailCell*   palette = nullptr;
    aurore::DetailCell*   text_size = nullptr;
    aurore::DetailCell*   effects = nullptr;
    aurore::DetailCell*   appearance = nullptr;   // only where the system has a profile of its own
    aurore::BooleanCell*  look_shared = nullptr;
    aurore::BooleanCell*  intro = nullptr;
    aurore::BooleanCell*  festive = nullptr;
    aurore::BooleanCell*  controller_led = nullptr;
    aurore::BooleanCell*  haptics = nullptr;
    aurore::BooleanCell*  support = nullptr;
    aurore::BooleanCell*  awake = nullptr;
    aurore::BooleanCell*  notices_remind = nullptr;
    aurore::BooleanCell*  notices_others = nullptr;
};

}   // namespace prefs_rows
