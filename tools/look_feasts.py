#!/usr/bin/env python3
"""Makes the pictures of the feasts (looks/horizon/img/feasts) from the websites' own drawings.

    look_feasts.py <boreale-site> [repo-root]

One picture a drawing and a theme, for view/horizon_feast: what stands on the shore, the
boats, who crosses the sky, the moons, the great tree. They are boreale-site's
(assets/feasts-art.js and feasts-year.js, from its repository), drawn by the browser in the
sites' colours; the lamps' light is in the picture, but for the widest halos, which the kit
draws. A feast added there: run this again, then name it in util/feasts.

Needs Playwright for Python with Chromium, PLAYWRIGHT_CHROMIUM=<path> for a browser of its
own, and pngquant. What is written is checked by tests/tools/test_look_assets.py.
"""
import functools
import http.server
import os
import subprocess
import sys
import tempfile
import threading

# The part of its drawing a picture holds, in the drawing's units: its left and top, 0 the ground
# (or the water's line) under it, then its size; and its pixels to a unit, about those of a
# screen of 1920. view/horizon_feast.cpp places them with the same numbers.
FRAMES = {
    "shore": ((-22, -148, 240, 150), 1.2),
    "boat": ((-102, -126, 222, 132), 1.2),
    "sky": ((-80, -70, 210, 80), 1.44),
    "moon": ((-48, -48, 96, 96), 1.6),
    "tree": ((-66, -210, 132, 212), 1.2),
}
HALO = 50        # a halo as wide as that is not in a picture
TREE = 178       # how high the great tree is
COLOURS = "128"  # of a picture's palette
# feasts-art.js gives its drawings out, there, instead of laying them in the scene
PLACE = "  // ---- Laid in the scene."
GIVE_OUT = ("  window.boreale_art = { shores: { town, ...year.shores }, great, gift, bamboo, moon, lamp, hull, "
            "cargo, whole, flyer, lights, GROUND, feast };\n  return;\n")
# In place of the calendar: every drawing, whatever the day
CALENDAR = """const here = document.currentScript.src;
window.boreale_feast = { year: true };
for (const name of ['feasts-year.js', 'feasts-art.js']) {
  const script = document.createElement('script');
  script.src = here.replace('feasts.js', name);
  script.async = false;
  document.head.append(script);
}"""
ALONE = ("html, body, .sky { background: none !important; } body * { visibility: hidden; } "
         "#l-out, #l-out * { visibility: visible; animation: none !important; }")
NAMES = """(kind) => {
  const art = window.boreale_art;
  return {
    shore: () => [...Object.keys(art.shores), 'bamboo'], boat: () => [...Object.keys(art.cargo), ...Object.keys(art.whole)],
    sky: () => Object.keys(art.flyer), moon: () => ['full', 'harvest', 'rabbit'], tree: () => ['great', 'gifts'],
  }[kind]();
}"""


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def draw(browser, address, art, theme, kind, out):
    frame, scale = FRAMES[kind]
    page = browser.new_page(viewport={"width": 1440, "height": 900}, color_scheme=theme, device_scale_factor=scale,
                            reduced_motion="reduce", bypass_csp=True)
    script = {"content_type": "text/javascript"}
    page.route("**/feasts.js*", lambda route: route.fulfill(body=CALENDAR, **script))
    page.route("**/feasts-art.js*", lambda route: route.fulfill(body=art, **script))
    page.goto(address)
    page.wait_for_function("window.boreale_art")
    page.add_style_tag(content=ALONE)
    with open(os.path.splitext(os.path.abspath(__file__))[0] + ".js", encoding="utf-8") as file:
        alone = file.read()
    for name in page.evaluate(NAMES, kind):
        left, top, right, bottom = page.evaluate(alone, [kind, name, frame, HALO, TREE])
        if left < frame[0] or top < frame[1] or right > frame[0] + frame[2] or bottom > frame[1] + frame[3]:
            print(f"{kind}_{name}: from {left}, {top} to {right}, {bottom}, cut by its frame {frame}")
        path = os.path.join(out, f"{kind}_{name}_{theme}.png")
        page.screenshot(path=path, omit_background=True, clip={"x": 0, "y": 0, "width": frame[2], "height": frame[3]})
        subprocess.run(["pngquant", "--force", "--strip", "--speed", "1", "--output", path, COLOURS, path], check=True)
    page.close()


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
        sys.exit(__doc__)
    from playwright.sync_api import sync_playwright

    site = sys.argv[1]
    out = os.path.join(sys.argv[2] if len(sys.argv) > 2 else ".", "looks/horizon/img/feasts")
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(site, "assets/feasts-art.js"), encoding="utf-8") as file:
        art = file.read()
    if PLACE not in art:
        sys.exit("look_feasts.py: feasts-art.js is laid out in another way now: update PLACE")
    art = art.replace(PLACE, GIVE_OUT + PLACE)
    with tempfile.TemporaryDirectory() as built, sync_playwright() as play:
        subprocess.run([sys.executable, os.path.join(site, "tools/sample_site.py"), built], check=True, stdout=subprocess.DEVNULL)
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=built))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = play.chromium.launch(executable_path=os.environ.get("PLAYWRIGHT_CHROMIUM"))
        for theme in ("dark", "light"):
            for kind in FRAMES:
                if (kind, theme) != ("moon", "light"):   # no moon at dawn
                    draw(browser, f"http://127.0.0.1:{server.server_port}/landscape/", art, theme, kind, out)
        browser.close()
        server.shutdown()
    made = os.listdir(out)
    print(f"{len(made)} pictures, {sum(os.path.getsize(os.path.join(out, name)) for name in made)} bytes")


if __name__ == "__main__":
    main()
