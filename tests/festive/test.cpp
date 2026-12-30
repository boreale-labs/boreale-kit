// Host tests for source/util/festive.cpp: the days the decor is on, the
// chase of the garland's lights and the firs' heights.
#include "check.h"

#include "util/festive.hpp"

static void test_days()
{
    CHECK(festive::is_christmas(12, 1) && festive::is_christmas(12, 24) && festive::is_christmas(12, 28));
    CHECK(!festive::is_christmas(11, 30) && !festive::is_christmas(12, 29) && !festive::is_christmas(12, 31));
    CHECK(!festive::is_christmas(1, 5) && !festive::is_christmas(6, 15));
}

static void test_greeting()
{
    CHECK(festive::is_greeting_day(12, 24) && festive::is_greeting_day(12, 25) && festive::is_greeting_day(12, 26));
    CHECK(!festive::is_greeting_day(12, 23) && !festive::is_greeting_day(12, 27) && !festive::is_greeting_day(11, 25));
    CHECK(festive::day_key(2026, 12, 5) == "2026-12-05");
    // Once a day: due until that day is kept, due again the next greeting day
    CHECK(festive::greeting_due(2026, 12, 24, ""));
    CHECK(!festive::greeting_due(2026, 12, 24, "2026-12-24"));
    CHECK(festive::greeting_due(2026, 12, 25, "2026-12-24"));
    CHECK(!festive::greeting_due(2026, 12, 23, "") && !festive::greeting_due(2026, 12, 27, ""));
    CHECK(festive::greeting_due(2027, 12, 24, "2026-12-24"));   // the next year
}

static void test_lights()
{
    // Steady when motion is not allowed
    for (int i = 0; i < 12; i++)
        CHECK(festive::bulb_light(i, 3.7, false) == 1.0f);
    // Chasing: always between 0.4 and 1, and not every bulb the same at once
    bool differ = false;
    for (int i = 0; i < 12; i++)
    {
        const float light = festive::bulb_light(i, 1.3, true);
        CHECK(light >= 0.4f - 1e-6f && light <= 1.0f + 1e-6f);
        differ = differ || light != festive::bulb_light(0, 1.3, true);
    }
    CHECK(differ);
    // A wave every 2.5 seconds, five bulbs to a wave
    CHECK(festive::bulb_light(3, 0.0, true) == festive::bulb_light(8, 0.0, true));
    CHECK(festive::bulb_light(2, 0.0, true) != festive::bulb_light(2, 0.6, true));
}

static void test_firs()
{
    for (int i = 0; i < 200; i++)
    {
        const float h = festive::fir_height(i);
        CHECK(h >= 15.0f && h <= 25.0f);
        CHECK(h == festive::fir_height(i));   // a function of the place only
    }
}

static void test_skyline()
{
    int firs = 0, houses = 0, lamps = 0, snowmen = 0;
    for (int i = 0; i < 400; i++)
    {
        const festive::Skyline kind = festive::skyline(i);
        CHECK(kind == festive::skyline(i));   // a function of the place only
        CHECK(kind != festive::Skyline::NONE);
        CHECK(!(kind == festive::Skyline::LAMP && i > 0 && festive::skyline(i - 1) == festive::Skyline::LAMP));
        CHECK(!(kind == festive::Skyline::SNOWMAN && i > 0 && festive::skyline(i - 1) == festive::Skyline::SNOWMAN));
        firs += kind == festive::Skyline::FIR;
        houses += kind == festive::Skyline::HOUSE;
        lamps += kind == festive::Skyline::LAMP;
        snowmen += kind == festive::Skyline::SNOWMAN;
        const float h = festive::house_height(i);
        CHECK(h >= 14.0f && h <= 22.0f);
    }
    // Firs most, then houses, lamp posts, a snowman now and then
    CHECK(firs > houses && houses > lamps && lamps > snowmen && snowmen > 5);
    CHECK(firs + houses + lamps + snowmen == 400);
    // The big tree's clearing, at 30 % of the width
    const festive::Ground bare = festive::ground_for(1280.0f, nullptr, nullptr, 0);
    CHECK(bare.tree_x == 384.0f);
    CHECK(festive::skyline_at(5, 384.0f, bare) == festive::Skyline::NONE);
    CHECK(festive::skyline_at(5, 384.0f + festive::BIG_TREE_CLEAR + 1.0f, bare) == festive::skyline(5));
    CHECK(festive::skyline_at(5, 100.0f, bare) == festive::skyline(5));
    // Hints right of the tree: it stays at 30 %
    const float right_from[] = { 540.0f, 780.0f };
    const float right_to[]   = { 760.0f, 1210.0f };
    const festive::Ground right = festive::ground_for(1280.0f, right_from, right_to, 2);
    CHECK(right.tree_x == 384.0f);
    // Under a hint, only firs; between the hints, anything
    int kept = 0;
    for (int i = 0; i < 400; i++)
    {
        const festive::Skyline under = festive::skyline_at(i, 600.0f, right);
        CHECK(under == festive::Skyline::FIR);
        kept += festive::skyline_at(i, 1240.0f, right) == festive::skyline(i);
    }
    CHECK(kept == 400);
    CHECK(festive::under_hint(right, 535.0f, 6.0f) && !festive::under_hint(right, 530.0f, 6.0f));
    // A hint over 30 %: the tree in the middle of the widest stretch left
    const float over_from[] = { 300.0f, 900.0f };
    const float over_to[]   = { 500.0f, 1000.0f };
    const festive::Ground over = festive::ground_for(1280.0f, over_from, over_to, 2);
    CHECK(over.tree_x == 700.0f);
    // An empty span is ignored, and no more than GROUND_SPANS are kept
    const float empty_from[] = { 10.0f };
    const float empty_to[]   = { 10.0f };
    CHECK(festive::ground_for(1280.0f, empty_from, empty_to, 1).spans == 0);
    float many_from[12], many_to[12];
    for (int i = 0; i < 12; i++)
    {
        many_from[i] = 100.0f * i;
        many_to[i]   = 100.0f * i + 50.0f;
    }
    CHECK(festive::ground_for(1280.0f, many_from, many_to, 12).spans == festive::GROUND_SPANS);
}

static void test_night()
{
    CHECK(!festive::is_night(8) && !festive::is_night(12) && !festive::is_night(16));
    CHECK(festive::is_night(17) && festive::is_night(23) && festive::is_night(0) && festive::is_night(7));
    int evening = 0, late = 0;
    for (int i = 0; i < 200; i++)
    {
        CHECK(!festive::window_lit(i, 12));   // none by day
        CHECK(festive::window_lit(i, 19) == festive::window_lit(i, 19));
        evening += festive::window_lit(i, 19);
        late += festive::window_lit(i, 2);
        CHECK(!festive::window_lit(i, 2) || festive::window_lit(i, 19));   // a window lit late is lit in the evening
    }
    CHECK(evening > 140 && evening < 180);   // about 80 %
    CHECK(late > 90 && late < evening);      // about 55 %
}

static void test_smoke_and_car()
{
    for (int i = 0; i < 20; i++)
        for (int puff = 0; puff < festive::SMOKE_PUFFS; puff++)
            for (double t = 0.0; t < 20.0; t += 0.7)
            {
                const float r = festive::smoke_rise(i, puff, t);
                CHECK(r >= 0.0f && r < 1.0f);
            }
    // The puffs of a chimney are spread, not on top of one another
    CHECK(festive::smoke_rise(3, 0, 1.0) != festive::smoke_rise(3, 1, 1.0));
    CHECK(festive::smoke_rise(3, 0, 1.0) < festive::smoke_rise(3, 0, 1.5) || festive::smoke_rise(3, 0, 1.5) < 0.2f);
    int on_road = 0;
    for (double t = 0.0; t < festive::CAR_EVERY * 4; t += 0.5)
    {
        const float p = festive::car_progress(t);
        CHECK(p == -1.0f || (p >= 0.0f && p < 1.0f));
        on_road += p >= 0.0f;
    }
    CHECK(on_road == (int)(festive::CAR_DRIVE / 0.5) * 4);
    CHECK(festive::car_progress(0.0) < 0.0f);   // not at once
}

static void test_snow()
{
    CHECK(festive::flake_count(0.0f) == 0);
    CHECK(festive::flake_count(10.0f) == 1);
    CHECK(festive::flake_count(640.0f) == 20);
    CHECK(festive::flake_count(1280.0f) == festive::MAX_FLAKES && festive::flake_count(4000.0f) == festive::MAX_FLAKES);
    const float width = 1280.0f, height = 720.0f;
    bool differ = false, moves = false;
    for (int i = 0; i < festive::MAX_FLAKES; i++)
        for (double t = 0.0; t < 600.0; t += 7.3)
        {
            const festive::Flake f = festive::snowflake(i, t, width, height);
            CHECK(f.y >= -4.0f - 1e-3f && f.y <= height + 4.0f + 1e-3f);
            CHECK(f.x >= -14.0f && f.x <= width + 14.0f);
            CHECK(f.radius >= 1.4f - 1e-6f && f.radius <= 3.0f + 1e-6f);
            CHECK(f.alpha >= 0.5f - 1e-6f && f.alpha <= 0.9f + 1e-6f);
            const festive::Flake g = festive::snowflake(i, t, width, height);
            CHECK(f.x == g.x && f.y == g.y);   // a function of place and time only
            differ = differ || f.x != festive::snowflake(0, t, width, height).x;
            moves  = moves || f.y != festive::snowflake(i, t + 1.0, width, height).y;
        }
    CHECK(differ && moves);
    // It falls: a moment later it is lower (unless it started again at the top)
    const festive::Flake a = festive::snowflake(3, 10.0, width, height), b = festive::snowflake(3, 10.2, width, height);
    CHECK(b.y > a.y || b.y < 0.0f);
}

static void test_sleigh()
{
    int in_sky = 0;
    float last = -1.0f;
    for (double t = 0.0; t < festive::SLEIGH_EVERY * 3; t += 0.5)
    {
        const float p = festive::sleigh_progress(t);
        CHECK(p == -1.0f || (p >= 0.0f && p < 1.0f));
        if (p >= 0.0f)
        {
            in_sky++;
            CHECK(p >= last || last < 0.0f || p < 0.1f);   // left to right, then a new flight
            last = p;
        }
    }
    // One flight in every period, and not at the very start
    CHECK(in_sky == (int)(festive::SLEIGH_FLIGHT / 0.5) * 3);
    CHECK(festive::sleigh_progress(0.0) == -1.0f && festive::sleigh_progress(10.0) == -1.0f);
    CHECK(festive::sleigh_progress(festive::SLEIGH_EVERY - festive::SLEIGH_FLIGHT) == 0.0f);
}

static void test_gifts()
{
    CHECK(festive::is_gift_day(12, 24) && festive::is_gift_day(12, 25));
    CHECK(!festive::is_gift_day(12, 23) && !festive::is_gift_day(12, 26) && !festive::is_gift_day(11, 24));
    // More flights on gift days: twice as many in the same time, none at the start
    int plain = 0, gifts = 0;
    for (double t = 0.0; t < 300.0; t += 0.5)
    {
        plain += festive::sleigh_progress(t, false) == 0.0f;
        gifts += festive::sleigh_progress(t, true) == 0.0f;
    }
    CHECK(plain == 6 && gifts == 12);
    CHECK(festive::sleigh_progress(0.0, true) == -1.0f);
    CHECK(festive::sleigh_progress(festive::SLEIGH_EVERY_GIFTS - festive::SLEIGH_FLIGHT, true) == 0.0f);
    // Four gifts a flight, each falls from the sleigh to the firs, only once, speeding up
    for (int slot = 0; slot < festive::GIFT_SLOTS; slot++)
    {
        const float at = festive::gift_drop_at(slot);
        CHECK(at > 0.0f && at < 1.0f - festive::GIFT_FALL);
        CHECK(festive::gift_fall(at - 0.01f, slot) == -1.0f);
        CHECK(festive::gift_fall(at, slot) == 0.0f);
        CHECK(festive::gift_fall(at + festive::GIFT_FALL / 2, slot) > 0.0f && festive::gift_fall(at + festive::GIFT_FALL / 2, slot) < 1.0f);
        CHECK(festive::gift_fall(at + festive::GIFT_FALL + 0.001f, slot) == -1.0f);
        CHECK(festive::gift_fall(-1.0f, slot) == -1.0f);
    }
    // At most one gift in the air at any moment
    for (float p = 0.0f; p < 1.0f; p += 0.001f)
    {
        int air = 0;
        for (int slot = 0; slot < festive::GIFT_SLOTS; slot++)
            air += festive::gift_fall(p, slot) >= 0.0f;
        CHECK(air <= 1);
    }
}

static void test_stars()
{
    CHECK(festive::star_count(0.0f) == 0 && festive::star_count(10.0f) == 1);
    CHECK(festive::star_count(900.0f) == 20 && festive::star_count(1280.0f) == festive::MAX_STARS);
    const float width = 1280.0f, height = 720.0f;
    bool twinkles = false;
    for (int i = 0; i < festive::MAX_STARS; i++)
    {
        const festive::Star first = festive::star(i, 0.0, width, height);
        for (double t = 0.0; t < 120.0; t += 0.9)
        {
            const festive::Star st = festive::star(i, t, width, height);
            CHECK(st.x >= 8.0f - 1e-3f && st.x <= width - 8.0f + 1e-3f);
            CHECK(st.y >= 28.0f - 1e-3f && st.y <= height * 0.6f + 1e-3f);   // under the garland, upper part
            CHECK(st.x == first.x && st.y == first.y && st.radius == first.radius);   // it keeps its place
            CHECK(st.radius >= 0.8f - 1e-6f && st.radius <= 1.9f + 1e-6f);
            CHECK(st.alpha >= 0.1f - 1e-6f && st.alpha <= 0.9f + 1e-6f);
            twinkles = twinkles || st.alpha != first.alpha;
        }
    }
    CHECK(twinkles);
}

static void test_seasons()
{
    using festive::Season;
    CHECK(festive::season(2026, 12, 5) == Season::CHRISTMAS && festive::season(2026, 12, 29) == Season::NONE);
    CHECK(festive::is_halloween(10, 24) && festive::is_halloween(10, 31) && !festive::is_halloween(10, 23) && !festive::is_halloween(11, 1));
    CHECK(festive::season(2026, 10, 31) == Season::HALLOWEEN && festive::season(2026, 10, 20) == Season::NONE);
    // The Lunar New Year: the day itself and the 14 days after (to the Lantern Festival)
    CHECK(festive::is_lunar_new_year(2027, 2, 6) && festive::is_lunar_new_year(2027, 2, 20));
    CHECK(!festive::is_lunar_new_year(2027, 2, 5) && !festive::is_lunar_new_year(2027, 2, 21));
    CHECK(festive::is_lunar_new_year(2028, 1, 26) && festive::is_lunar_new_year(2028, 2, 9) && !festive::is_lunar_new_year(2028, 2, 10));
    CHECK(festive::is_lunar_new_year(2030, 2, 3) && festive::is_lunar_new_year(2030, 2, 17));
    CHECK(festive::is_lunar_new_year(2033, 1, 31) && festive::is_lunar_new_year(2033, 2, 14) && !festive::is_lunar_new_year(2033, 2, 15));
    CHECK(festive::season(2027, 2, 10) == Season::LUNAR_NEW_YEAR);
    // Outside the table, nothing (2026 is before it, 2036 after)
    CHECK(!festive::is_lunar_new_year(2026, 2, 17) && !festive::is_lunar_new_year(2036, 1, 28));
    CHECK(!festive::is_lunar_new_year(2027, 7, 1) && festive::season(2027, 7, 1) == Season::NONE);
}

static void test_lanterns_and_bats()
{
    bool moves = false;
    for (int i = 0; i < 20; i++)
        for (double t = 0.0; t < 200.0; t += 1.3)
        {
            const float sway = festive::lantern_sway(i, t);
            CHECK(sway >= -0.07f - 1e-6f && sway <= 0.07f + 1e-6f);
            moves = moves || sway != festive::lantern_sway(i, t + 1.0);
        }
    CHECK(moves);
    const float width = 1280.0f, height = 720.0f;
    for (int i = 0; i < festive::BATS; i++)
    {
        int in_sky = 0;
        for (double t = 0.0; t < 400.0; t += 0.5)
        {
            const festive::Bat b = festive::bat(i, t, width, height);
            CHECK(b.flap >= -1.0f - 1e-6f && b.flap <= 1.0f + 1e-6f);
            if (!b.visible)
                continue;
            in_sky++;
            CHECK(b.x >= -30.0f - 1e-3f && b.x <= width + 30.0f + 1e-3f);
            CHECK(b.y >= 24.0f && b.y <= 40.0f + height * 0.35f + 16.0f + 1e-3f);   // the upper part
        }
        CHECK(in_sky > 0 && in_sky < 400 * 2);
        CHECK(!festive::bat(i, 0.0, width, height).visible);   // never at the very start
    }
    // They go both ways
    CHECK(festive::bat(0, 12.25, width, height).x < width / 2 && festive::bat(1, 19.25, width, height).x > width / 2);
}

static void test_fade()
{
    CHECK(festive::motion_fade(0.0, 60.0) == 1.0f && festive::motion_fade(56.0, 60.0) == 1.0f);
    CHECK(festive::motion_fade(58.5, 60.0) > 0.0f && festive::motion_fade(58.5, 60.0) < 1.0f);
    CHECK(festive::motion_fade(60.0, 60.0) == 0.0f && festive::motion_fade(300.0, 60.0) == 0.0f);
}

int main()
{
    test_days();
    test_greeting();
    test_lights();
    test_firs();
    test_skyline();
    test_night();
    test_smoke_and_car();
    test_snow();
    test_sleigh();
    test_gifts();
    test_stars();
    test_seasons();
    test_lanterns_and_bats();
    test_fade();
    return CHECK_DONE("festive days, lights, firs, snow, stars, sleigh, gifts, seasons, lanterns, bats, fade, village, night, smoke and car assertions passed");
}
