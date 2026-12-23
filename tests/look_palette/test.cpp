// Host tests for source/util/look_palette: every appearance's line of the
// table, the palette kept for each when it changes, and one saved that does
// not go with the appearance worn.
#include "check.h"

#include <string>

#include "util/look_palette.hpp"

using namespace look_palette;

static bool has_picture(const std::string& file) { return file.find("photo") != std::string::npos; }

int main()
{
    // Each look: what it starts with goes with it; its own colours and a plain palette always do.
    for (const char* look : { appearance::BOREALE, appearance::MOSAIQUE, appearance::HORIZON, appearance::NATIVE }) {
        CHECK(std::string(rule(look).look) == look);
        CHECK(fits(look, rule(look).palette, has_picture));
        CHECK(fits(look, OWN, has_picture) && fits(look, "builtin:nord", has_picture));
    }
    CHECK(rule("boreale").palette == std::string(LANDSCAPE) && rule("mosaique").palette == std::string(LANDSCAPE));
    CHECK(rule("horizon").palette == std::string(OWN) && rule("native").palette == std::string(OWN));
    for (const char* look : { "boreale", "mosaique", "windows" })
        CHECK(fits(look, LANDSCAPE, has_picture) && fits(look, "photo.theme", has_picture));
    for (const char* look : { "horizon", "native" })
        CHECK(!fits(look, LANDSCAPE, has_picture) && !fits(look, "photo.theme", has_picture));

    // A new install: Horizon in its colours, then the two others over the landscape.
    {
        ui::Prefs look;
        change(look, "horizon", "boreale", has_picture);
        CHECK(look.theme_file == LANDSCAPE);
        change(look, "boreale", "mosaique", has_picture);
        CHECK(look.theme_file == LANDSCAPE);
        change(look, "mosaique", "horizon", has_picture);
        CHECK(look.theme_file.empty());
        change(look, "horizon", "native", has_picture);
        CHECK(look.theme_file.empty());
    }

    // Each keeps its own, the plain colours of someone who had them included.
    {
        ui::Prefs look;
        change(look, "boreale", "horizon", has_picture);
        look.theme_file = "builtin:nord";
        change(look, "horizon", "boreale", has_picture);
        CHECK(look.theme_file.empty());
        look.theme_file = "photo.theme";
        change(look, "boreale", "horizon", has_picture);
        CHECK(look.theme_file == "builtin:nord");
        change(look, "horizon", "horizon", has_picture);
        CHECK(look.theme_file == "builtin:nord");
        change(look, "horizon", "boreale", has_picture);
        CHECK(look.theme_file == "photo.theme");
    }

    // One kept that has a picture since: the look's own start.
    {
        ui::Prefs look;
        look.extra["kit/palette/horizon"] = "photo.theme";
        change(look, "boreale", "horizon", has_picture);
        CHECK(look.theme_file.empty());
    }

    // Saved together before the table: replaced once, kept for "boreale".
    {
        ui::Prefs look;
        look.theme_file = LANDSCAPE;
        CHECK(!settle(look, "boreale", has_picture) && look.theme_file == LANDSCAPE);
        CHECK(settle(look, "horizon", has_picture) && look.theme_file.empty());
        CHECK(!settle(look, "horizon", has_picture));
        change(look, "horizon", "boreale", has_picture);
        CHECK(look.theme_file == LANDSCAPE);
    }

    // A newer version's settings: nothing kept in them.
    {
        ui::Prefs look;
        look.extra_locked = true;
        look.theme_file   = LANDSCAPE;
        change(look, "boreale", "horizon", has_picture);
        CHECK(look.theme_file.empty() && look.extra.empty());
    }
    return CHECK_DONE("look_palette assertions passed");
}
