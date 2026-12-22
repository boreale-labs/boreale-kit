// Host tests for source/kit_settings.hpp: a fresh install's look has the
// visual effects "full", the rest of Aurore's defaults, and a value the app
// sets afterwards (a saved "auto") is left as it is.
#include "check.h"

#include "kit_settings.hpp"

int main()
{
    const kit_settings::Settings fresh;
    CHECK(fresh.look.effects == "full");
    CHECK(fresh.look.text_size == "auto" && fresh.look.density == "auto" && fresh.look.rail == "auto");
    CHECK(fresh.look.language == "system" && fresh.look.theme == "dark" && fresh.look.glow);

    // Preferences › Logs: a fresh install logs at Info, 512 KB a file, 3 older parts.
    CHECK(fresh.log_level == "info" && fresh.log_max_kb == 512 && fresh.log_keep_files == 3);
    CHECK(fresh.logs_keep == 20 && fresh.logs_keep_days == 0 && fresh.logs_keep_mb == 0);

    // An export proposes CSV until another format is picked.
    CHECK(fresh.export_format == 0);

    // Haptic feedback is off until the user turns it on.
    CHECK(!fresh.haptics);

    // Keep the console awake: off on a fresh install (the long jobs hold it on their own).
    CHECK(!fresh.keep_awake);

    // The bell: nothing read or ignored yet, an ignored warning counts again
    // after 30 days, the other homebrews' notices are listed.
    CHECK(fresh.notices_read.empty() && fresh.notices_acked.empty());
    CHECK(fresh.notices_ack_remind && fresh.notices_others);

    kit_settings::Settings saved;
    saved.look.effects = "auto";   // what an existing config.json holds
    CHECK(saved.look.effects == "auto");
    CHECK(kit_settings::default_look().effects == "full");
    return CHECK_DONE("kit_settings assertions passed");
}
