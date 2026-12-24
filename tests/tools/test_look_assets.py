"""looks/: the fonts have the letters the catalogs need, the inks read on the
landscapes, and nothing grows unseen. The standard library alone, and ImageMagick
for the pixels (tools/look_assets.py, which makes the files, needs
more)."""
import glob
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import unittest

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
LOOKS = os.path.join(ROOT, "looks")
FROM_THE_CONSOLE = {"ja", "ko", "zh-Hans", "zh-Hant"}   # scripts read from the system's fonts

spec = importlib.util.spec_from_file_location("look_assets", os.path.join(ROOT, "tools/look_assets.py"))
look_assets = importlib.util.module_from_spec(spec)
spec.loader.exec_module(look_assets)


def tables(data):
    count = struct.unpack(">H", data[4:6])[0]
    for i in range(count):
        tag, _, offset, length = struct.unpack(">4sLLL", data[12 + 16 * i:28 + 16 * i])
        yield tag.decode(), data[offset:offset + length]


def characters(path):
    """The code points a TrueType font maps to a glyph (cmap formats 4 and 12)."""
    with open(path, "rb") as file:
        cmap = dict(tables(file.read()))["cmap"]
    found = set()
    for i in range(struct.unpack(">H", cmap[2:4])[0]):
        sub = cmap[struct.unpack(">L", cmap[8 + 8 * i:12 + 8 * i])[0]:]
        kind = struct.unpack(">H", sub[:2])[0]
        if kind == 4:
            n = struct.unpack(">H", sub[6:8])[0] // 2
            ends = struct.unpack(f">{n}H", sub[14:14 + 2 * n])
            starts = struct.unpack(f">{n}H", sub[16 + 2 * n:16 + 4 * n])
            for start, end in zip(starts, ends):
                found.update(range(start, end + 1))
        elif kind == 12:
            for j in range(struct.unpack(">L", sub[12:16])[0]):
                start, end, _ = struct.unpack(">LLL", sub[16 + 12 * j:28 + 12 * j])
                found.update(range(start, end + 1))
    return found - {0xFFFF}


def letters(value):
    if isinstance(value, dict):
        return set().union(*map(letters, value.values())) if value else set()
    return {ord(c) for c in value if c.isalpha() or c.isdigit()} if isinstance(value, str) else set()


def ideographic(point):
    return point >= 0x2E80


class Fonts(unittest.TestCase):
    def test_every_letter_of_the_catalogs(self):
        languages = set()
        for path in glob.glob(f"{ROOT}/resources/i18n/*/*.json"):
            language = os.path.basename(os.path.dirname(path))
            languages.add(language)
            if language in FROM_THE_CONSOLE:
                continue
            with open(path, encoding="utf-8") as file:
                needed = {p for p in letters(json.load(file)) if not ideographic(p)}
            for name, parts in look_assets.FONTS.items():
                asked = set().union(*(part[2] for part in parts))
                has = characters(f"{LOOKS}/{name}")
                missing = {p for p in needed & asked if p not in has}
                missing |= {p for p in needed - has if p < 0x2000}
                self.assertEqual("", "".join(map(chr, sorted(missing))), f"{name}, {language}")
        self.assertEqual(15, len(languages))

    def test_figures(self):
        for name in look_assets.FONTS:
            self.assertLessEqual(set(map(ord, "0123456789,.:%+-")), characters(f"{LOOKS}/{name}"), name)

    def test_licences(self):
        for name, parts in look_assets.FONTS.items():
            for upstream, *_ in parts:
                licence = f"{LOOKS}/{os.path.dirname(name)}/OFL-{upstream.split('[')[0]}.txt"
                with open(licence, encoding="utf-8") as file:
                    self.assertIn("SIL Open Font License, Version 1.1", file.read())

    def test_weight(self):
        for name in look_assets.FONTS:
            self.assertLess(os.path.getsize(f"{LOOKS}/{name}"), 64 * 1024, name)


def luminance(r, g, b):
    def linear(c):
        c /= 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)


def contrast(a, b):
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)


def raw_pixels(path, *options, kind="rgb"):
    tool = "magick" if shutil.which("magick") else "convert"
    return subprocess.run([tool, path, *options, "-depth", "8", f"{kind}:-"], check=True, capture_output=True).stdout


@unittest.skipUnless(shutil.which("convert") or shutil.which("magick"), "needs ImageMagick")
class Horizon(unittest.TestCase):
    """looks/horizon: what the kit's horizon_scene lays over the pictures reads, and the shore is where it is said to be."""
    FOLDER = os.path.join(LOOKS, "horizon/img/horizon")
    WIDTH, SHORE = 1280, 446
    # The words of a headline (horizon_scene.cpp: HEAD_TOP, HEAD_WIDTH, SIDES): left, top, right, bottom
    HEADLINE = (64, 98, 704, 320)
    # cadran/text2 and the text of Aurore's horizon.theme
    INKS = {"dark": ("c3cfe2", "eef3fb"), "light": ("3b4a68", "0e1a33")}

    def test_the_headline_reads_on_the_sky(self):
        left, top, right, bottom = self.HEADLINE
        for theme, worst in (("dark", max), ("light", min)):
            raw = raw_pixels(f"{self.FOLDER}/sky_{theme}.jpg", "-crop", f"{right - left}x{bottom - top}+{left}+{top}")
            self.assertEqual((right - left) * (bottom - top) * 3, len(raw))
            ground = worst(luminance(*pixel) for pixel in set(zip(raw[0::3], raw[1::3], raw[2::3])))
            for ink in self.INKS[theme]:
                self.assertGreaterEqual(contrast(luminance(*bytes.fromhex(ink)), ground), 4.5, f"{theme}: {ink} on the worst pixel, without the veil")

    def test_no_sun_in_the_dawn(self):
        """The app draws the light at the present time: over the valley, where the websites' sun
        is, the sky is no lighter than a fifth of the screen away."""
        def light(x):
            raw = raw_pixels(f"{self.FOLDER}/sky_light.jpg", "-crop", f"40x40+{x}+290", "-resize", "1x1!")
            return luminance(*raw[:3])
        self.assertLess(abs(light(730) - light(470)), 0.06)

    def test_the_trees_end_on_the_water(self):
        for theme in ("dark", "light"):
            raw = raw_pixels(f"{self.FOLDER}/trees_{theme}.png", kind="rgba")
            self.assertEqual(self.WIDTH * 72 * 4, len(raw))
            alpha = raw[3::4]
            self.assertEqual({255}, set(alpha[-self.WIDTH:]), "whole at the shore")
            self.assertEqual({0}, set(alpha[:self.WIDTH]), "none cut at the top")

    def test_the_shore_is_where_the_screens_have_it(self):
        with open(f"{ROOT}/source/view/horizon_scene.hpp", encoding="utf-8") as file:
            self.assertIn(f"SHORE = {look_assets.HORIZON['shore']},", file.read())
        self.assertEqual(self.SHORE, look_assets.HORIZON["shore"])
        with open(f"{ROOT}/source/view/horizon_scene.cpp", encoding="utf-8") as file:
            height = int(re.search(r"SKY_HEIGHT = (\d+)", file.read())[1])
        for theme in ("dark", "light"):
            path = f"{self.FOLDER}/sky_{theme}.jpg"
            self.assertEqual(self.WIDTH * height * 3, len(raw_pixels(path)), "the screens lay it out at its own size")
            # Row by row, the sharpest change of light is where the land meets the water
            raw  = raw_pixels(path, "-resize", f"1x{height}!")
            rows = [luminance(*raw[i:i + 3]) for i in range(0, len(raw), 3)]
            edge = max(range(self.SHORE - 100, height), key=lambda y: abs(rows[y] - rows[y - 1]))
            self.assertLessEqual(abs(edge - self.SHORE), 8, f"{theme}: the water starts at {edge}")

    def test_weight(self):
        files = glob.glob(f"{self.FOLDER}/*")
        self.assertEqual(4, len(files))
        self.assertLess(sum(map(os.path.getsize, files)), 300 * 1024)


@unittest.skipUnless(shutil.which("convert") or shutil.which("magick"), "needs ImageMagick")
class Landscape(unittest.TestCase):
    """looks/landscape: every ink of the theme on every pixel of its picture."""
    FOLDER = os.path.join(ROOT, "looks/landscape")
    INKS = ("cadran/text2", "cadran/text3", "aurore/text_secondary", "aurore/header/subtitle", "cadran/blue", "cadran/violet",
            "text", "accent", "warning", "danger")

    def theme(self):
        """The file's colours by section, "" for the top."""
        found, section = {"": {}}, ""
        with open(f"{self.FOLDER}/theme.theme", encoding="utf-8") as file:
            for line in file:
                line = line.strip()
                if line.startswith("["):
                    section = line.strip("[]")
                    found[section] = {}
                elif "=" in line and not line.startswith("#"):
                    key, value = line.split("=", 1)
                    found[section][key.strip()] = value.strip()
        return found

    def pixels(self, name):
        raw = raw_pixels(f"{self.FOLDER}/{name}")
        self.assertEqual(1280 * 720 * 3, len(raw), name)
        return set(zip(raw[0::3], raw[1::3], raw[2::3]))

    def test_inks_read_everywhere(self):
        theme = self.theme()
        for variant, worst in (("dark", max), ("light", min)):
            colours = theme[variant]
            ground = worst(luminance(*pixel) for pixel in self.pixels(colours["background_image"]))
            for name in self.INKS:
                ink = luminance(*bytes.fromhex(colours[name].lstrip("#")))
                ratio = contrast(ink, ground)
                self.assertGreaterEqual(ratio, 4.5, f"{variant}: {name} on the worst pixel of the picture")

    def test_inks_read_on_the_tinted_cards(self):
        """A tinted card or chip lets the picture through (surface_opacity)."""
        theme = self.theme()
        for variant in ("dark", "light"):
            colours = theme[variant]
            opacity = float(colours["surface_opacity"])
            # The picture's colours by steps of 4 a channel: the same extremes, in a second
            pixels = {(r & 252, g & 252, b & 252) for r, g, b in self.pixels(colours["background_image"])}
            for tint, inks in (("cadran/teal_soft", ("accent", "text", "cadran/text2", "cadran/text3")),
                               ("cadran/coral_soft", ("danger", "text", "cadran/text2"))):
                card = bytes.fromhex(colours[tint].lstrip("#"))
                grounds = [luminance(*(c * opacity + p * (1 - opacity) for c, p in zip(card, pixel))) for pixel in pixels]
                for name in inks:
                    ink = luminance(*bytes.fromhex(colours[name].lstrip("#")))
                    for ground in (min(grounds), max(grounds)):
                        ratio = contrast(ink, ground)
                        self.assertGreaterEqual(ratio, 4.5, f"{variant}: {name} on {tint}")

    def test_weight(self):
        files = glob.glob(f"{self.FOLDER}/*.jpg")
        self.assertEqual(4, len(files))
        self.assertLess(sum(map(os.path.getsize, files)), 260 * 1024)


class Feasts(unittest.TestCase):
    """looks/horizon/img/feasts: a picture a theme for each drawing the calendar names, and no other."""
    FOLDER = os.path.join(LOOKS, "horizon/img/feasts")

    def named(self):
        with open(f"{ROOT}/source/util/feasts.cpp", encoding="utf-8") as file:
            code = file.read()
        kinds = {"shore": {"town", "bamboo"}, "boat": set(), "sky": set(), "moon": set(), "tree": {"great", "gifts"}}
        for kind in ("shore", "boat", "sky", "moon"):
            for said in re.findall(rf"\b{kind}\s*=([^;]*?)(?:,\s*\.|\}}|;)", code):
                kinds[kind].update(re.findall(r'"([a-z]+)"', said))
        kinds["moon"].discard("great")   # the full one, larger
        return kinds

    def test_every_drawing(self):
        expected = {f"{kind}_{name}_dark.png" for kind, names in self.named().items() for name in names}
        expected |= {f"{kind}_{name}_light.png" for kind, names in self.named().items() for name in names if kind != "moon"}
        self.assertEqual(expected, set(os.listdir(self.FOLDER)))
        self.assertGreater(len(expected), 90)

    def test_frames(self):
        """The part of its drawing a picture holds is the same number in the tool and in the kit."""
        with open(f"{ROOT}/tools/look_feasts.py", encoding="utf-8") as file:
            frames = dict(re.findall(r'"(\w+)": \(\(([-\d, ]+)\), [\d.]+\)', file.read()))
        with open(f"{ROOT}/source/view/horizon_feast.cpp", encoding="utf-8") as file:
            placed = dict(re.findall(r"(\w+)_FRAME = \{ ([-\d, ]+) \}", file.read()))
        self.assertEqual({"shore", "boat", "sky", "moon", "tree"}, set(frames))
        self.assertEqual(frames, {name.lower(): frame for name, frame in placed.items()})

    def test_weight(self):
        files = glob.glob(f"{self.FOLDER}/*.png")
        self.assertLess(sum(map(os.path.getsize, files)), 800 * 1024)
        for path in files:
            with open(path, "rb") as file:
                width, height = struct.unpack(">LL", file.read(24)[16:])
            self.assertLessEqual(width * height * 4, 360 * 1024, f"{path}: too large a texture")


if __name__ == "__main__":
    unittest.main()
