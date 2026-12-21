// Host tests for source/action/screen_name_logic.cpp: the screen names of the frame statistics.
#include "check.h"

#include "action/screen_name_logic.hpp"

using screen_name_logic::activity_screen;

int main()
{
    CHECK(activity_screen("LogActivity") == "activity/log");
    CHECK(activity_screen("boreale::LogActivity") == "activity/log");
    CHECK(activity_screen("CadranChildActivity") == "activity/cadran_child");
    CHECK(activity_screen("GamesActivity") == "activity/games");
    CHECK(activity_screen("ns::inner::PlayTimerPerdayActivity") == "activity/play_timer_perday");
    CHECK(activity_screen("HAUpdateActivity") == "activity/ha_update");
    CHECK(activity_screen("Foo") == "activity/foo");          // no suffix: kept as is
    CHECK(activity_screen("Activity") == "activity/activity"); // the suffix alone is the name

    return CHECK_DONE("screen_name_logic tests passed");
}
