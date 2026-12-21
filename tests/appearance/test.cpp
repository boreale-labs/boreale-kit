// Host tests for source/util/appearance.cpp: the choices offered, the saved
// value read back, the profile handed to Aurore (the neutral one forced, the
// system's for "native", none on a console), and the journal's levels.
#include "check.h"

#include <string>
#include <vector>

#include "kit_settings.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"

static std::vector<char> g_levels;
static void sink(char level, const char*, const std::string&, std::time_t, int) { g_levels.push_back(level); }

int main()
{
    klog::install(sink, 4);   // Verbose

    // A fresh install wears the app's own look.
    const kit_settings::Settings fresh;
    CHECK(fresh.appearance == "aurore");

    // Normalizing: a good id is kept, anything else reads as "aurore".
    CHECK(appearance::normalize("native") == "native");
    CHECK(appearance::normalize("windows") == "windows");
    CHECK(appearance::normalize("") == "aurore");
    CHECK(appearance::normalize("Windows") == "aurore");
    CHECK(appearance::normalize("a b") == "aurore");
    CHECK(appearance::normalize(std::string(33, 'a')) == "aurore");
    CHECK(appearance::normalize(std::string(32, 'a')) == std::string(32, 'a'));

    // Choices: "native" only where the system has a profile.
    CHECK((appearance::choices("") == std::vector<std::string>{ "aurore" }));
    CHECK((appearance::choices("gnome") == std::vector<std::string>{ "aurore", "native" }));

    // The profile handed to Aurore.
    CHECK(appearance::profile_for("aurore", "windows") == "aurore");
    CHECK(appearance::profile_for("native", "windows") == "windows");
    CHECK(appearance::profile_for("native", "") == "aurore");
    CHECK(appearance::profile_for("macos", "windows") == "macos");
    CHECK(appearance::profile_for("???", "windows") == "aurore");
    CHECK(appearance::profile_for("", "") == "aurore");

    // Every level but Error is used (nothing here fails).
    bool v = false, d = false, i = false, w = false;
    for (char c : g_levels) { v |= c == 'V'; d |= c == 'D'; i |= c == 'I'; w |= c == 'W'; }
    CHECK(v && d && i && w);
    return CHECK_DONE("appearance assertions passed");
}
