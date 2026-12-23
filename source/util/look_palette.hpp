// look_palette — which palettes go with each appearance (util/appearance), in
// one table: the palette a look starts with, and whether it takes one that
// brings a picture of its own behind the screens. Changing the appearance
// keeps the palette each one had (`kit/palette/<appearance>` of look_extra):
// back to a look, its palette is back too.
// Pure: what a palette file holds is asked through HasPicture. Host-tested
// (tests/look_palette).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <string_view>

#include <aurore/cadran/ui/prefs.hpp>

#include "util/appearance.hpp"

namespace look_palette
{

// The palette Landscape (looks/landscape) as Aurore lists it from an app's resources.
inline constexpr const char* LANDSCAPE = "@res/themes/landscape/theme.theme";
// The colours of the look itself: no palette file (ui::Prefs::theme_file).
inline constexpr const char* OWN = "";

struct Rule
{
    const char* look;
    const char* palette;    // the one it starts with
    bool        pictures;   // takes a palette with a picture behind the screens
};

// Every appearance offered has its line. An id that is not here (a developer's
// profile) starts with its own colours and takes any palette.
inline constexpr Rule RULES[] = {
    { appearance::BOREALE,  LANDSCAPE, true },
    { appearance::MOSAIQUE, LANDSCAPE, true },    // its landscape is then the palette's
    { appearance::HORIZON,  OWN,       false },   // its shore carries the data: no other picture under it
    { appearance::NATIVE,   OWN,       false },   // the system's screens have none
};

const Rule& rule(std::string_view look);

// Whether a palette file brings a picture behind the screens.
using HasPicture = std::function<bool(const std::string& file)>;

bool fits(std::string_view look, const std::string& file, const HasPicture& has_picture);

// From the appearance `from` to `to`: the palette in use is kept for `from`,
// and theme_file becomes the one `to` had last, else the one it starts with;
// one that no longer fits is replaced by that one as well.
void change(ui::Prefs& look, const std::string& from, const std::string& to, const HasPicture& has_picture);

// At start-up: a palette saved that does not go with the appearance worn gives
// way to the one that look starts with, and is kept for "boreale", which takes
// it. True when it changed something (to save).
bool settle(ui::Prefs& look, const std::string& worn, const HasPicture& has_picture);

}   // namespace look_palette
