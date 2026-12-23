// Host tests for source/util/appearance.cpp: the choices offered (only the
// profiles Aurore has), the saved value read back, the profile handed to
// Aurore (the system's for "native"), and the journal's levels.
#include "check.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "util/appearance.hpp"
#include "util/klog.hpp"

static std::vector<char> g_levels;
static void sink(char level, const char*, const std::string&, std::time_t, int) { g_levels.push_back(level); }

int main()
{
    klog::install(sink, 4);   // Verbose

    // Normalizing: a good id is kept, anything else reads as "boreale".
    CHECK(appearance::normalize("native") == "native");
    CHECK(appearance::normalize("windows") == "windows");
    CHECK(appearance::normalize("") == "boreale");
    CHECK(appearance::normalize("Windows") == "boreale");
    CHECK(appearance::normalize("a b") == "boreale");
    CHECK(appearance::normalize(std::string(33, 'a')) == "boreale");
    CHECK(appearance::normalize(std::string(32, 'a')) == std::string(32, 'a'));

    // The system's profile: a desktop's, else a console's; the neutral one is none.
    CHECK(appearance::native_profile("gnome", "aurore") == "gnome");
    CHECK(appearance::native_profile("", "switch") == "switch");
    CHECK(appearance::native_profile("", "aurore") == "");
    CHECK(appearance::native_profile("", "") == "");

    // Choices: only profiles Aurore has.
    using Ids = std::vector<std::string>;
    const auto has = [](Ids ids) {
        return [ids](std::string_view id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    };
    CHECK((appearance::choices("", has({ "boreale", "switch" })) == Ids{ "boreale" }));
    CHECK((appearance::choices("switch", has({ "boreale", "switch" })) == Ids{ "boreale", "native" }));
    CHECK((appearance::choices("switch", has({ "boreale" })) == Ids{ "boreale" }));
    CHECK((appearance::choices("switch", has({ "boreale", "mosaique", "switch" })) == Ids{ "boreale", "mosaique", "native" }));

    // Those with a main screen of their own: only the ones the app has made, in its order.
    CHECK((appearance::choices("switch", has({ "boreale", "mosaique", "horizon", "switch" })) == Ids{ "boreale", "mosaique", "native" }));
    CHECK((appearance::choices("switch", has({ "boreale", "mosaique", "horizon", "switch" }), { "horizon" }) == Ids{ "boreale", "horizon", "native" }));
    CHECK((appearance::choices("", has({ "boreale", "mosaique", "horizon" }), { "mosaique", "horizon" }) == Ids{ "boreale", "mosaique", "horizon" }));
    CHECK((appearance::choices("", has({ "boreale", "mosaique" }), { "mosaique", "horizon" }) == Ids{ "boreale", "mosaique" }));
    CHECK((appearance::choices("", has({ "boreale", "mosaique", "horizon" }), {}) == Ids{ "boreale" }));

    // The one shown as chosen: "boreale" for one that is not offered.
    CHECK(appearance::selected("native", { "boreale", "native" }) == 1);
    CHECK(appearance::selected("mosaique", { "boreale", "native" }) == 0);
    CHECK(appearance::selected("", { "boreale", "native" }) == 0);

    // A sidebar: under every look but the two whose main screen is made otherwise.
    for (const char* id : { "boreale", "switch", "windows", "gnome", "" }) CHECK(appearance::has_sidebar(id));
    for (const char* id : { "mosaique", "horizon" }) CHECK(!appearance::has_sidebar(id));

    // The profile handed to Aurore.
    CHECK(appearance::profile_for("boreale", "windows") == "boreale");
    CHECK(appearance::profile_for("native", "switch") == "switch");
    CHECK(appearance::profile_for("native", "") == "boreale");
    CHECK(appearance::profile_for("mosaique", "switch") == "mosaique");
    CHECK(appearance::profile_for("mosaique", "switch", { "horizon" }) == "boreale");
    CHECK(appearance::profile_for("horizon", "switch") == "boreale");
    CHECK(appearance::profile_for("horizon", "switch", { "mosaique", "horizon" }) == "horizon");
    CHECK(appearance::profile_for("macos", "windows") == "macos");
    CHECK(appearance::profile_for("???", "windows") == "boreale");
    CHECK(appearance::profile_for("", "") == "boreale");

    // Every level but Error is used (nothing here fails).
    bool v = false, d = false, i = false, w = false;
    for (char c : g_levels) { v |= c == 'V'; d |= c == 'D'; i |= c == 'I'; w |= c == 'W'; }
    CHECK(v && d && i && w);
    return CHECK_DONE("appearance assertions passed");
}
