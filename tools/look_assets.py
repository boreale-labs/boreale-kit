#!/usr/bin/env python3
"""Makes the font and the pictures of looks/<look>/ from their sources.

    look_assets.py fonts <folder of the upstream .ttf files> [repo-root]
    look_assets.py landscape <boreale-site> [repo-root]
    look_assets.py horizon <boreale-site> [repo-root]

`fonts` cuts the fonts down to the characters below, at one weight (needs
fontTools). The upstream files are Google Fonts' (ofl/inter, ofl/sora), under the
SIL Open Font License with no reserved font name.
`landscape` draws the websites' night and dawn (boreale-site's tools/draw_landscape.py,
from its repository) for a screen of 1280 x 720, and bends their brightest parts (the
night's) or darkest (the dawn's) until the theme's inks read on every pixel, with the
palette list's thumbnails (needs numpy and Pillow; about a minute).
`horizon` draws the same two for view/horizon_scene, whose own light is the sun: no
sun in the dawn, the shore where the line is, and its trees alone, cut out, to stand
in front of any other picture (numpy and Pillow too).

What is written is checked by tests/tools/test_look_assets.py, with the
standard library and, for the landscape, ImageMagick.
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

INTER = ("Inter[opsz,wght].ttf", {"opsz": 14, "wght": 600})
SORA = ("Sora[wght].ttf", {"wght": 600})
# file written: its parts, each (upstream file, axes, characters), a later one for what those
# before it lack. Sora has no Cyrillic: Inter's is put in the same file, or the text's own
# thinner one would be read there.
FONTS = {
    "mosaique/font/inter_semibold.ttf": [(*INTER, LATIN + CYRILLIC)],
    "horizon/font/sora_semibold.ttf": [(*SORA, LATIN), (*INTER, LATIN + CYRILLIC)],
}

# The part of the drawing (2560 x 1080) a 16:9 screen shows: its height, from x,
# the horizon then just over the footer; its thumbnail's corner on the screen.
LANDSCAPE = {"x": 600, "size": (1280, 720), "preview": (470, 260, 730, 520), "preview_side": 128}
# The luminance (WCAG) no pixel goes past: under it at night, over it at dawn. The knee
# of the bend is KNEE of the way there. The dawn is lifted toward a cool white, so its
# ridges stay blue.
LIMITS = {"night": 0.050, "dawn": 0.625}
KNEE = 0.45
LIFT = (0.90, 0.925, 1.0)

# Horizon's screen: `scale` px of it to a unit of the drawing, from `x`, whose water's edge is
# `shore` px down (horizon_scene::SHORE), the ground `ground` units over it. The trees that stand
# in front of another picture: their seed, how high, how much lower in the middle, and the units
# kept of them over the water.
HORIZON = {"x": 425, "scale": 0.8, "width": 1280, "shore": 446, "ground": 8}
TREES = {"seed": 9, "height": 74, "opening": 0.35, "above": 90}
# As LIMITS, where a screen writes its large words: left of the first x and over the first y, the
# picture whole past the second ones. cadran/text2 reads at 4.5:1 there, even without the app's veil.
QUIET = {"night": 0.082, "dawn": 0.500, "x": (710, 920), "y": (322, 380)}
# The two colours draw_landscape.py adds the dawn's sun with
SUN = ("#ffc79a", "#fff2d2")


def cut(source, upstream, axes, characters):
    """An upstream font at one weight, with these characters alone."""
    from fontTools import subset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    font = instancer.instantiateVariableFont(TTFont(os.path.join(source, upstream)), axes, inplace=True)
    options = subset.Options()
    # fontstash reads outlines and kerning, nothing of the layout features
    options.layout_features = ["kern"]
    options.hinting = False
    options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
    options.notdef_outline = True
    made = subset.Subsetter(options)
    made.populate(unicodes=characters)
    made.subset(font)
    return font


def add_glyphs(font, other):
    """The characters of `other` that `font` has not, drawn at its scale: their outlines
    and widths, without their kerning. The heights of the line stay `font`'s."""
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.ttLib.scaleUpem import scale_upem

    scale_upem(other, font["head"].unitsPerEm)
    drawn, has = other.getGlyphSet(), font.getBestCmap()
    order = font.getGlyphOrder()
    for point, name in other.getBestCmap().items():
        if point in has:
            continue
        new = f"uni{point:04X}"
        outline, pen = DecomposingRecordingPen(drawn), TTGlyphPen(None)
        drawn[name].draw(outline)
        outline.replay(pen)
        glyph = pen.glyph()
        font["glyf"][new] = glyph
        glyph.recalcBounds(font["glyf"])
        font["hmtx"][new] = (other["hmtx"][name][0], getattr(glyph, "xMin", 0))
        if new not in order:
            order.append(new)
        for table in font["cmap"].tables:
            if table.isUnicode():
                table.cmap[point] = new
    font.setGlyphOrder(order)


def fonts(source, looks):
    for name, (first, *others) in FONTS.items():
        font = cut(source, *first)
        for other in others:
            add_glyphs(font, cut(source, *other))
        path = os.path.join(looks, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        font.save(path)
        print(f"{name}: {len(font.getBestCmap())} characters, {os.path.getsize(path)} bytes")


def tame(pixels, light, limit=None):
    """Every pixel (0 to 1, sRGB) within `limit` (LIMITS'), bent past the knee and not cut."""
    import numpy as np

    weights = np.array([0.2126, 0.7152, 0.0722])

    def linear(c):
        return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

    def encoded(c):
        c = np.clip(c, 0, 1)
        return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)

    colour, limit = linear(pixels), limit or LIMITS[light]
    lum = colour @ weights
    if light == "night":
        knee = limit * KNEE
        room = limit - knee
        bent = np.where(lum > knee, knee + room * (1 - np.exp(-np.maximum(lum - knee, 0) / room)), lum)
        return encoded(colour * (bent / np.maximum(lum, 1e-6))[..., None])
    knee = limit + (1 - limit) * KNEE
    room = knee - limit
    bent = np.where(lum < knee, knee - room * (1 - np.exp(-np.maximum(knee - lum, 0) / room)), lum)
    white = linear(np.array(LIFT))
    white = np.minimum(white / (white @ weights), 1.25)
    return encoded(colour + (white - colour) * ((bent - lum) / np.maximum(1 - lum, 1e-6))[..., None])


def landscape(site, out):
    import numpy as np
    from PIL import Image

    sys.path.insert(0, os.path.join(site, "tools"))
    import draw_landscape

    for light in LIMITS:
        drawn = draw_landscape.draw(light)[0]
        x, high = LANDSCAPE["x"], drawn.shape[0]
        part = Image.fromarray(drawn[:, x:x + high * 16 // 9]).resize(LANDSCAPE["size"], Image.Resampling.LANCZOS)
        picture = Image.fromarray((tame(np.asarray(part) / 255.0, light) * 255 + 0.5).astype("uint8"))
        side = LANDSCAPE["preview_side"]
        thumbnail = part.crop(LANDSCAPE["preview"]).resize((side, side), Image.Resampling.LANCZOS)
        for name, image, quality in ((f"{light}.jpg", picture, 93), (f"preview-{light}.jpg", thumbnail, 90)):
            path = os.path.join(out, name)
            image.save(path, quality=quality, subsampling=0, optimize=True)
            print(f"{name}: {image.width} x {image.height}, {os.path.getsize(path)} bytes, {image.width * image.height * 4} decoded")


def horizon(site, out):
    import numpy as np
    from PIL import Image

    sys.path.insert(0, os.path.join(site, "tools"))
    import draw_landscape as drawing

    # The dawn without its sun: the light it adds, taken as black
    colour_of, left_out = drawing.rgb, set()

    def without_sun(colour):
        if colour in SUN:
            left_out.add(colour)
            return np.zeros(3, np.float32)
        return colour_of(colour)

    drawing.rgb = without_sun
    os.makedirs(out, exist_ok=True)
    x, scale, width = HORIZON["x"], HORIZON["scale"], HORIZON["width"]
    ground = drawing.WATER - HORIZON["ground"]
    across = slice(x, x + round(width / scale))

    def save(name, image, **options):
        path = os.path.join(out, name)
        image.save(path, optimize=True, **options)
        print(f"{name}: {image.width} x {image.height}, {os.path.getsize(path)} bytes, {image.width * image.height * 4} decoded")

    for theme, light in (("dark", "night"), ("light", "dawn")):
        part = drawing.draw(light)[0][ground - round(HORIZON["shore"] / scale):, across]
        sky = Image.fromarray(part).resize((width, round(part.shape[0] * scale)), Image.Resampling.LANCZOS)
        drawn = np.asarray(sky) / 255.0
        whole = np.maximum(drawing.smooth(*QUIET["x"], np.arange(width))[None, :], drawing.smooth(*QUIET["y"], np.arange(drawn.shape[0]))[:, None])[..., None]
        sky = Image.fromarray(np.round((tame(drawn, light, QUIET[light]) * (1 - whole) + drawn * whole) * 255).astype(np.uint8))
        save(f"sky_{theme}.jpg", sky, quality=90, subsampling=0)

        top = drawing.forest(TREES["seed"], TREES["height"], TREES["opening"]) - drawing.TOP
        rows = np.arange(drawing.WATER - TREES["above"], drawing.WATER)
        alpha = np.clip(rows[:, None] - top[None, across] + 0.5, 0, 1)
        trees = np.empty((*alpha.shape, 4), np.uint8)
        trees[..., :3] = np.round(colour_of(drawing.LIGHTS[light]["wood"]) * 255)
        trees[..., 3] = np.round(alpha * 255)
        save(f"trees_{theme}.png", Image.fromarray(trees).resize((width, round(TREES["above"] * scale)), Image.Resampling.LANCZOS))
    if left_out != set(SUN):
        sys.exit("look_assets.py: the dawn's sun has other colours in draw_landscape.py now: update SUN")


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("fonts", "landscape", "horizon"):
        sys.exit(__doc__)
    looks = os.path.join(sys.argv[3] if len(sys.argv) > 3 else ".", "looks")
    if sys.argv[1] == "fonts":
        fonts(sys.argv[2], looks)
    elif sys.argv[1] == "horizon":
        horizon(sys.argv[2], os.path.join(looks, "horizon/img/horizon"))
    else:
        landscape(sys.argv[2], os.path.join(looks, "landscape"))


if __name__ == "__main__":
    main()
