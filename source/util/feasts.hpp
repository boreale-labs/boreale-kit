// feasts — which feast a day is in, for the language of the console, and what the landscape of
// the look Horizon wears for it (view/horizon_feast draws it). The websites' own calendar
// (boreale-site, assets/feasts.js), rule for rule: a feast has a season, days before its own and
// a few after. Plain C++ so the host tests can run it (tests/feasts), against that calendar's
// answers for every day of three years.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace feasts
{

// The pieces of a feast. A name is that of a drawing: looks/horizon/img/feasts/<kind>_<name>_<theme>.png.
struct Feast
{
    bool trees     = false;   // the house's pines, snowed on and lit
    bool great     = false;   // the tallest one is the great tree, with its garlands and its star
    bool gifts     = false;   // at its foot
    bool town      = false;   // a town at the foot of the mountains, its windows lit
    bool guide     = false;   // the star the kings follow, in the moon's place
    bool fireworks = false;   // over the mountains
    bool lanterns  = false;   // carried by the lake
    bool bamboo    = false;   // the new year's, in Japan
    bool dragon    = false;
    bool rise      = false;   // lanterns let go into the sky
    bool bow       = false;   // a rainbow
    bool fire      = false;   // a great fire on the shore
    bool flies     = false;   // fireflies
    bool bats      = false;
    bool mist      = false;
    bool wings     = false;   // butterflies
    int  snow      = 0;       // how many times the usual flakes
    std::string moon = {};         // "full", "harvest", "rabbit", "great" (a larger one); "" none of its own
    std::string sky = {};          // who crosses the sky now and then
    std::string boat = {};         // what the boat brings
    std::string shore = {};        // what stands on the shore
    std::string fall = {};         // what falls: petals, leaves, confetti
    std::string stars = {};        // "true", "magpies": the Milky Way, and its bridge

    // Whether there is any.
    bool any() const { return *this != Feast{}; }
    bool operator==(const Feast&) const = default;
};

// That of a day (month 1 to 12), for a language of the console: "fr", "en-US", "zh-Hans"…
Feast feast(int year, int month, int day, const std::string& language);

// Easter Sunday, the Western one or the Orthodox one, as month * 100 + day of our calendar.
int easter(int year, bool orthodox);

}   // namespace feasts
