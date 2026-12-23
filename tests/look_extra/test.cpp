// Host tests for source/util/look_extra: the defaults, the keys an older
// version kept in config.json taken over without losing one, what a save
// writes, and a newer version's settings left alone.
#include "check.h"

#include "util/look_extra.hpp"

using nlohmann::json;

static ui::Prefs read(const json& config)
{
    ui::Prefs look;
    look_extra::read(config, look);
    return look;
}

int main()
{
    // A first run, or a file with neither: the defaults, nothing made up.
    {
        const ui::Prefs look = read(json::object());
        CHECK(look_extra::festive(look) && look_extra::appearance(look) == "boreale");
        CHECK(look.extra.empty() && !look.extra_locked);
    }

    // PlayGuard 1.4.0's config.json: what was chosen is taken over, the save
    // moves it and leaves the rest of the file.
    {
        json config = { { "schema", 1 }, { "festive", false }, { "appearance", "native" }, { "theme", "light" }, { "unknown", 7 } };
        const ui::Prefs look = read(config);
        CHECK(!look_extra::festive(look) && look_extra::appearance(look) == "native");
        look_extra::write(config, look);
        const json expected = { { "schema", 1 }, { "theme", "light" }, { "unknown", 7 },
            { "look_extra", { { "schema", 1 }, { "values", { { "kit/festive", "off" }, { "kit/appearance", "native" } } } } } };
        CHECK(config == expected);
        const ui::Prefs again = read(config);
        CHECK(again.extra == look.extra);
        look_extra::write(config, again);
        CHECK(config == expected);
    }
    CHECK(look_extra::festive(read({ { "festive", true } })));
    // Of another type, as the apps read their keys: the default.
    CHECK(look_extra::festive(read({ { "festive", "no" }, { "appearance", 3 } })));

    // The app's own look under its first name, in either place: renamed, once saved too.
    for (json config : { json{ { "appearance", "aurore" } },
                         json{ { "look_extra", { { "schema", 1 }, { "values", { { "kit/appearance", "aurore" } } } } } } }) {
        const ui::Prefs look = read(config);
        CHECK(look_extra::appearance(look) == "boreale");
        look_extra::write(config, look);
        CHECK(config == (json{ { "look_extra", { { "schema", 1 }, { "values", { { "kit/appearance", "boreale" } } } } } }));
    }

    // Both there (an older version ran in between): look_extra wins.
    {
        const ui::Prefs look = read({ { "festive", true }, { "look_extra", { { "schema", 1 }, { "values", { { "kit/festive", "off" } } } } } });
        CHECK(!look_extra::festive(look));
    }

    // A change is saved; names this version does not know stay.
    {
        json config = { { "look_extra", { { "schema", 1 }, { "note", "kept" }, { "values", { { "app/mark", "round" }, { "bad", 4 } } } } } };
        ui::Prefs look = read(config);
        CHECK(look.extra.size() == 1);
        CHECK(look_extra::set_festive(look, false) && look_extra::set_appearance(look, "gnome"));
        look_extra::write(config, look);
        const json& section = config["look_extra"];
        CHECK(section["note"] == "kept" && section["values"]["app/mark"] == "round");
        CHECK(!look_extra::festive(read(config)) && look_extra::appearance(read(config)) == "gnome");
        CHECK(look_extra::set_festive(look, true) && look_extra::festive(look));
    }

    // A newer version's: read as absent, refused, and written back untouched.
    {
        const json newer = { { "festive", false }, { "look_extra", { { "schema", 2 }, { "values", { { "kit/festive", 0 } } } } } };
        json config = newer;
        ui::Prefs look = read(config);
        CHECK(look.extra_locked && look.extra.empty() && look_extra::festive(look));
        CHECK(!look_extra::set_festive(look, false) && look_extra::festive(look));
        look_extra::write(config, look);
        CHECK(config == newer);
        // Another file read afterwards is not locked by it.
        look_extra::read(json::object(), look);
        CHECK(!look.extra_locked);
    }

    // Not an object: as absent.
    {
        json config = { { "look_extra", "x" }, { "festive", false } };
        const ui::Prefs look = read(config);
        CHECK(!look_extra::festive(look));
        look_extra::write(config, look);
        CHECK(config["look_extra"]["values"]["kit/festive"] == "off");
    }

    // The question of the looks. A new install: asked, its default worn meanwhile, until an answer.
    using look_extra::Ask;
    {
        ui::Prefs look = read(json::object());
        look_extra::first_run(look, "horizon");
        CHECK(look_extra::ask(look) == Ask::FIRST && look_extra::appearance(look) == "horizon");
        json config = json::object();
        look_extra::write(config, look);
        CHECK(look_extra::ask(read(config)) == Ask::FIRST);   // closed before it was answered
        CHECK(look_extra::set_asked(look) && look_extra::ask(look) == Ask::NO && look_extra::appearance(look) == "horizon");
        look_extra::first_run(look, "horizon");
        CHECK(look_extra::set_appearance(look, "mosaique") && look_extra::ask(look) == Ask::NO);
    }
    // PlayGuard 1.4.0's settings: asked, the look they had kept; passed, it stays.
    {
        json config = { { "schema", 1 }, { "festive", true }, { "theme_file", "" } };
        ui::Prefs look = read(config);
        CHECK(look_extra::ask(look) == Ask::UPGRADE && look_extra::appearance(look) == "boreale");
        look_extra::write(config, look);
        CHECK(look_extra::ask(read(config)) == Ask::UPGRADE);
        CHECK(look_extra::set_asked(look) && look_extra::appearance(look) == "boreale");
        look_extra::write(config, look);
        CHECK(look_extra::ask(read(config)) == Ask::NO);
    }
    // An appearance chosen before the question existed: never asked.
    CHECK(look_extra::ask(read({ { "look_extra", { { "schema", 1 }, { "values", { { "kit/appearance", "boreale" } } } } } })) == Ask::NO);
    // A newer version's: not asked, the answer could not be kept.
    {
        ui::Prefs look = read({ { "look_extra", { { "schema", 2 } } } });
        CHECK(look_extra::ask(look) == Ask::NO && !look_extra::set_asked(look));
    }
    return CHECK_DONE("look_extra assertions passed");
}
