"""looks/: the fonts have the letters the catalogs need, the pictures are as
view/mosaic_home expects them, and neither grows unseen. The standard library
alone, and ImageMagick for the landscape's pixels (tools/look_assets.py, which makes the files, needs more)."""
import glob
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import unittest

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
LOOK = os.path.join(ROOT, "looks/mosaique")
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
            for name, (_, _, asked) in look_assets.FONTS.items():
                has = characters(f"{LOOK}/font/{name}")
                missing = {p for p in needed & set(asked) if p not in has}
                if name != "jersey10_latin.ttf":   # its words in Cyrillic come from the display face
                    missing |= {p for p in needed - has if p < 0x2000}
                self.assertEqual("", "".join(map(chr, sorted(missing))), f"{name}, {language}")
        self.assertEqual(15, len(languages))

    def test_figures(self):
        for name in look_assets.FONTS:
            self.assertLessEqual(set(map(ord, "0123456789,.:%+-")), characters(f"{LOOK}/font/{name}"), name)

    def test_licences(self):
        for name in ("Jersey10", "JetBrainsMono", "Inter"):
            with open(f"{LOOK}/font/OFL-{name}.txt", encoding="utf-8") as file:
                self.assertIn("SIL Open Font License, Version 1.1", file.read())

    def test_weight(self):
        for name in look_assets.FONTS:
            self.assertLess(os.path.getsize(f"{LOOK}/font/{name}"), 64 * 1024, name)


class Pictures(unittest.TestCase):
    def test_size_and_weight(self):
        for colour in look_assets.COLOURS.values():
            decoded = weight = 0
            files = glob.glob(f"{LOOK}/{colour}/*.png")
            self.assertTrue(files, colour)
            for path in files:
                name = os.path.splitext(os.path.basename(path))[0]
                with open(path, "rb") as file:
                    data = file.read()
                self.assertEqual(b"\x89PNG\r\n\x1a\n", data[:8], path)
                width, height, bits, kind = struct.unpack(">LLBB", data[16:26])
                self.assertEqual((8, 3), (bits, kind), f"{path}: with a palette")
                self.assertIn(b"tRNS", data[:4096], f"{path}: cut out")
                self.assertEqual(round(look_assets.PICTURES[name] * look_assets.DOCKED), height, path)
                decoded += width * height * 4
                weight += len(data)
            self.assertLess(decoded, 3 * 1024 * 1024, f"{colour}: memory once decoded")
            self.assertLess(weight, 200 * 1024, f"{colour}: in the app's file")


@unittest.skipUnless(shutil.which("convert") or shutil.which("magick"), "needs ImageMagick")
class Landscape(unittest.TestCase):
    """looks/landscape: every ink of the theme on every pixel of its picture."""
    FOLDER = os.path.join(ROOT, "looks/landscape")
    INKS = ("cadran/text2", "cadran/text3", "aurore/text_secondary", "aurore/header/subtitle", "cadran/blue", "cadran/violet",
            "text", "accent", "warning", "danger")

    @staticmethod
    def luminance(r, g, b):
        def linear(c):
            c /= 255
            return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
        return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)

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
        tool = "magick" if shutil.which("magick") else "convert"
        raw = subprocess.run([tool, f"{self.FOLDER}/{name}", "-depth", "8", "rgb:-"], check=True, capture_output=True).stdout
        self.assertEqual(1280 * 720 * 3, len(raw), name)
        return set(zip(raw[0::3], raw[1::3], raw[2::3]))

    def test_inks_read_everywhere(self):
        theme = self.theme()
        for variant, worst in (("dark", max), ("light", min)):
            colours = theme[variant]
            ground = worst(self.luminance(*pixel) for pixel in self.pixels(colours["background_image"]))
            for name in self.INKS:
                ink = self.luminance(*bytes.fromhex(colours[name].lstrip("#")))
                ratio = (max(ink, ground) + 0.05) / (min(ink, ground) + 0.05)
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
                grounds = [self.luminance(*(c * opacity + p * (1 - opacity) for c, p in zip(card, pixel))) for pixel in pixels]
                for name in inks:
                    ink = self.luminance(*bytes.fromhex(colours[name].lstrip("#")))
                    for ground in (min(grounds), max(grounds)):
                        ratio = (max(ink, ground) + 0.05) / (min(ink, ground) + 0.05)
                        self.assertGreaterEqual(ratio, 4.5, f"{variant}: {name} on {tint}")

    def test_weight(self):
        files = glob.glob(f"{self.FOLDER}/*.jpg")
        self.assertEqual(4, len(files))
        self.assertLess(sum(map(os.path.getsize, files)), 260 * 1024)


if __name__ == "__main__":
    unittest.main()
