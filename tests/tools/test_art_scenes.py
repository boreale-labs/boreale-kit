"""Every scene of the simulators' made-up games draws, the same at every run."""
import os
import random
import sys
import unittest
import xml.dom.minidom

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import art_scenes  # noqa: E402


class Scenes(unittest.TestCase):
    def test_every_scene_in_every_shape(self):
        palette = art_scenes.Palette((0.6, 0.1))
        for art in art_scenes.SCENES:
            for aspect in ("wide", "square", "cover"):
                with self.subTest(art=art, aspect=aspect):
                    first = art_scenes.svg(art, palette, random.Random(art), 1, aspect)
                    xml.dom.minidom.parseString(first)
                    self.assertEqual(first, art_scenes.svg(art, palette, random.Random(art), 1, aspect))


if __name__ == "__main__":
    unittest.main()
