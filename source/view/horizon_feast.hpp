// horizon_feast — what the landscape of the look Horizon wears on a feast (util/feasts says
// which): the websites' holiday scenery, their own drawings. A feast is in the place itself:
// snow, a town lit under the mountains, the great tree beside the house, a boat and what it
// brings, someone who crosses the sky. Nothing is over a text nor over the interface: it is
// all drawn by view/horizon_scene, behind what a screen writes. In this look it takes the
// place of ui/festive_overlay's garland, frieze and sleigh.
//
// The pictures are those of one feast and one theme (looks/horizon/img/feasts, made by
// tools/look_feasts.py), decoded off the UI thread and freed with the feast; none in applet mode
// nor over a theme's own picture. What moves does so while the console is used and motion is
// allowed (the visual effects), and rests where it is otherwise.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

#include "util/feasts.hpp"

namespace horizon_feast
{

// Once at start-up: ui::festive_install() does it.
void install();

// Whether the feasts are the landscape's now, and nothing is drawn over the screens: the look
// is in use. UI or render thread, like the rest.
bool in_place();

// Today's, the switch on and the look in use; nullptr: none.
const feasts::Feast* now();

// Where a landscape is on the screen, and what is on it.
struct Place
{
    enum class Kind
    {
        HOUSE,     // the house at the end of the shore: all of the feast
        MIDDLE,    // the house in the middle, the words over it: the sky stays theirs
        FIGURES,   // what a screen draws stands on the shore: the snow alone
        PICTURE,   // the app's picture for a sky: a figure at the end of the shore, with the great tree
    };
    Kind  kind = Kind::FIGURES;
    float x = 0, y = 0, width = 0, height = 0;
    float shore = 0;   // down the window
    float alpha = 1;
};

// The feast over a landscape already drawn, under all that a screen lays on it.
void draw(NVGcontext* vg, const Place& place);

// The great tree in the drawing of the house, its foot at `x` on the ground, `size` of its
// height; `below`, its reflection. False: no such tree today, or not read yet.
bool draw_tree(NVGcontext* vg, float x, float size, bool below);

}   // namespace horizon_feast
