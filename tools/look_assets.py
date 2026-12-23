#!/usr/bin/env python3
"""Makes the font of looks/<look>/ from its source.

    look_assets.py <folder of the upstream .ttf files> [repo-root]

The font is cut down to the characters below, at one weight (needs fontTools).
The upstream file is Google Fonts' (ofl/inter), under the SIL Open Font License
with no reserved font name.

What is written is checked by tests/tools/test_look_assets.py, with the
standard library alone.
"""
import os
import sys

# The languages of the catalogs written in the Latin and the Cyrillic scripts.
# The others (ja, ko, zh-Hans, zh-Hant) are read from the console's own fonts,
# which Aurore puts behind this one.
LATIN = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x18F, 0x259, 0x2BC, 0x2C6, 0x2C7, 0x2D8, 0x2D9, 0x2DA, 0x2DB, 0x2DC, 0x2DD,
         0x1E9E, *range(0x2010, 0x2016), *range(0x2018, 0x2020), 0x2020, 0x2021, 0x2022, 0x2026, 0x202F, 0x2030, 0x2032, 0x2033,
         0x2039, 0x203A, 0x2044, 0x20AC, 0x2116, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212, 0x2248, 0x2260, 0x2264, 0x2265]
CYRILLIC = [*range(0x400, 0x460), 0x490, 0x491]

# file written: (upstream file, axes, characters, licence)
FONTS = {
    "inter_semibold.ttf": ("Inter[opsz,wght].ttf", {"opsz": 14, "wght": 600}, LATIN + CYRILLIC),
}


def fonts(source, out):
    from fontTools import subset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    for name, (upstream, axes, characters) in FONTS.items():
        font = TTFont(os.path.join(source, upstream))
        if axes:
            font = instancer.instantiateVariableFont(font, axes, inplace=True)
        options = subset.Options()
        # fontstash reads outlines and kerning, nothing of the layout features
        options.layout_features = ["kern"]
        options.hinting = False
        options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
        options.notdef_outline = True
        cut = subset.Subsetter(options)
        cut.populate(unicodes=characters)
        cut.subset(font)
        path = os.path.join(out, name)
        font.save(path)
        print(f"{name}: {len(font.getBestCmap())} characters, {os.path.getsize(path)} bytes")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    root = sys.argv[2] if len(sys.argv) > 2 else "."
    fonts(sys.argv[1], os.path.join(root, "looks/mosaique/font"))


if __name__ == "__main__":
    main()
