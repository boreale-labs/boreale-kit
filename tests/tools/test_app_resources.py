"""app_resources.py: the checks every app shares, on a made-up app."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")

PREFS = "library/aurore/library/include/aurore/cadran/ui/prefs.hpp"
EN = {
    "tabs": {"home": "Home"},
    "home": {"title": "Home", "count": "{} games", "count_one": "One game"},
    "days": {"0": "Monday", "1": "Sunday"},
    "help": {"sound": {"what": "Sound", "advice": "Keep it on"}},
}
CODE = """
#define SIM getenv("DEMO_SIM_OFFLINE")
static const char* KEYS[] = { "demo/tabs/home", "demo/home/title", "demo/home/count", "demo/home/count_one" };
auto day = "demo/days/{}";
auto help = "demo/help/sound";
void more() { app::doc_url("guide", "first-steps"); }
"""
LAYOUT = '<aurore:Box><aurore:Label id="dash_title" text="@i18n/demo/home/title"/></aurore:Box>'
ACTIVITY = """
class Home {
    CONTENT_FROM_XML_RES("activity/home.xml");
    AURORE_BIND(aurore::Label, title, "dash_title");
};
"""

# An app's tools/check_resources.py with nothing of its own but what a test gives it.
SCRIPT = """
import os, sys
sys.path.insert(0, {tools!r})
import app_resources

class Rules(app_resources.AppRules):
    def dynamic_keys(self, check):
        return {{"days/": app_resources.numbers(2)}}
{extra}
app_resources.main(Rules())
"""


class AppResources(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = tmp.name
        self.write("source/app_id.h", '#define APP_NAME "Demo"\n#define APP_ID "demo"\n#define APP_ENV "DEMO"\n')
        for lang in ("en-US", "fr"):
            self.catalog(lang, EN)
        self.write(PREFS, 'const char* LANGUAGES[] = { "system", "en-US", "fr" };\n')
        self.write("source/keys.cpp", CODE)
        self.write("source/activity/home.hpp", ACTIVITY)
        self.write("resources/xml/activity/home.xml", LAYOUT)
        self.write("library/boreale-kit/resources/i18n/en-US/kit.json", '{"hello": "Hello {2}"}')
        self.write("source/util/config.cpp", 'j["theme"] = theme; read_string(j, "theme");\n')
        self.write("docs/config.md", "| `theme` | the theme |\n")
        self.write("docs/guide.md", "# Guide\n\n## First steps\n")
        self.write("docs/contributing/simulator.md", "`DEMO_SIM_OFFLINE`: no network.\n")
        self.write("docs/contributing/tests.md",
                   "`desktop_smoke.py <out-dir> [home]`\n\n  - `home` — the home screen\n")
        self.write("tools/desktop_smoke.py", 'if SCENARIO == "home":\n    pass\n')

    def write(self, rel, text):
        path = os.path.join(self.root, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)

    def append(self, rel, text):
        with open(os.path.join(self.root, rel), "a", encoding="utf-8") as f:
            f.write(text)

    def catalog(self, lang, content):
        self.write(f"resources/i18n/{lang}/demo.json", json.dumps(content, ensure_ascii=False))

    def check(self, extra=""):
        self.write("tools/check_resources.py", SCRIPT.format(tools=TOOLS, extra=extra))
        p = subprocess.run([sys.executable, "tools/check_resources.py"], cwd=self.root, capture_output=True, text=True)
        self.assertEqual(p.stderr, "")
        return p.returncode, p.stdout

    def assert_says(self, *lines, extra="", code=1):
        rc, out = self.check(extra)
        for line in lines:
            self.assertIn(line, out)
        self.assertEqual(rc, code, out)

    def test_a_sound_app_passes(self):
        self.assertEqual(self.check(), (0, "resources check: 0 error(s)\n"))

    def test_catalogs(self):
        fr = json.loads(json.dumps(EN))
        fr["home"] = {"title": "Accueil", "count": "jeux", "count_one": "Un jeu", "extra_one": "salvo(s)"}
        del fr["days"]["1"]
        fr["tabs"]["home"] = "x" * 17
        self.catalog("fr", fr)
        self.catalog("de", EN)
        self.assert_says("fr is missing days/1", "fr has extra key home/extra_one",
                         "fr: placeholder count differs for home/count", "fr: home/extra_one has no home/extra",
                         'marks a plural in brackets ("(s)")', "is 17 columns wide",
                         "resources/i18n/de is not in ui::LANGUAGES")

    def test_european_portuguese_and_bad_json(self):
        self.catalog("pt-BR", {"cadran": {"a": "o ecrã"}})
        self.write("resources/i18n/de/demo.json", "{")
        self.assert_says('pt-BR: cadran/a says "ecrã"', "resources/i18n/de/demo.json:")

    def test_keys(self):
        self.append("source/keys.cpp", 'auto a = "demo/home/nope"; auto b = "demo/months/{}";\n')
        for lang in ("en-US", "fr"):
            self.catalog(lang, dict(EN, unused="Unused"))
        self.assert_says("unknown i18n key demo/home/nope", "no key under prefix demo/months/{}",
                         "a key is built at runtime under demo/months/", "unused i18n key demo/unused")

    def test_the_apps_wording_of_the_kits_texts(self):
        for lang in ("en-US", "fr"):
            self.catalog(lang, dict(EN, kit={"hello": "Hi", "nope": "x"}))
        self.assert_says("unused i18n key demo/kit/hello", "unused i18n key demo/kit/nope")
        self.assert_says("demo/kit/hello has other arguments than the kit's text",
                         "demo/kit/nope words a text the kit does not have",
                         extra="    words_kit_texts = True\n")

    def test_layouts(self):
        self.write("resources/xml/activity/home.xml", '<aurore:Box><aurore:Label paddingTop="1" id="dash_other"/></aurore:Box>')
        self.write("source/tab/home_tab.cpp", 'park("dash_title");\n')
        self.write("resources/xml/unused.xml", "<a>")
        self.write("resources/img/unused.png", "x")
        self.assert_says("does not support padding attributes", 'AURORE_BIND id "dash_title" is not in',
                         '"dash_title" names no view', "resources/xml/unused.xml is never loaded",
                         "unused.xml: no element found", "resources/img/unused.png is never used")

    def test_docs_against_code(self):
        self.append("source/keys.cpp", '// app::doc_url("guide", "gone") getenv("DEMO_SIM_NEW") /blob/main/docs/x\n')
        self.append("source/util/config.cpp", 'j["hidden"] = 1; s_file.erase("old"); read_bool(j, "old");\n')
        self.append("tools/desktop_smoke.py", 'if SCENARIO in ("extra-one",):\n    pass\n')
        self.assert_says("links to guide#gone", "links to docs/ by itself", "the code reads DEMO_SIM_NEW",
                         "config.cpp keeps `hidden`", "has the scenario extra-one")
        self.assertNotIn("`old`", self.check()[1])

    def test_an_app_bound_to_link_to_its_website(self):
        self.write("source/keys.cpp", CODE.replace('app::doc_url("guide", "first-steps");', ""))
        self.assertEqual(self.check()[0], 0)
        self.assert_says('no app::doc_url("page", ...) found', extra="    doc_url_to_website = True\n")

    def test_files_no_build_ships(self):
        self.write("x/prod.keys", "k")
        self.write("x/game.nsp", "g")
        self.write("x/font.ttf", "Nintendo")
        self.write("build-web/other.keys", "k")
        rc, out = self.check()
        self.assertEqual((rc, out.count("ERROR:")), (1, 3), out)

    def test_emoji_of_the_notes(self):
        self.write("CHANGELOG.md", "- \U0001F9FF new\n")
        self.assert_says("WARNING: CHANGELOG.md", code=0)
        self.assert_says("ERROR: CHANGELOG.md", extra="    missing_emoji_fails = True\n")

    def test_the_apps_own_rules_are_called(self):
        hooks = ("catalogs_loaded(self, check)", "translation(self, check, lang, cat)", "translations(self, check)",
                 "texts(self, check)", "code(self, check)", "config(self, check)", "files(self, check)")
        extra = "".join(f"    def {h}:\n        check.errors.append('{h.split('(')[0]} ran')\n" for h in hooks)
        extra += ("    def theme_keys(self, check):\n        return {'demo/theme/one'}\n"
                  "    def code_key(self, check, key, path):\n        return key.startswith('demo/dial/')\n"
                  "    def image_is_named(self, check, rel):\n        return rel == 'img/by_id.png'\n")
        self.append("source/keys.cpp", 'auto t = "demo/theme/one"; auto d = "demo/dial/two";\n')
        self.write("resources/img/by_id.png", "x")
        rc, out = self.check(extra)
        self.assertEqual(rc, 1)
        for h in hooks:
            self.assertIn(f"{h.split('(')[0]} ran", out)
        self.assertNotIn("unknown i18n key", out)
        self.assertNotIn("by_id", out)


if __name__ == "__main__":
    unittest.main()
