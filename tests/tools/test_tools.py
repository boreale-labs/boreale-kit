#!/usr/bin/env python3
"""The tools the apps share (tools/README.md), run as an app runs them: a
made-up app in a temporary folder, the kit's tools copied in its
library/boreale-kit. The desktop build, Xvfb and the website's code are
stand-ins; ImageMagick is the real one (its tests are skipped without it).

    python3 -m unittest discover -s tests/tools
"""
import json
import os
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
import zlib

KIT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAGICK = shutil.which("magick") or shutil.which("convert")


class ToolCase(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="boreale_tools_")
        self.addCleanup(tmp.cleanup)
        self.app = os.path.join(os.path.realpath(tmp.name), "app")
        self.tools = os.path.join(self.app, "library", "boreale-kit", "tools")
        shutil.copytree(os.path.join(KIT, "tools"), self.tools, ignore=shutil.ignore_patterns("__pycache__"))
        self.write("source/app_id.h", '#pragma once\n#define APP_NAME "KitTest"\n#define APP_ID   "kittest"\n'
                                      '#define APP_ENV  "KITTEST"\n')

    def path(self, rel):
        return os.path.join(self.app, rel)

    def write(self, rel, content, executable=False):
        path = self.path(rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb" if isinstance(content, bytes) else "w") as f:
            f.write(content)
        if executable:
            os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR)
        return path

    def read(self, rel):
        with open(self.path(rel), encoding="utf-8") as f:
            return f.read()

    def run_tool(self, name, *args, cwd=None, stdin=None, **env):
        """(exit status, output) of a tool, run from the app's folder."""
        command = [os.path.join(self.tools, name)] if name.endswith(".sh") else [sys.executable, os.path.join(self.tools, name)]
        clean = {k: v for k, v in os.environ.items()
                 if not k.startswith(("KITTEST_", "PERF_", "SITE_", "GITHUB_REPOSITORY", "BOREALE_"))}
        p = subprocess.run([*command, *args], cwd=cwd or self.app, env=clean | env, text=True, input=stdin,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return p.returncode, p.stdout


class AppIdentity(ToolCase):
    def test_the_app_around_the_submodule(self):
        # From any folder: the app is the one that holds the kit.
        rc, out = self.run_tool("app_identity.py", cwd="/")
        self.assertEqual((rc, out.split("\n")), (0, [self.app, "KitTest", "kittest", "KITTEST", ""]))

    def test_named_app(self):
        self.write("other/source/app_id.h", '#define APP_NAME "O"\n#define APP_ID "o"\n#define APP_ENV "OO"\n')
        rc, out = self.run_tool("app_identity.py", BOREALE_APP_ROOT=self.path("other"))
        self.assertEqual((rc, out.split()), (0, [self.path("other"), "O", "o", "OO"]))

    def test_no_app(self):
        os.remove(self.path("source/app_id.h"))
        rc, out = self.run_tool("app_identity.py")
        self.assertEqual(rc, 1)
        self.assertIn("app_id.h", out)


class CheckNro(ToolCase):
    @staticmethod
    def nro(lny2=1, romfs=True):
        code = bytearray(0x100)
        struct.pack_into("<I", code, 4, 0x80)
        code[0x10:0x14] = b"NRO0"
        struct.pack_into("<I", code, 0x18, len(code))
        code[0x80:0x84] = b"MOD0"
        if lny2 is not None:
            code[0xB4:0xB8] = b"LNY2"
            struct.pack_into("<I", code, 0xB8, lny2)
        if not romfs:
            return bytes(code)
        assets = bytearray(0x38)
        assets[:4] = b"ASET"
        struct.pack_into("<QQ", assets, 0x28, 0x38, 4)
        return bytes(code + assets + b"RFS0")

    def check(self, *args, **nro):
        self.write("app.nro", self.nro(**nro))
        return self.run_tool("check_nro.py", *args, "app.nro")

    def test_binaries(self):
        self.assertEqual(self.check("--romfs")[0], 0)
        self.assertEqual(self.check(romfs=False)[0], 0)
        for nro, why in ((dict(romfs=False), "no RomFS"), (dict(lny2=None), "no LNY2"), (dict(lny2=0), "below 1")):
            rc, out = self.check("--romfs", **nro)
            self.assertEqual(rc, 1)
            self.assertIn(why, out)


@unittest.skipUnless(MAGICK, "needs ImageMagick")
class Visual(ToolCase):
    def setUp(self):
        super().setUp()
        os.symlink(os.path.join(KIT, "library", "aurore"), self.path("library/aurore"))
        self.write("tests/visual/smoke/SCREENS", "home\nabout\n")
        self.shot("shots/home.png")
        self.shot("shots/about.png")

    def shot(self, rel, clock="12:34", size="21.5", baseline=692, box=None):
        """A 1280x720 screen with the footer's clock, and a box when given."""
        os.makedirs(os.path.dirname(self.path(rel)), exist_ok=True)
        font = os.path.join(KIT, "library", "aurore", "resources", "font", "aurore_text.ttf")
        cmd = ["magick"] if shutil.which("magick") else ["convert"]
        cmd += ["-size", "1280x720", "xc:#202020", "-fill", "white", "-font", font, "-pointsize", size,
                "-annotate", f"+55+{baseline}", clock]
        if box:
            cmd += ["-draw", f"rectangle {box}"]
        subprocess.run([*cmd, self.path(rel)], check=True)

    def keep(self):
        rc, out = self.run_tool("visual_refs.py", "keep", "shots", "smoke")
        self.assertEqual(rc, 0, out)
        return out

    def check(self, *args):
        return self.run_tool("visual_check.py", "shots", ".visual-refs/smoke", "--screens", "tests/visual/smoke/SCREENS",
                             "--scenario", "smoke", *args)

    def test_keep_then_compare(self):
        self.assertIn("added home", self.keep())
        self.shot("shots/home.png", clock="09:58")   # only the clock moved
        rc, out = self.check()
        self.assertEqual(rc, 0, out)
        self.shot("shots/home.png", box="400,300 500,400")
        rc, out = self.check()
        self.assertEqual(rc, 1)
        self.assertIn("1 screen(s) changed: home", out)
        self.assertTrue(os.path.exists(self.path("shots/visual_diff/home.png")))
        rc, out = self.check("--expected", "smoke/home")
        self.assertEqual(rc, 0, out)
        self.assertIn("announced: home", out)

    def test_larger_clock(self):
        # The larger text's clock, in the screen and redrawn in its reference:
        # both are larger ones, or every larger-text screen would change.
        self.shot("shots/home.png", size="24.725", baseline=693)
        self.keep()
        rc, out = self.check("--max-pixels", "0")
        self.assertEqual(rc, 0, out)

    def test_refs_folder(self):
        rc, out = self.run_tool("visual_refs.py", "keep", "shots", "smoke", KITTEST_VISUAL_REFS=self.path("mine"))
        self.assertEqual(rc, 0, out)
        self.assertTrue(os.path.exists(self.path("mine/smoke/home.png")))
        self.assertFalse(os.path.exists(self.path(".visual-refs")))

    def test_zip_fetch_diff(self):
        self.keep()
        rc, out = self.run_tool("visual_refs.py", "zip", ".visual-refs", "dist/kittest-screens.zip")
        self.assertEqual(rc, 0, out)
        with zipfile.ZipFile(self.path("dist/kittest-screens.zip")) as z:
            self.assertEqual(z.namelist(), ["smoke/about.png", "smoke/home.png"])
        rc, out = self.run_tool("visual_refs.py", "--refs", "fetched", "fetch", "--zip", "dist/kittest-screens.zip")
        self.assertEqual(rc, 0, out)
        self.assertTrue(os.path.exists(self.path("fetched/smoke/home.png")))

        self.shot("shots/home.png", box="400,300 500,400")
        self.keep()
        # The release page's sparse checkout: no source/, nor any name needed.
        shutil.rmtree(self.path("source"))
        rc, out = self.run_tool("visual_refs.py", "diff", "fetched", ".visual-refs", "--json", "d.json", "--sheet", "d.png")
        self.assertEqual(rc, 0, out)
        self.assertEqual(json.loads(self.read("d.json")), {"changed": ["smoke/home"], "new": [], "gone": [], "sheet": "d.png"})
        # No Aurore, and no font on the system either: the sheet still comes out.
        os.remove(self.path("library/aurore"))
        os.remove(self.path("d.png"))
        self.write("bin/fc-match", "#!/bin/sh\nexit 1\n", True)
        rc, out = self.run_tool("visual_refs.py", "diff", "fetched", ".visual-refs", "--sheet", "d.png",
                                PATH=self.path("bin") + os.pathsep + os.environ["PATH"])
        self.assertEqual(rc, 0, out)
        self.assertIn("no font", out)
        self.assertTrue(os.path.exists(self.path("d.png")))

    def test_diff_not_compared(self):
        # A comparison that could not be made is an error, never "0 changed".
        self.keep()
        shutil.copytree(self.path(".visual-refs"), self.path("before"))
        os.makedirs(self.path("empty"))
        rc, out = self.run_tool("visual_refs.py", "diff", "before", ".visual-refs", PATH=self.path("empty"))
        self.assertNotEqual(rc, 0, out)
        self.assertIn("ImageMagick is needed", out)
        self.write("before/smoke/home.png", b"not an image")
        rc, out = self.run_tool("visual_refs.py", "diff", "before", ".visual-refs", "--json", "d.json")
        self.assertNotEqual(rc, 0, out)
        self.assertIn("smoke: not compared: home", out)
        self.assertFalse(os.path.exists(self.path("d.json")))


class Perf(ToolCase):
    """perf_frames.sh with stand-ins for the display's programs: the app
    writes what it was given, then the frames."""

    def setUp(self):
        super().setUp()
        self.write("build-desktop/kittest", '#!/bin/bash\nenv > env.txt\n'
                                            'for i in 1 2 3; do echo "$i 1000 ${KITTEST_CALLS:-100} 10 20 30"; done > stats.tmp\n'
                                            'mv stats.tmp "$KITTEST_SIM_STATS"\n', True)
        for name, body in (("xvfb-run", 'shift 3; exec "$@"'), ("dbus-run-session", 'shift; exec "$@"'),
                           ("xdotool", 'echo "$2" >> keys.txt'), ("sleep", ""),
                           # No sleep, but the app has written its frames when the screenshot is taken.
                           ("import", 'for i in {1..200}; do [ -f "$(dirname "$3")/stats.txt" ] && break; /bin/sleep 0.05; done')):
            self.write(f"bin/{name}", f"#!/bin/bash\n{body}\n", True)
        self.bin = self.path("bin") + os.pathsep + os.environ["PATH"]

    def frames(self, *args, **env):
        rc, out = self.run_tool("perf_frames.sh", "one", *args, PATH=self.bin, **env)
        self.assertEqual(rc, 0, out)
        self.assertIn("100 draw calls" if not args and "KITTEST_CALLS" not in env else "draw calls", out)
        return dict(l.split("=", 1) for l in self.read("build-desktop/perf/one/run/env.txt").splitlines() if "=" in l)

    def test_the_app_run(self):
        got = self.frames(PERF_KEYS="Down Right", PERF_THEME="light")
        self.assertEqual((got["KITTEST_SIM_NOW"], got["KITTEST_SIM_STILL_FOCUS"], got["TZ"]), ("1791475200", "1", "UTC"))
        self.assertEqual(self.read("build-desktop/perf/one/run/keys.txt").split(), ["Down", "Right"])
        self.assertEqual(json.loads(self.read("build-desktop/perf/one/run/kittest_data/config.json"))["theme"], "light")

    def test_app_env(self):
        self.write("tests/perf/app.env", "# what this app needs\n\nPERF_KEYS=Down\nKITTEST_SIM_VERSION=1.0.0:1a2b3c4 x\n"
                                         "KITTEST_SIM_SPEED=0\nKITTEST_SIM_LATEST=offline")
        got = self.frames("KITTEST_SIM_LATEST=line", KITTEST_SIM_SPEED="2")
        self.assertEqual(got["KITTEST_SIM_VERSION"], "1.0.0:1a2b3c4 x")
        self.assertEqual((got["KITTEST_SIM_SPEED"], got["KITTEST_SIM_LATEST"]), ("2", "line"))
        self.assertEqual(self.read("build-desktop/perf/one/run/keys.txt").split(), ["Down"])
        self.frames(PERF_KEYS="")   # set, though empty: no key
        self.assertFalse(os.path.exists(self.path("build-desktop/perf/one/run/keys.txt")))
        self.write("tests/perf/app.env", "not a line\n")
        self.assertEqual(self.run_tool("perf_frames.sh", "one", PATH=self.bin)[0], 1)

    def budget(self, *args, calls=100):
        return self.run_tool("draw_budget.py", *args, PATH=self.bin, KITTEST_CALLS=str(calls))

    def reference(self, **doc):
        self.write("tests/perf/draw_budget.json", json.dumps({"schema": 1, "screens": {"home": {"keys": ""}}} | doc))

    def test_budget(self):
        self.reference(note="kept")
        rc, out = self.budget()
        self.assertEqual(rc, 1)
        self.assertIn("no reference for this screen", out)
        self.assertEqual(self.budget("--update")[0], 0)
        self.assertEqual(json.loads(self.read("tests/perf/draw_budget.json")),
                         {"schema": 1, "screens": {"home": {"keys": "", "draw_calls": 100, "triangles": 60}}, "note": "kept"})
        self.assertEqual(self.budget(calls=105)[0], 0)
        rc, out = self.budget(calls=106)
        self.assertEqual(rc, 1)
        self.assertIn("over the reference 100", out)
        rc, out = self.budget(calls=90)
        self.assertEqual(rc, 0)
        self.assertIn("::notice", out)
        got = self.read("build-desktop/perf/budget-home/run/env.txt")
        self.assertIn("KITTEST_SIM_NO_FESTIVE=1", got)
        self.assertIn('"redraw_on_demand":false', self.read("build-desktop/perf/budget-home/run/kittest_data/config.json"))

    def test_budget_refusals(self):
        for doc, why in ((dict(schema=2), "newer"), (dict(screens={"home": {"draw_calls": 1, "triangles": 1}}), "no `keys`"),
                         (dict(screens={"a": {"keys": ""}, "b": {"keys": "Down"}}), "measures the same")):
            self.reference(**doc)
            before = self.read("tests/perf/draw_budget.json")
            rc, out = self.budget("--update")
            self.assertEqual(rc, 1, out)
            self.assertIn(why, out)
            self.assertEqual(self.read("tests/perf/draw_budget.json"), before)
        self.assertEqual(self.budget("--only", "nowhere")[0], 2)


class WebParams(ToolCase):
    def setUp(self):
        super().setUp()
        self.write("source/a.cpp", 'sim_env("KITTEST_SIM_FW"); static const bool once = sim_env_flag("KITTEST_SIM_ONCE");')
        self.write("library/boreale-kit/source/b.cpp", 'static const bool k = sim_env_flag(APP_ENV "_SIM_KIT");')
        self.write("library/aurore/library/lib/cadran/c.cpp", 'ui::env_flag("DOCKED")')
        self.write("library/aurore/library/include/aurore/cadran/ui/prefs.hpp", 'LANGUAGES[] = { "system", "en-US" };')
        self.write("docs/contributing/simulator.md", " ".join(f"`KITTEST_SIM_{v}`" for v in ("FW", "ONCE", "KIT", "DOCKED")))
        self.params = [{"name": n, "group": "g", "type": "text"} for n in ("fw", "once", "kit", "docked")]
        self.params.append({"name": "lang", "config": True, "group": "g", "type": "select", "options": ["en-US"]})

    def check(self):
        labels = {p["name"]: {"label": "x", "options": {o: "x" for o in p.get("options", [])}} for p in self.params}
        self.write("web/params.json", json.dumps({"groups": [{"id": "g"}], "params": self.params}))
        self.write("web/i18n/en-US.json", json.dumps({"groups": {"g": "x"}, "params": labels}))
        return self.run_tool("check_web_params.py", ".")

    def test_every_variable(self):
        rc, out = self.check()
        self.assertEqual(rc, 0, out)
        self.assertIn("4 variables, 1 settings", out)
        self.params.pop(0)
        rc, out = self.check()
        self.assertEqual(rc, 1)
        self.assertIn("KITTEST_SIM_FW is read in source/ but has no entry", out)

    def test_live(self):
        for p in self.params[:3]:
            p["live"] = True
        rc, out = self.check()
        self.assertEqual(rc, 1)
        self.assertIn("reads KITTEST_SIM_ONCE once only", out)
        self.assertIn("reads KITTEST_SIM_KIT once only", out)
        self.assertNotIn("KITTEST_SIM_FW", out)


class SimulatorAudience(ToolCase):
    PAGE = "<head><meta content=\"connect-src 'self';\"></head>"

    def setUp(self):
        super().setUp()
        self.write("library/boreale-site/boreale_site/__init__.py",
                   'UMAMI_GATEWAY = "https://gateway.example.org"\n'
                   "class Site:\n"
                   "    def __init__(self, app, url): self.app, self.host = app, url or 'kit.example.org'\n"
                   "    def audience(self, root): return f'<script src=\"{root}{self.app}.js\"></script>'\n")
        self.write("out/simulator/index.html", self.PAGE)

    def test_counted_once(self):
        for _ in range(2):   # main's page, counted already, is left as it is
            rc, out = self.run_tool("simulator_audience.py", "out/simulator")
            self.assertEqual(rc, 0, out)
        html = self.read("out/simulator/index.html")
        self.assertEqual(html.count("../kittest.js"), 1)
        self.assertIn("connect-src 'self' https://gateway.example.org;", html)

    def test_preview(self):
        rc, out = self.run_tool("simulator_audience.py", "out/simulator", SITE_NOINDEX="1")
        self.assertEqual(rc, 0, out)
        self.assertEqual(self.read("out/simulator/index.html"), self.PAGE)


class StillEnglish(ToolCase):
    """check_resources.py on a made-up catalog of its own."""

    def check(self, french, same):
        texts = {"en-US": {"a": {"run": "Run", "size": "{2}/{3}"}}, "fr": {"a": {"run": french, "size": "{2}/{3}"}}}
        for lang, catalog in texts.items():
            self.write(f"resources/i18n/{lang}/kit.json", json.dumps(catalog))
        self.write("source/a.cpp", 'kit_text::str("a/run"); kit_text::str("a/size"); "a/";')
        self.write("tools/same_as_english.json", json.dumps(same))
        return self.run_tool("check_resources.py")[1]

    def test_a_text_left_in_english(self):
        self.assertIn("fr: a/run is still in English", self.check("Run", {}))
        self.assertNotIn("a/size", self.check("Run", {}))   # no word in it
        self.assertNotIn("a/run", self.check("Lancer", {}))

    def test_a_text_said_as_in_english(self):
        self.assertNotIn("a/run", self.check("Run", {"a/run": ["fr"]}))
        self.assertNotIn("a/run", self.check("Run", {"a/run": "*"}))

    def test_a_list_out_of_date(self):
        self.assertIn("fr: a/run is translated", self.check("Lancer", {"a/run": ["fr"]}))
        self.assertIn("lists a/gone", self.check("Lancer", {"a/gone": "*"}))
        self.assertIn("names xx", self.check("Run", {"a/run": ["fr", "xx"]}))


RELEASE_NOTES = """## [2.0.0](https://github.com/o/r/compare/v1.0.0...v2.0.0) (2026-01-01)

### 🚀 Features

* **timer:** a thing ([#12](https://github.com/o/r/issues/12))

### 📚 Documentation

* **readme:** a word
"""

# FAKE/<tag>/ holds a release's assets; what it does not know fails, as gh
# does for what a release does not have.
FAKE_GH = r"""#!/bin/bash
echo "$*" >> "$FAKE/calls"
case "$1 $2" in
  "release view")
    case "$*" in
      *"--json isDraft,isImmutable"*) echo "${DRAFT:-false} ${LOCKED:-false}" ;;
      *"--json body"*) cat "$FAKE/notes.md" ;;
      *"--json assets --jq"*) [ -z "${FAIL_LIST:-}" ] && ls "$FAKE/$3" ;;
      *) exit 1 ;;
    esac ;;
  "release download") mkdir -p "$7"; cp "$FAKE/$3/$5" "$7/" ;;
  "release upload") [ -z "${FAIL_UPLOAD:-}" ] && cp "$5" "$FAKE/$3/" ;;
  "release edit") while [ $# -gt 0 ]; do [ "$1" != --notes-file ] || cp "$2" "$FAKE/page.md"; shift; done ;;
  *) exit 1 ;;
esac
"""


class ReleasePage(ToolCase):
    """release_page.sh on two made-up releases served from a folder by a
    stand-in for gh: no network, nothing published."""

    def setUp(self):
        super().setUp()
        self.write("fake/notes.md", RELEASE_NOTES)
        self.write("bin/gh", FAKE_GH, executable=True)

    @staticmethod
    def png(grey):
        """A 64x36 image of one grey."""
        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        rows = (b"\0" + bytes([grey]) * 64) * 36
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 36, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))

    def releases(self, before, now):
        """v1.0.0 and v2.0.0, with one screen of that grey (None: no zip)."""
        for tag, grey in (("v1.0.0", before), ("v2.0.0", now)):
            os.makedirs(self.path(f"fake/{tag}"))
            if grey is not None:
                with zipfile.ZipFile(self.path(f"fake/{tag}/kittest-screens.zip"), "w") as z:
                    z.writestr("smoke/01.png", self.png(grey))

    def path_without_imagemagick(self):
        """The tools the script needs, and no ImageMagick."""
        for tool in ("bash", "python3", "unzip", "sed", "head", "mktemp", "dirname", "cat", "cmp", "grep", "ls",
                     "cp", "mkdir"):
            os.symlink(shutil.which(tool), self.path(f"bin/{tool}"))
        return self.path("bin")

    def lay_out(self, path=None, **env):
        """The page published, the script's `screens` output and its log."""
        rc, log = self.run_tool("release_page.sh", "v2.0.0", "--apply", **{
            "PATH": path or self.path("bin") + os.pathsep + os.environ["PATH"], "FAKE": self.path("fake"),
            "GH_REPO": "o/r", "GITHUB_SERVER_URL": "https://github.com", "GITHUB_OUTPUT": self.path("output"),
            "GITHUB_STEP_SUMMARY": self.path("summary"), "RELEASE_DISCUSSION_CATEGORY": "none",
            "OPENROUTER_API_KEY": "", **env})
        # Whatever happens to the image, the page is laid out.
        self.assertEqual(rc, 0, log)
        titled = "release edit v2.0.0 --title KitTest 2.0.0" in self.read("fake/calls")
        held = env.get("DRAFT") == "true" and "screens=missing" in self.read("output")
        self.assertEqual(titled, not held, log)
        return self.read("fake/page.md"), self.read("output").strip(), log

    def attached(self):
        return os.path.exists(self.path("fake/v2.0.0/kittest-screens-changed.png"))

    def test_the_app_and_its_words(self):
        self.releases(None, None)
        self.write(".github/release-notes/2.0.0.md", "### 🌟 Highlights\n\nIn short.\n\n* 🚀 **Timer**: a thing.\n")
        self.write(".github/release-notes/install.md",
                   "## 📦 Install\n\n[zip]({dl}/kittest.zip){size:kittest.zip} [help](https://example.org/{utm}) {other}{firmware}\n")
        page, _, log = self.lay_out()
        self.assertIn('<a href="https://github.com/o/r/releases/download/v2.0.0/kittest.zip"><b>Download kittest.zip</b></a>', page)
        self.assertIn('<a href="#-install">how to install</a>', page)
        self.assertIn("* 🚀 **Timer**:  \n  A thing.", page)
        self.assertIn("## 📦 Install\n\n[zip](https://github.com/o/r/releases/download/v2.0.0/kittest.zip) "
                      "[help](https://example.org/?utm_source=release&utm_medium=release-notes&utm_campaign=v2.0.0) {other}\n", page)
        self.assertIn("{other} is not a field", log)
        self.assertIn("gh attestation verify kittest.nro -R o/r", page)
        # Laid out again from its own page: nothing to edit.
        self.write("fake/notes.md", page)
        self.assertIn("already has this page", self.lay_out()[2])

    def test_no_words(self):
        self.releases(None, None)
        page, _, log = self.lay_out(OPENROUTER_API_KEY="unused")   # no about.md: the model is not called
        self.assertNotIn("nstall", page)
        self.assertNotIn("OpenRouter gave none", log)
        self.assertIn("no about.md", self.read("summary"))
        self.assertIn("<b>Every change in 2.0.0</b> (1 change)", page)
        self.assertIn("For contributors: docs</b> (1 change)", page)

    def test_summary_without_about(self):
        rc, out = self.run_tool("summarize_release.py", "2.0.0", ".github/release-notes", OPENROUTER_API_KEY="unused",
                                stdin=RELEASE_NOTES)
        self.assertEqual(rc, 1)
        self.assertIn("about.md", out)

    def test_nothing_to_summarize(self):
        notes = "## 2.0.0 (2026-01-01)\n\n### 📚 Documentation\n\n* **readme:** a word\n"
        rc, _ = self.run_tool("summarize_release.py", "2.0.0", ".github/release-notes", stdin=notes)
        self.assertEqual(rc, 3)

    @unittest.skipUnless(MAGICK, "needs ImageMagick")
    def test_screens_attached(self):
        self.releases(20, 220)
        page, screens, log = self.lay_out()
        self.assertEqual((screens, self.attached()), ("screens=ok", True), log)
        self.assertIn("/releases/download/v2.0.0/kittest-screens-changed.png", page)
        self.assertIn("[`kittest-screens.zip`]", page)

    @unittest.skipUnless(MAGICK, "needs ImageMagick")
    def test_no_screen_changed(self):
        self.releases(20, 20)
        page, screens, log = self.lay_out()
        self.assertEqual((screens, self.attached()), ("screens=none", False), log)
        self.assertNotIn("::error", log)
        self.assertNotIn("On screen", page)

    @unittest.skipUnless(MAGICK, "needs ImageMagick")
    def test_upload_refused(self):
        self.releases(20, 220)
        _, screens, log = self.lay_out(FAIL_UPLOAD="1")
        self.assertEqual(screens, "screens=missing", log)
        self.assertIn("::error", log)

    @unittest.skipUnless(MAGICK, "needs ImageMagick")
    def test_draft(self):
        self.releases(20, 220)
        _, screens, _ = self.lay_out(DRAFT="true", RELEASE_DISCUSSION_CATEGORY="Announcements")
        self.assertEqual((screens, self.attached()), ("screens=ok", True))
        self.assertNotIn("--discussion-category", self.read("fake/calls"))

    def test_draft_without_its_image_keeps_its_title(self):
        self.releases(20, 220)
        self.assertEqual(self.lay_out(DRAFT="true", FAIL_LIST="1")[1], "screens=missing")

    @unittest.skipUnless(MAGICK, "needs ImageMagick")
    def test_locked_release_keeps_its_image(self):
        self.releases(20, 220)
        self.write("fake/v2.0.0/kittest-screens-changed.png", "sent before")
        page, screens, _ = self.lay_out(LOCKED="true")
        self.assertEqual(screens, "screens=ok")
        self.assertIn("kittest-screens-changed.png", page)
        self.assertNotIn("release upload", self.read("fake/calls"))

    def test_without_imagemagick(self):
        # Same names on both sides: it must not read as "0 changed".
        self.releases(20, 220)
        _, screens, log = self.lay_out(path=self.path_without_imagemagick())
        self.assertEqual((screens, self.attached()), ("screens=missing", False), log)
        self.assertIn("ImageMagick is needed", log)

    def test_assets_not_listed(self):
        self.releases(20, 220)
        self.assertEqual(self.lay_out(FAIL_LIST="1")[1], "screens=missing")

    def test_previous_release_without_screens(self):
        self.releases(None, 220)
        _, screens, log = self.lay_out()
        self.assertEqual((screens, self.attached()), ("screens=none", False), log)
        self.assertNotIn("::error", log)



if __name__ == "__main__":
    unittest.main()
