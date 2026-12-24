// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/feasts.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

namespace feasts
{

namespace
{
// Days since 1 January 1970: a day's place, to count from one to another.
long days_from(int year, int month, int day)
{
    year -= month <= 2;
    const long     era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153 * static_cast<unsigned>(month + (month > 2 ? -3 : 9)) + 2) / 5 + static_cast<unsigned>(day) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long>(doe) - 719468;
}

// A day of a year written month * 100 + day.
long days_of(int year, int md)
{
    return days_from(year, md / 100, md % 100);
}

// The Chinese calendar's feasts: the new year, the dragon boats, the Sevens and the moon of the
// eighth month, on Beijing's clock. A table, 2027 to 2035: nothing outside it, a later release
// adds the years.
struct MoonDays
{
    int year, first, boats, sevens, harvest;
};
constexpr MoonDays MOONS[] = {
    { 2027, 206, 609, 808, 915 }, { 2028, 126, 528, 826, 1003 }, { 2029, 213, 616, 816, 922 },
    { 2030, 203, 605, 805, 912 }, { 2031, 123, 624, 824, 1001 }, { 2032, 211, 612, 812, 919 },
    { 2033, 131, 601, 801, 908 }, { 2034, 219, 620, 820, 927 }, { 2035, 208, 610, 810, 916 },
};

// The feasts of a day, one or several: the one to show.
class Seasons
{
  public:
    explicit Seasons(long day) : today(day) {}

    // `pieces` from `before` days before `when` to `after` days after; from `eves` days before
    // it, `best` instead.
    void on(long when, long before, long after, Feast pieces, long eves = 0, std::optional<Feast> best = std::nullopt)
    {
        const long since = this->today - when;
        if (since < -before || since > after) return;
        this->all.push_back({ since, after > 3, best && since >= -eves ? *std::move(best) : std::move(pieces) });
    }

    // Today's; else a feast of many days that has begun; else the next to come; else the one just past.
    Feast chosen() const
    {
        const auto order = [](const Season& one) { return one.since == 0 ? 0 : one.many && one.since > 0 ? 1 : one.since < 0 ? 2 : 3; };
        const auto first = std::ranges::min_element(this->all, [&](const Season& a, const Season& b) {
            return order(a) != order(b) ? order(a) < order(b) : std::labs(a.since) < std::labs(b.since);
        });
        return first == this->all.end() ? Feast{} : first->pieces;
    }

  private:
    struct Season
    {
        long  since;
        bool  many;
        Feast pieces;
    };
    long                today;
    std::vector<Season> all;
};

// The language of the console, by its code or by its first part.
class Tongue
{
  public:
    explicit Tongue(std::string_view of) : code(of), first(of.substr(0, of.find('-'))) {}

    bool speaks(std::initializer_list<std::string_view> codes) const { return std::ranges::find(codes, this->first) != codes.end(); }
    bool is(std::string_view one) const { return this->code == one; }

  private:
    std::string_view code, first;
};

// December and the first days of January.
Feast winter(int d, const Tongue& tongue)
{
    // `to` may be in the next year
    const auto during = [d](int from, int to) { return from <= to ? d >= from && d <= to : d >= from || d <= to; };
    const bool ru = tongue.speaks({ "ru" }), ja = tongue.speaks({ "ja" }), fr = tongue.speaks({ "fr" });
    const bool es = tongue.speaks({ "es" }), nl = tongue.speaks({ "nl" });
    Feast found;

    // Until when the pines stay lit: the Epiphany where it is kept, the Orthodox Christmas in
    // Russian, the new year in Chinese and Korean, and in Japan they give way to the new year's
    // own decorations
    const int until = ru ? 108 : ja ? 1226 : tongue.speaks({ "zh", "ko" }) ? 101 : 106;
    if (during(1201, until)) {
        found.trees = found.great = found.town = found.lanterns = true;
        found.moon  = "full";
        found.snow  = 2;
    }
    // In Russian the gifts and the troika come for the new year
    if (ru ? during(1220, 107) : during(1201, 1226)) found.sky = ru ? "troika" : "sleigh";
    if (ru ? during(1228, 107) : during(1218, 1226)) found.gifts = true;
    if (ru ? during(1220, 1229) || during(103, 108) : during(1212, 1229)) found.boat = "pine";

    // Nothing else in the sky than the fireworks, for the few evenings around midnight
    if (during(1230, ja ? 101 : 102)) {
        found.fireworks = found.lanterns = true;
        found.boat = "clock";
        found.moon = found.sky = "";
    }
    if (ja && during(101, 107)) {
        found.boat   = "mochi";
        found.bamboo = found.lanterns = true;
        found.moon   = d > 101 ? "full" : "";
        found.sky    = d > 101 ? "cranes" : "";
    }

    // The Epiphany: the kings' cake in French, on the tables for weeks; the Befana on her broom
    // in Italian; the three kings elsewhere
    if (fr && during(103, 120)) {
        found.boat = "cake";
        if (d > 106) {
            found.shore    = "evening";
            found.moon     = "full";
            found.lanterns = true;
            found.snow     = 1;
        }
    }
    const bool kings = tongue.speaks({ "es", "pt", "de", "nl", "it" });
    if (during(103, 106)) {
        if (tongue.speaks({ "it" })) found.sky = "befana";
        if (kings) found.boat = "kings";
        if (es) found.gifts = true;
        // Their star takes the moon's place
        if (kings || fr) {
            found.guide = true;
            found.moon  = "";
        }
    }

    // Saint Nicholas opens the Advent: he brings his basket, and in Dutch he comes by steamer
    if ((fr || nl || tongue.speaks({ "de" })) && during(1201, 1206)) {
        found.boat = nl ? "steamer" : "saint";
        found.sky  = "";
    }
    return found;
}

// From January to November.
Feast rest(int y, long today, const Tongue& tongue)
{
    Seasons    seasons(today);
    const auto fixed  = [y](int md) { return days_of(y, md); };
    const bool ko     = tongue.speaks({ "ko" }), ru = tongue.speaks({ "ru" }), fr = tongue.speaks({ "fr" }), pt = tongue.speaks({ "pt" });
    const bool brazil = tongue.is("pt-BR"), latin = tongue.is("es-419");

    const auto* moons = std::ranges::find(MOONS, y, &MoonDays::year);
    if (moons != std::end(MOONS)) {
        // In 2027 and 2028 the new moon is after midnight in Seoul: a day later there
        const long first = fixed(moons->first) + (ko && y < 2029 ? 1 : 0), harvest = fixed(moons->harvest);
        if (tongue.speaks({ "zh" })) {
            // The dragon, midnight's fireworks, then the Lantern Festival under the full moon
            Feast      year{ .lanterns = true, .boat = "kumquat", .shore = "gate" };
            const long since = today - first;
            if (since >= -1 && since <= 1) year.fireworks = true;
            else if (since >= 11) {
                year.moon = "full";
                year.rise = true;
            } else year.dragon = true;
            seasons.on(first, 12, 15, year);
            seasons.on(fixed(moons->boats), 10, 1, { .lanterns = true, .boat = "dragonboat", .shore = "gate" });
            seasons.on(fixed(moons->sevens), 8, 1, { .lanterns = true, .boat = "roses", .shore = "cherry", .fall = "petal", .stars = "magpies" });
            seasons.on(harvest, 14, 3, { .lanterns = true, .rise = true, .moon = "rabbit", .boat = "mooncakes", .shore = "gate", .fall = "osmanthus" });
        }
        if (ko) {
            seasons.on(first, 10, 4, { .lanterns = true, .snow = 1, .sky = "kites", .boat = "pouch", .shore = "hanok" });
            seasons.on(first + 14, 3, 1, { .lanterns = true, .moon = "great", .boat = "pouch", .shore = "hanok" });
            seasons.on(harvest, 12, 3, { .lanterns = true, .moon = "rabbit", .boat = "songpyeon", .shore = "hanok", .fall = "maple" });
        }
        if (tongue.speaks({ "ja" }))
            seasons.on(harvest, 14, 2, { .lanterns = true, .moon = "rabbit", .boat = "dango", .shore = "maple", .fall = "maple" });
    }
    if (tongue.speaks({ "ja" })) {
        seasons.on(fixed(203), 7, 0, { .lanterns = true, .moon = "full", .boat = "oni", .shore = "evening", .fall = "beans" });
        seasons.on(fixed(303), 13, 0, { .lanterns = true, .boat = "dolls", .shore = "cherry", .fall = "petal" });
        seasons.on(fixed(401), 11, 11, { .lanterns = true, .moon = "full", .boat = "dango", .shore = "cherry", .fall = "petal" });
        seasons.on(fixed(505), 14, 1, { .lanterns = true, .boat = "carps", .shore = "poles", .fall = "green" });
        seasons.on(fixed(707), 12, 0, { .lanterns = true, .boat = "wish", .shore = "grove", .stars = "true" });
    }

    // Candlemas and its pancakes; Saint Valentine, who in Brazil has the eve of Saint Anthony
    if (fr) seasons.on(fixed(202), 7, 0, { .lanterns = true, .moon = "full", .boat = "crepes", .shore = "evening" });
    seasons.on(fixed(brazil ? 612 : 214), 9, 0, { .lanterns = true, .sky = "balloon", .boat = "roses", .shore = "love", .fall = "rose" });
    if (tongue.speaks({ "en" })) seasons.on(fixed(317), 9, 0, { .lanterns = true, .bow = true, .boat = "pot", .shore = "clover", .fall = "clover" });
    // Mimosa, and tulips, for the women's day
    if (tongue.speaks({ "it", "ru" })) seasons.on(fixed(308), 5, 0, { .lanterns = true, .boat = "mimosa", .shore = "apple", .fall = "osmanthus" });

    // Around Easter: the carnival until its Tuesday, or the week of pancakes in Russian; the
    // eggs, and the bells that come back to France
    const long paschal = fixed(easter(y, ru));
    if (tongue.speaks({ "fr", "de", "nl", "es", "pt", "it" }))
        seasons.on(paschal - 47, 10, 0, { .lanterns = true, .boat = "mask", .shore = "carnival", .fall = "confetti" });
    if (ru) seasons.on(paschal - 49, 7, 0, { .lanterns = true, .fire = true, .snow = 1, .boat = "crepes", .shore = "fair" });
    if (!tongue.speaks({ "ja", "zh", "ko" })) {
        const Feast eggs{ .lanterns = true, .boat = ru ? "kulich" : "eggs", .shore = "apple", .fall = "white" };
        Feast       bells = eggs;
        if (fr) bells.sky = "bells";
        seasons.on(paschal, ru ? 7 : 14, ru ? 7 : 1, eggs, 1, bells);
    }
    if (tongue.is("fr")) seasons.on(fixed(501), 7, 0, { .lanterns = true, .boat = "muguet", .shore = "apple", .fall = "white" });

    // The fires of Saint John and of June's other saints; Kupala's in Russian
    if (pt || tongue.speaks({ "es" })) {
        const Feast fires{ .lanterns = true, .fire = true, .flies = true, .boat = brazil ? "corn" : pt ? "basil" : "brazier", .shore = "fair" };
        Feast       night = fires;
        night.rise = pt;
        seasons.on(fixed(624), pt ? 19 : 9, brazil ? 6 : 0, fires, 1, night);
    }
    if (ru) seasons.on(fixed(707), 9, 0, { .lanterns = true, .fire = true, .flies = true, .boat = "brazier", .shore = "fair" });

    // Halloween; the Day of the Dead in Latin America, from the last days of October
    if (!ru) seasons.on(fixed(latin ? 1026 : 1031), latin ? 11 : 16, 0, { .bats = true, .mist = true, .moon = "harvest", .boat = "jack", .shore = "field", .fall = "maple" });
    if (latin) seasons.on(fixed(1102), 6, 2, { .lanterns = true, .wings = true, .boat = "altar", .shore = "ofrenda", .fall = "marigold" });
    if (tongue.speaks({ "de", "nl" })) seasons.on(fixed(1111), 10, 0, { .lanterns = true, .moon = "full", .boat = "goose", .shore = "walk", .fall = "maple" });
    if (tongue.speaks({ "nl" })) seasons.on(fixed(1130), 15, 0, { .lanterns = true, .moon = "full", .boat = "steamer", .shore = "evening", .fall = "maple" });
    return seasons.chosen();
}
}   // namespace

// Meeus's reckoning; the Julian one moved to our calendar for the Orthodox (good to 2099).
int easter(int y, bool orthodox)
{
    if (orthodox) {
        const int d = (19 * (y % 19) + 15) % 30, e = (2 * (y % 4) + 4 * (y % 7) - d + 34) % 7, f = d + e + 114;
        int       month = f / 31, day = f % 31 + 1 + 13;
        const int last  = month == 4 ? 30 : 31;
        if (day > last) {
            day -= last;
            month++;
        }
        return month * 100 + day;
    }
    const int a = y % 19, b = y / 100, c = y % 100, h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30;
    const int l = (32 + 2 * (b % 4) + 2 * (c / 4) - h - c % 4) % 7, m = (a + 11 * h + 22 * l) / 451, f = h + l - 7 * m + 114;
    return f / 31 * 100 + f % 31 + 1;
}

Feast feast(int year, int month, int day, const std::string& language)
{
    const Tongue tongue(language);
    Feast        found = winter(month * 100 + day, tongue);
    return found.any() ? found : rest(year, days_from(year, month, day), tongue);
}

}   // namespace feasts
