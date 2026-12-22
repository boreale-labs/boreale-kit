// The tables PlayGuard exports (its Activity tab, its history, its journal),
// with made-up games, people and dates: the reference files in playguard/ were
// written from them by PlayGuard's own code before it moved here (PlayGuard
// e254287), so what a user's spreadsheet or script reads stays the same.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "util/table_export.hpp"

inline std::vector<std::pair<std::string, table_export::Table>> playguard_tables()
{
    std::vector<std::pair<std::string, table_export::Table>> out;

    table_export::Table a;
    a.title    = "PlayGuard — Activité";
    a.subtitle = "Exporté le 2026-12-22 11:30 · Léa";
    a.sheet    = "Activité";
    a.columns  = {
        { "game", "Jeu", false }, { "title_id", "Identifiant", false }, { "today_min", "Aujourd'hui (min)", true },
        { "day_1_min", "lun. (min)", true }, { "day_2_min", "dim. (min)", true }, { "day_3_min", "sam. (min)", true },
        { "day_4_min", "ven. (min)", true }, { "day_5_min", "jeu. (min)", true }, { "day_6_min", "mer. (min)", true },
        { "week_min", "7 derniers jours (min)", true }, { "month_min", "30 derniers jours (min)", true },
        { "total_min", "Total (min)", true }, { "launches", "Lancements", true },
        { "first_played", "Première partie", false }, { "last_played", "Dernière partie", false },
    };
    a.rows = {
        { "Star Kart, \"Deluxe\"", "0100000000010000", "45", "30", "0", "120", "15", "0", "60", "270", "900", "12345", "321",
          "2024-01-02 10:00", "2026-12-22 09:12" },
        { "L'Île <perdue> & Cie – l’été…", "0100000000020000", "0", "0", "0", "0", "0", "0", "0", "0", "", "75", "4",
          "2026-11-30 18:05", "2026-11-30 19:20" },
        { "森の冒険", "0100000000030000", "", "", "", "", "", "", "", "", "", "", "", "", "" },
        { "=Formula (demo)\\", "0100000000040000", "5", "0", "0", "0", "0", "0", "0", "5", "5", "5", "1", "2026-12-22 08:00",
          "2026-12-22 08:05" },
    };
    out.emplace_back("activity", a);

    // Long enough for several PDF pages, with a cell wider than its column.
    table_export::Table h;
    h.title    = "PlayGuard — History";
    h.subtitle = "2026-12-22 11:30";
    h.sheet    = "History";
    h.columns  = { { "when", "When", false }, { "change", "Change", false }, { "from", "Changed by", false },
                   { "before", "Before", false }, { "after", "After", false }, { "pr", "Pull request", false } };
    for (int i = 0; i < 70; i++)
        h.rows.push_back({ "2026-12-" + std::to_string(10 + i % 20) + " 08:00", "Daily limit", i % 2 ? "This app" : "Profile “Holidays”",
                           std::to_string(i) + " min", i % 7 ? "1 h 30" : "", i % 5 ? "" : "#" + std::to_string(i) });
    out.emplace_back("history", h);

    table_export::Table j;
    j.title    = "PlayGuard — Journal";
    j.subtitle = "2026-12-22 11:30";
    j.sheet    = "Journal";
    j.columns  = { { "when", "Quand", false }, { "level", "Niveau affiché", false }, { "module", "Module", false },
                   { "text", "Détails", false } };
    j.rows     = { { "12:00:05.042", "debug", "net", "took 12 ms" },
                   { "12:00:06.000", "error", "sync", "refused by <broker>, \"retry\" in 5 s" },
                   { "", "info", "", "a line with no time\tand a tab" } };
    out.emplace_back("journal", j);
    return out;
}
