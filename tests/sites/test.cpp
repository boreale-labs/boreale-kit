// Host tests of util/sites: boreale-site's menu as an app reads it.
#include <string>

#include "check.h"
#include "util/sites.hpp"

namespace
{
const std::string FILE_TEXT = R"({
  "schema": 1,
  "extra": true,
  "groups": [
    {"title": null, "sites": [{"key": "boreale", "name": "Boréale", "url": "https://boreale.dev/"}]},
    {"title": "sites_open", "sites": [
      {"key": "atlas", "name": "Atlas", "url": "https://atlas.boreale.dev/", "status": "preview", "more": 3},
      {"key": "bad", "name": "Bad", "url": "http://bad.example.org/"},
      {"key": "nameless", "url": "https://example.org/"},
      7
    ]},
    {"title": "sites_empty", "sites": []}
  ],
  "texts": {
    "en-US": {"sites_open": "Open data", "sites_preview": "Preview", "sites_atlas": "The map", "sites_boreale": "Homebrew", "sites_label": "Projects"},
    "fr": {"sites_label": "Les projets", "sites_open": "Données ouvertes", "sites_preview": "Préversion", "sites_atlas": "La carte"}
  }
})";
}   // namespace

int main()
{
    const auto fr = sites::read(FILE_TEXT, "fr");
    if (!CHECK(fr.size() == 2)) return CHECK_DONE("sites");
    CHECK(fr[0].title == "Les projets");
    CHECK(fr[0].sites[0].about == "Homebrew");   // not translated: English
    CHECK(fr[0].sites[0].state.empty());
    CHECK(fr[1].title == "Données ouvertes");
    CHECK(fr[1].sites.size() == 1);   // http and nameless left out
    CHECK(fr[1].sites[0].about == "La carte");
    CHECK(fr[1].sites[0].state == "Préversion");

    CHECK(sites::read(FILE_TEXT, "fr-BE")[1].title == "Données ouvertes");
    CHECK(sites::read(FILE_TEXT, "de")[1].title == "Open data");

    // Absent, broken, of a newer schema: nothing, without an error.
    CHECK(sites::read("", "fr").empty());
    CHECK(sites::read("[1]", "fr").empty());
    CHECK(sites::read(R"({"schema": 2, "groups": []})", "fr").empty());
    CHECK(sites::read(R"({"groups": []})", "fr").empty());

    CHECK(sites::tracked("https://boreale.dev/", "playguard") == "https://boreale.dev/?utm_source=playguard&utm_medium=qr");
    CHECK(sites::tracked("https://sdk.lantern.boreale.dev", "pulka") == "https://sdk.lantern.boreale.dev/?utm_source=pulka&utm_medium=qr");
    CHECK(sites::tracked("https://notboreale.dev/", "pulka") == "https://notboreale.dev/");
    CHECK(sites::tracked("https://github.com/boreale-labs", "pulka") == "https://github.com/boreale-labs");
    CHECK(sites::tracked("https://boreale.dev/?a=1", "pulka") == "https://boreale.dev/?a=1");

    return CHECK_DONE("sites");
}
