#!/usr/bin/env python3
"""Makes the fonts and the pictures of looks/<look>/ from their sources.

    look_assets.py fonts <folder of the upstream .ttf files> [repo-root]
    look_assets.py pictures <folder of the renders> [repo-root]
    look_assets.py landscape <boreale-site> [repo-root]

`fonts` cuts each font down to the characters below, at one weight (needs
fontTools). The upstream files are Google Fonts' (ofl/jersey10,
ofl/jetbrainsmono, ofl/inter), all under the SIL Open Font License with no
reserved font name.
`pictures` crops each render (`<name>-pg.png`, `<name>-pk.png`, 720 px square, transparent)
to what is drawn, makes it as high as a docked console shows it (the height in
PICTURES times 1.5) and writes it with a palette (needs Pillow and imagequant).
`landscape` draws the websites' night and dawn (boreale-site's tools/draw_landscape.py,
from its repository) for a screen of 1280 x 720, and bends their brightest parts (the
night's) or darkest (the dawn's) until the theme's inks read on every pixel, with the
palette list's thumbnails (needs numpy and Pillow; about a minute).

What is written is checked by tests/tools/test_look_assets.py, with the
standard library and, for the landscape, ImageMagick.
"""
import os
import sys

# The languages of the catalogs written in the Latin and the Cyrillic scripts.
# The others (ja, ko, zh-Hans, zh-Hant) are read from the console's own fonts,
# which Aurore puts behind each of these.
LATIN = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x18F, 0x259, 0x2BC, 0x2C6, 0x2C7, 0x2D8, 0x2D9, 0x2DA, 0x2DB, 0x2DC, 0x2DD,
         0x1E9E, *range(0x2010, 0x2016), *range(0x2018, 0x2020), 0x2020, 0x2021, 0x2022, 0x2026, 0x202F, 0x2030, 0x2032, 0x2033,
         0x2039, 0x203A, 0x2044, 0x20AC, 0x2116, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212, 0x2248, 0x2260, 0x2264, 0x2265]
CYRILLIC = [*range(0x400, 0x460), 0x490, 0x491]

# file written: (upstream file, axes, characters, licence)
FONTS = {
    "jersey10_latin.ttf": ("Jersey10-Regular.ttf", {}, LATIN),
    "jetbrains_mono_medium.ttf": ("JetBrainsMono[wght].ttf", {"wght": 500}, LATIN + CYRILLIC),
    "inter_semibold.ttf": ("Inter[opsz,wght].ttf", {"opsz": 14, "wght": 600}, LATIN + CYRILLIC),
}

# name: its height in the mockups, in px of a 1280 x 720 screen
PICTURES = {
    "stopwatch": 290, "bars": 228, "hourglass": 236, "shield": 178, "padlock": 186, "console": 128, "gear": 190,
    "shelf": 308, "blocks": 244, "sled": 152, "card": 196,
}
COLOURS = {"pg": "mint", "pk": "ice"}
DOCKED = 1.5   # 1080p over 720p

# The part of the drawing (2560 x 1080) a 16:9 screen shows: its height, from x,
# the horizon then just over the footer; its thumbnail's corner on the screen.
LANDSCAPE = {"x": 600, "size": (1280, 720), "preview": (470, 260, 730, 520), "preview_side": 128}
# The luminance (WCAG) no pixel goes past: under it at night, over it at dawn. The knee
# of the bend is KNEE of the way there. The dawn is lifted toward a cool white, so its
# ridges stay blue.
LIMITS = {"night": 0.050, "dawn": 0.625}
KNEE = 0.45
LIFT = (0.90, 0.925, 1.0)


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


def pictures(source, looks):
    from PIL import Image
    import imagequant

    for name, height in PICTURES.items():
        for suffix, colour in COLOURS.items():
            path = os.path.join(source, f"{name}-{suffix}.png")
            if not os.path.exists(path):
                continue
            picture = Image.open(path).convert("RGBA")
            picture = picture.crop(picture.getchannel("A").point(lambda a: 255 if a > 3 else 0).getbbox())
            high = round(height * DOCKED)
            wide = max(1, round(picture.width * high / picture.height))
            # Reduced with its colours multiplied by the alpha, so the edge does not darken
            picture = picture.convert("RGBa").resize((wide, high), Image.Resampling.LANCZOS).convert("RGBA")
            out = os.path.join(looks, colour, f"{name}.png")
            imagequant.quantize_pil_image(picture, dithering_level=0.9, max_colors=256).save(out, optimize=True)
            print(f"{colour}/{name}.png: {wide} x {high}, {os.path.getsize(out)} bytes, {wide * high * 4} decoded")


def tame(pixels, light):
    """Every pixel (0 to 1, sRGB) within LIMITS, bent past the knee and not cut."""
    import numpy as np

    weights = np.array([0.2126, 0.7152, 0.0722])

    def linear(c):
        return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

    def encoded(c):
        c = np.clip(c, 0, 1)
        return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)

    colour, limit = linear(pixels), LIMITS[light]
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
        drawn = draw_landscape.draw(light)
        x, high = LANDSCAPE["x"], drawn.shape[0]
        part = Image.fromarray(drawn[:, x:x + high * 16 // 9]).resize(LANDSCAPE["size"], Image.Resampling.LANCZOS)
        picture = Image.fromarray((tame(np.asarray(part) / 255.0, light) * 255 + 0.5).astype("uint8"))
        side = LANDSCAPE["preview_side"]
        thumbnail = part.crop(LANDSCAPE["preview"]).resize((side, side), Image.Resampling.LANCZOS)
        for name, image, quality in ((f"{light}.jpg", picture, 93), (f"preview-{light}.jpg", thumbnail, 90)):
            path = os.path.join(out, name)
            image.save(path, quality=quality, subsampling=0, optimize=True)
            print(f"{name}: {image.width} x {image.height}, {os.path.getsize(path)} bytes, {image.width * image.height * 4} decoded")


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("fonts", "pictures", "landscape"):
        sys.exit(__doc__)
    if sys.argv[1] == "landscape":
        return landscape(sys.argv[2], os.path.join(sys.argv[3] if len(sys.argv) > 3 else ".", "looks/landscape"))
    look = os.path.join(sys.argv[3] if len(sys.argv) > 3 else ".", "looks/mosaique")
    if sys.argv[1] == "fonts":
        fonts(sys.argv[2], os.path.join(look, "font"))
    else:
        pictures(sys.argv[2], look)


if __name__ == "__main__":
    main()
