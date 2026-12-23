"""looks/: the fonts have the letters the catalogs need, the pictures are as
view/mosaic_home expects them, and neither grows unseen. The standard library
alone (tools/look_assets.py, which makes the files, needs more)."""
import glob
import importlib.util
import json
import os
import struct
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


if __name__ == "__main__":
    unittest.main()
