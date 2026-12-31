#!/usr/bin/env python3
"""Tests of tools/pack_catalogs.py: smaller, same document, same key order."""
import json
import os
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import pack_catalogs as p  # noqa: E402

SOURCE = ('{\n  "demo": {\n    "b": "é — {} \\"quoted\\"",\n    "a": ["x", 1, null],\n'
          '    "long": "' + "the same words again, " * 20 + '"\n  }\n}\n')


def write(folder, name, text):
    path = os.path.join(folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    return path


class Pack(unittest.TestCase):
    def test_same_document_in_fewer_bytes(self):
        with tempfile.TemporaryDirectory() as d:
            path = write(d, "i18n/fr/demo.json", SOURCE)
            before, after = p.pack(path)
            self.assertLess(after, before)
            self.assertFalse(os.path.exists(path))  # Aurore would read the plain one first
            with open(path + ".z", "rb") as f:
                packed = f.read()
            self.assertEqual(len(packed), after)
            text = zlib.decompress(packed)
            self.assertNotIn(b"\n", text)
            self.assertIn("é".encode(), text)  # UTF-8, not \u00e9
            self.assertEqual(json.loads(text), json.loads(SOURCE))
            self.assertEqual(list(json.loads(text)["demo"]), ["b", "a", "long"])  # key order kept

    def test_a_small_catalog_stays_plain(self):
        with tempfile.TemporaryDirectory() as d:
            path = write(d, "i18n/en-GB/demo.json", "{}\n")
            self.assertEqual(p.pack(path), (3, 2))
            self.assertEqual(os.listdir(os.path.dirname(path)), ["demo.json"])
            with open(path, encoding="utf-8") as f:
                self.assertEqual(f.read(), "{}")

    def test_same_bytes_every_time(self):
        with tempfile.TemporaryDirectory() as d:
            out = []
            for name in ("one", "two"):
                path = write(d, f"{name}/i18n/fr/demo.json", SOURCE)
                p.pack(path)
                with open(path + ".z", "rb") as f:
                    out.append(f.read())
            self.assertEqual(out[0], out[1])

    def test_main_walks_i18n_only(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, "i18n/en-US/x.json", SOURCE)
            other = write(d, "other/y.json", SOURCE)
            self.assertEqual(p.main(["pack_catalogs.py", d]), 0)
            self.assertEqual(os.listdir(os.path.join(d, "i18n", "en-US")), ["x.json.z"])
            with open(other, encoding="utf-8") as f:
                self.assertEqual(f.read(), SOURCE)


if __name__ == "__main__":
    unittest.main()
