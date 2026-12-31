#!/usr/bin/env python3
"""The web simulators' smoke test: serves the simulator's folder as GitHub
Pages would, plus the headers it needs, opens it in headless Chromium
(Playwright) and fails when the app does not reach its first screen (the page
says so in <body data-<id>="ready">), when the page throws, or when what the
page does while the app runs does not work. What every app's page does is
tested here:

- the steps: what is pressed is noted, its link replays it, and a report
  holds the link;
- what to try first, under the screen, a scenario each;
- in Japanese, the CJK font there at start-up;
- keep=1: the data folder survives a reload;
- on a phone, in portrait and landscape, and in full screen;
- the service worker (web/sw.js), served without the headers as GitHub Pages
  does: it makes the page cross-origin isolated, keeps the app's files, and
  the page then starts offline.

The app's own scenarios, and what differs from one app to the other, are its
tools/web_smoke_app.py, which imports this module as `web_smoke` and gives:
REPO, FIXED (the query of a repeatable start), STEPS_TAB, REPORT_HAS (what a
report's address holds), TRIES (the names of the scenes to try), TRY_PREFIX
(their scenarios' and screens' names), TRY_ARGS; optionally FIRST (the
longest scenarios, started first), TRY_UNFINISHED (scenes whose steps are not
waited for), try_failure(page, name), JAPANESE_ARGS, KEPT (folders to read
after keep=1's reload, each with a file that must still be there) and
UNDER_PAD (a box that sits below the pad in portrait).

Each scenario runs in a process of its own, so that one that hangs (a
browser that no longer answers) is killed and reported, not the whole run;
several run at once, each in browsers of its own, one per start
(WEB_SMOKE_JOBS, the machine's processors by default: the app runs on the
processor, through SwiftShader). Screenshots of the screens reached are
written to <out-dir>, the same at every run: the screens are frozen at one
moment (<APP>_SIM_NOW) with the focus glow still.

Usage, from the app's folder:
  python3 library/boreale-kit/tools/web_smoke.py <simulator-dir> <out-dir>
(needs Playwright for Python with Chromium; PLAYWRIGHT_CHROMIUM=<path> or
CHROMIUM=<path> for a browser of its own)
"""
import base64
import functools
import http.server
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

from playwright.sync_api import Error as PlaywrightError
from playwright.sync_api import TimeoutError as PlaywrightTimeout, sync_playwright

import app_identity

SITE, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

# What a start may take on a CI runner (software WebGL): the download, the
# intro (0.8 s) and the start-up itself.
START_S = 120
# What a scenario may take at most: a start, its steps, its screens (the tour
# plays for about a minute), with the others on the other cores.
SCENARIO_S = 300
# The app (source/app_id.h): its name, and the id of its files, its ccalls,
# its variables and <body data-<id>>.
NAME, ID = app_identity.app_id("APP_NAME"), app_identity.app_id("APP_ID")
STATE = f"document.body.dataset.{ID}"
DATA = f"/{ID}_data"


class Handler(http.server.SimpleHTTPRequestHandler):
    """The site, with the COOP / COEP headers (`isolate`), else as GitHub
    Pages serves it, with a build.json."""
    isolate = True

    def do_GET(self):
        if not self.isolate and self.path.split("?")[0] == "/build.json":
            # A commit in the files' URLs, for the service worker.
            build = {"repo": APP.REPO, "sha": "0000000smoke", "ref": "smoke", "title": "", "pr": None}
            body = json.dumps(build).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()

    def end_headers(self):
        if self.isolate:
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def log_message(self, *args):
        pass


class PagesHandler(Handler):
    isolate = False


class Server(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], (ConnectionResetError, BrokenPipeError)):
            super().handle_error(request, client_address)   # a page left mid-download is no error


def serve(handler, host):
    server = Server((host, 0), functools.partial(handler, directory=SITE))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, f"http://{host}:{server.server_address[1]}/"


# A scenario's own process (below) uses the servers of the run that started it.
CHILD = os.environ.get("WEB_SMOKE_CHILD")
if CHILD:
    BASE, PAGES = os.environ["WEB_SMOKE_BASE"], os.environ["WEB_SMOKE_PAGES"]
else:
    server, BASE = serve(Handler, "127.0.0.1")
    # Another origin, so its service worker starts from nothing.
    pages_server, PAGES = serve(PagesHandler, "localhost")

failures = []
timings = {}


def fail(msg):
    print("WEB SMOKE FAILED:", msg)
    failures.append(msg)


def log_text(page):
    """What the app and the page logged (simulator.js' log lines)."""
    return page.evaluate("logLines.map(([line]) => line).join('\\n')")


def wait_logged(page, text, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if text in log_text(page):
            return True
        time.sleep(0.25)
    return False


def open_page(page, query, what, base=None):
    """Opens the simulator with `query`; True once its first screen is up."""
    t0 = time.time()
    # goto's own default is 30 s: a slow first load (steps, replayed) needs START_S.
    try:
        page.goto(f"{base or BASE}?{query}", timeout=START_S * 1000)
    except Exception as e:
        fail(f"{what}: page did not load in {START_S} s ({str(e).splitlines()[0]})")
        return False
    # The service worker reloads the page once (web/sw.js): waiting goes on
    # in the new one.
    while True:
        left = START_S - (time.time() - t0)
        try:
            page.wait_for_function(f"document.body && ['ready', 'error'].includes({STATE})",
                                   timeout=max(left, 1) * 1000)
            break
        except Exception as e:
            if left > 0 and ("navigat" in str(e) or "destroyed" in str(e)):
                continue
            fail(f"{what}: no first screen in {START_S} s ({str(e).splitlines()[0]})")
            try:
                print(log_text(page)[-3000:])
            except Exception:
                pass
            return False
    if page.evaluate(STATE) == "error":
        fail(f"{what}: {page.inner_text('#overlay')}")
        print(log_text(page)[-3000:])
        return False
    timings[what] = round(time.time() - t0, 2)
    return True


def saved_settings(page, seconds=10):
    """config.json as the app keeps it. A write replaces the file in two
    steps (boreale-kit, paths::atomic_write): for a moment it is not there,
    or not yet at the first start, and it is read again."""
    end = time.time() + seconds
    while True:
        try:
            return json.loads(page.evaluate(f"Module.FS.readFile('{DATA}/config.json', {{ encoding: 'utf8' }})"))
        except (PlaywrightError, ValueError):
            if time.time() >= end:
                raise
        time.sleep(0.25)


def steps(page, text):
    """Plays steps (web/simulator.js' runSteps()) and waits for their end."""
    page.evaluate("(text) => runSteps(text)", text)


def shot(page, name):
    # A moment for the screen to settle (Aurore's animations last 300 ms),
    # and as long again as Aurore still holds the input (a screen opening
    # on a busy runner: the footer's hints greyed), up to 5 s; then, two
    # frames later, the canvas as the app drew it.
    time.sleep(1.5)
    end = time.time() + 5
    while time.time() < end and page.evaluate(f"Module.ccall('{ID}_web_busy', 'number', [], [])"):
        time.sleep(0.1)
    page.evaluate("new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(done)))")
    data = page.evaluate("canvas.toDataURL('image/png')")
    with open(os.path.join(OUT, name + ".png"), "wb") as f:
        f.write(base64.b64decode(data.split(",", 1)[1]))


errors = []
SCENARIOS = []
APP = None   # the app's tools/web_smoke_app.py, once imported (below)


def chromium(playwright):
    """The `executable_path` for chromium.launch(): $PLAYWRIGHT_CHROMIUM or
    $CHROMIUM; Playwright's own (None) when installed; else a Chromium or
    Chrome of the system."""
    chosen = os.environ.get("PLAYWRIGHT_CHROMIUM") or os.environ.get("CHROMIUM")
    if chosen:
        return chosen
    if os.path.exists(playwright.chromium.executable_path):
        return None
    return next(filter(None, map(shutil.which, ("chromium", "chromium-browser", "google-chrome"))), None)


def scenario(fn):
    SCENARIOS.append(fn)
    return fn


def run(fn):
    """One scenario, in a Playwright and browsers of its own (its thread's).
    A browser for each start, the last one closed: on a runner, SwiftShader's
    GPU process can crash after a few starts in one browser, which then
    answers nothing more (an evaluate() waits forever)."""
    with sync_playwright() as p:
        browsers = []

        def new_page(**options):
            while browsers:
                browsers.pop().close()
            browser = p.chromium.launch(
                executable_path=chromium(p),
                # WebGL 2 without a GPU: SwiftShader.
                args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"])
            browsers.append(browser)
            # The page allows no eval (its Content-Security-Policy); the test's
            # own wait_for_function needs one.
            context = browser.new_context(**{"viewport": {"width": 1600, "height": 1000}, "locale": "en-US",
                                             "bypass_csp": True, **options})
            page = context.new_page()
            page.on("pageerror", lambda e: errors.append(str(e)))
            return page

        try:
            fn(new_page)
        except Exception as e:   # a timeout, a browser gone: the scenario fails, not the others
            lines = str(e).splitlines()
            fail(f"{fn.__name__}: {lines[0] if lines else e!r}")
            # Playwright's call log: what it was waiting for (an element not
            # visible, not stable, covered by another).
            for line in lines[1:40]:
                print("     ", line)
        finally:
            for browser in browsers:
                browser.close()


# The steps: two presses noted, their link replays them. A start on a tab
# of its own (tab=).
@scenario
def steps_link(new_page):
    page = new_page()
    if open_page(page, APP.FIXED + f"&tab={APP.STEPS_TAB}", "steps"):
        page.focus("#canvas")
        for key in ("ArrowDown", "ArrowDown"):
            time.sleep(0.5)
            page.keyboard.press(key)
        link = page.evaluate("stepsLink()")
        rec = link.split("rec=", 1)[1].split("&")[0] if "rec=" in link else ""
        if rec.split(".").count("down") != 2:
            fail(f"steps: the link does not hold the presses ({link})")
        elif open_page(page, link.split("?", 1)[1], "steps (replayed)") and not wait_logged(page, "steps: done", 30):
            fail("steps: the link's steps were not replayed")
        elif "rec=" in page.url:
            fail(f"steps: rec= stayed in the URL ({page.url})")
        else:
            print("ok   steps link replayed")
        # A report: a new issue on GitHub, the steps link in it.
        url = page.evaluate("() => { let u = ''; const click = HTMLAnchorElement.prototype.click; "
                            "HTMLAnchorElement.prototype.click = function () { u = this.referrerPolicy === 'strict-origin' ? this.href : 'no strict-origin'; }; "
                            "report(); HTMLAnchorElement.prototype.click = click; return u; }")
        if any(part not in url for part in APP.REPORT_HAS) or len(url) > 8000:
            fail(f"report: not a new issue with the steps ({len(url)} characters)")
        else:
            print("ok   report link")


# What to try first, each scene from its link, a scenario each: played one
# after the other in one, a slow runner did not have the time for them all.
def try_scene(new_page, at):
    name = APP.TRIES[at]
    what = f"what to try ({name})"
    page = new_page(service_workers="block")   # it reloads the page (web/sw.js)
    page.goto(BASE, timeout=START_S * 1000)
    page.wait_for_function(f"document.querySelectorAll('#try a').length === {len(APP.TRIES)}", timeout=START_S * 1000)
    query = page.evaluate("(at) => document.querySelectorAll('#try a')[at].href", at).split("?", 1)[1]
    page = new_page()
    if not open_page(page, f"{query}{APP.TRY_ARGS}", what):
        return
    if name not in getattr(APP, "TRY_UNFINISHED", ()) and not wait_logged(page, "steps: done", 120):
        fail(f"{what} did not play to its end")
    failure = getattr(APP, "try_failure", lambda page, name: None)(page, name)
    if failure:
        fail(f"{what}: {failure}")
    shot(page, f"{APP.TRY_PREFIX}_{name}")
    print(f"ok   {what}")


# The CJK font waited for in Japanese.
@scenario
def japanese(new_page):
    page = new_page()
    if open_page(page, "lang=ja&theme=light&now=1791471600&still_focus=1&version=1.0.0:1a2b3c4" + getattr(APP, "JAPANESE_ARGS", ""), "japanese"):
        log = log_text(page)
        # Aurore loads the app's font/cjk for the four languages at once.
        loaded = "Using the app's font for Chinese, Japanese and Korean"
        if loaded not in log or log.index(loaded) > log.index("start-up: first screen ready"):
            fail("japanese: the CJK font was not there at start-up")
        else:
            shot(page, "japanese")
            print("ok   japanese")


# keep=1: the data folder survives a reload. A file of the test's own, since
# the app writes some of its files again at each start: only one written
# before the reload says the page kept the folder.
@scenario
def keep(new_page):
    page = new_page()
    if open_page(page, APP.FIXED + "&keep=1", "keep"):
        page.evaluate(f"Module.FS.writeFile('{DATA}/smoke_kept', 'kept')")
        time.sleep(4)   # the page writes IndexedDB every 3 s
        page.evaluate("saveData()")
        time.sleep(1)
        if open_page(page, APP.FIXED + "&keep=1", "keep (again)"):
            missing = []
            for folder, name in (("", "smoke_kept"), *getattr(APP, "KEPT", ())):
                if name not in page.evaluate(f"Module.FS.readdir('{DATA}{folder}')"):
                    missing.append(f"{folder}/{name}")
            if missing:
                fail(f"keep: the data folder was not kept across a reload (no {', '.join(missing)})")
            else:
                print("ok   keep")


# On a phone: the page laid out for a finger, in portrait and in landscape
# (boreale-site's simulator.css), the pad shown by default on a touch screen.
LAYOUT = """(under) => {
  const box = (s) => { const r = document.querySelector(s).getBoundingClientRect(); return [r.left, r.top, r.right, r.bottom]; };
  const small = [...document.querySelectorAll('input, select, textarea')]
    .filter((e) => e.type !== 'checkbox' && e.offsetParent && parseFloat(getComputedStyle(e).fontSize) < 16)
    .map((e) => e.id || e.name || e.tagName);
  return { wide: document.documentElement.scrollWidth > innerWidth + 1, small, screen: box('.screen'),
           dpad: box('.dpad'), face: box('.face'), under: under ? box(under) : null,
           shown: !document.querySelector('#pad').hidden };
}"""


def full_screen(page, button, on, problems):
    """Taps `button` until the page is in full screen (`on`) or out of it. A
    loaded runner can take seconds to answer, or lose the tap: what the page
    said is printed, and a second tap decides."""
    wanted = f"document.documentElement.classList.contains('game') === {'true' if on else 'false'}"
    for attempt in (1, 2):
        page.tap(button)
        try:
            page.wait_for_function(wanted, timeout=15000)
            return True
        except PlaywrightTimeout:
            state = page.evaluate("""() => ({ element: document.fullscreenElement?.tagName ?? null,
                classes: document.documentElement.className, refused: window.smokeRefused ?? 0,
                active: navigator.userActivation.isActive, visible: document.visibilityState })""")
            print(f"::warning title=Web smoke::phone: {button} tapped ({attempt}/2), nothing after 15 s: {state}")
    problems.append(f"full screen: {button} does nothing")
    return False


@scenario
def phone(new_page):
    page = new_page(viewport={"width": 402, "height": 874}, is_mobile=True, has_touch=True)
    if not open_page(page, APP.FIXED, "phone"):
        return
    under = getattr(APP, "UNDER_PAD", None)
    m = page.evaluate(LAYOUT, under)
    if not m["shown"]:
        return fail("phone: no pad on a touch screen")
    problems = []
    if m["wide"]:
        problems.append("portrait: wider than the screen")
    if m["small"]:
        problems.append(f"fields under 16px (iOS zooms into them): {', '.join(m['small'])}")
    if not m["screen"][3] <= m["dpad"][1] or (under and not m["dpad"][1] < m["under"][1]):
        problems.append("portrait: the pad is not right under the screen")
    page.set_viewport_size({"width": 874, "height": 402})
    m = page.evaluate(LAYOUT, under)
    if m["wide"]:
        problems.append("landscape: wider than the screen")
    if not (m["dpad"][2] <= m["screen"][0] and m["face"][0] >= m["screen"][2]):
        problems.append("landscape: the pad is not on either side of the screen")
    if max(m["screen"][3], m["dpad"][3], m["face"][3]) > 402:
        problems.append("landscape: the screen or the pad below the screen's bottom")
    # What iOS' share sheet (Add to Home Screen) can leave the page: an error
    # of a script it may not read. Not the app's: it goes on.
    page.evaluate("window.dispatchEvent(new ErrorEvent('error', {message: 'Script error.'}))")
    if page.evaluate(STATE) == "error":
        problems.append("a 'Script error.' not of the page's stopped the app")
    # Full screen (Android): only the screen and the pad, then back.
    page.evaluate("document.addEventListener('fullscreenerror', () => { window.smokeRefused = (window.smokeRefused ?? 0) + 1; })")
    if full_screen(page, "#fullscreen", True, problems):
        if page.is_visible(".top") or page.is_visible(".controls"):
            problems.append("full screen: the header or the tools still shown")
        if full_screen(page, "#fs-exit", False, problems) and not page.is_visible(".top"):
            problems.append("full screen left: no header")
    for p in problems:
        fail(f"phone: {p}")
    if not problems:
        print("ok   phone: portrait, landscape and full screen")


# The service worker, as on GitHub Pages: no headers from the server.
@scenario
def service_worker(new_page):
    sw_page = new_page()
    sw_context = sw_page.context
    if open_page(sw_page, APP.FIXED, "service worker", PAGES):
        if not sw_page.evaluate("self.crossOriginIsolated && !!navigator.serviceWorker.controller"):
            fail("service worker: the page is not isolated by it")
        else:
            print("ok   service worker: isolated")
        # Its own cache, named after its scope (web/sw.js).
        cached = sw_page.evaluate(
            f"navigator.serviceWorker.ready.then((r) => caches.open('{ID}-simulator:' + new URL(r.scope).pathname))"
            ".then((c) => c.keys()).then((k) => k.map((r) => r.url))")
        if not any(f"{ID}.wasm?v=" in u for u in cached) or not any(f"{ID}.data?v=" in u for u in cached):
            fail(f"service worker: {NAME}'s files are not kept ({cached})")
        else:
            print(f"ok   service worker: {NAME}'s files kept")
        sw_context.set_offline(True)
        if open_page(sw_page, APP.FIXED, "offline", PAGES):
            print("ok   offline")
        sw_context.set_offline(False)


# The app's own scenarios, which import this module, running as a script, by
# its name; then one scenario per scene to try.
sys.modules["web_smoke"] = sys.modules[__name__]
sys.path.insert(1, os.path.join(app_identity.ROOT, "tools"))
APP = __import__("web_smoke_app")
for at, name in enumerate(APP.TRIES):
    fn = functools.partial(try_scene, at=at)
    fn.__name__ = f"{APP.TRY_PREFIX}_{name}"
    scenario(fn)


if CHILD:
    # One scenario (WEB_SMOKE_CHILD), its results in a file for the run.
    name, result = CHILD.split(":", 1)
    run(next(fn for fn in SCENARIOS if fn.__name__ == name))
    with open(result, "w") as f:
        json.dump({"failures": failures, "timings": timings, "errors": errors}, f)
    sys.exit(0)

# The longest first, so that they do not end the run alone. WEB_SMOKE_ONLY:
# some of them, by name (unlock_error,tour).
SCENARIOS.sort(key=lambda fn: fn.__name__ not in getattr(APP, "FIRST", ()))
if os.environ.get("WEB_SMOKE_ONLY"):
    SCENARIOS = [fn for fn in SCENARIOS if fn.__name__ in os.environ["WEB_SMOKE_ONLY"].split(",")]
jobs = max(1, int(os.environ.get("WEB_SMOKE_JOBS") or os.cpu_count() or 2))
results = tempfile.mkdtemp()
queue, running = list(SCENARIOS), []
while queue or running:
    while queue and len(running) < jobs:
        fn = queue.pop(0)
        result = os.path.join(results, fn.__name__ + ".json")
        # In a process group of its own, with its browsers: stopped all at once.
        proc = subprocess.Popen([sys.executable, "-u", __file__, SITE, OUT], start_new_session=True,
                                env={**os.environ, "WEB_SMOKE_CHILD": f"{fn.__name__}:{result}",
                                     "WEB_SMOKE_BASE": BASE, "WEB_SMOKE_PAGES": PAGES})
        running.append((proc, fn, result, time.time()))
    time.sleep(0.5)
    for item in list(running):
        proc, fn, result, started = item
        if proc.poll() is None:
            if time.time() - started <= SCENARIO_S:
                continue
            # The scenario and its browsers: Playwright closes them on
            # SIGTERM; what is left, killed.
            os.killpg(proc.pid, signal.SIGTERM)
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
            fail(f"{fn.__name__}: still running after {SCENARIO_S} s, stopped")
        elif os.path.exists(result):
            with open(result) as f:
                r = json.load(f)
            failures += r["failures"]
            timings.update(r["timings"])
            errors += r["errors"]
        else:
            fail(f"{fn.__name__}: its process ended without a result ({proc.returncode})")
        running.remove(item)
for e in errors:
    fail(f"page error: {e}")

server.shutdown()
pages_server.shutdown()
with open(os.path.join(OUT, "timings.json"), "w") as f:
    json.dump(timings, f, indent=1)
print("starts (s): " + ", ".join(f"{k} {v}" for k, v in timings.items()))
if failures:
    print(f"{len(failures)} failure(s)")
    sys.exit(1)
print("web smoke test: ok")
