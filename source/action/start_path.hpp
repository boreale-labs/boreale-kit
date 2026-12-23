// start_path — the screens a first start or an update opens one after the
// other ("What's new", the choice of a look, the app's first steps), with a
// trail that says where one is in them (view/path_trail). Each screen closes
// as it does anywhere else; back on the main screen, the next one opens. A
// language or a theme changed on the way builds every screen again: the one
// that was open comes back.
//
// The app gives the steps that are due, once per start, after
// ui::claim_start_screen; a screen of the path adds trail() at its top.
// UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>
#include <vector>

namespace start_path
{

struct Step
{
    std::string id;      // for the journal
    std::string label;   // a key of the catalogs, read when the trail is built: "kit/prefs/appearance"
    std::function<aurore::Activity*()> make;
};

// Opens the first one, over the main screen. No step: nothing.
void run(std::vector<Step> steps);

// The screen open is done with, though it does not close by itself: what it
// changed builds every screen again (an appearance).
void done();

// Whether the path is not over: the screens built again meanwhile are the main
// one, whatever it was opened over (ui::hooks' shown_screen).
bool running();

// The trail for the screen being opened; null outside a path, and when the
// path is that screen alone.
aurore::View* trail();

}   // namespace start_path
