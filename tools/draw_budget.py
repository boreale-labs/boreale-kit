#!/usr/bin/env python3
"""Draw-call budget: nanovg's draw calls and triangles per screen of the
desktop build, against a reference kept in the repository.

    tools/draw_budget.py                 compare with tests/perf/draw_budget.json
    tools/draw_budget.py --update        measure again and rewrite the reference
    tools/draw_budget.py --only <name>   one screen

Needs the desktop build (`make desktop`) and what tools/perf_frames.sh needs
(xvfb-run, xdotool, ImageMagick, dbus). The counters are the ones of
tools/perf_frames.sh (<APP>_SIM_STATS): they depend on what the screen
draws, not on how fast the machine is, so a pull request that makes a screen
draw more fails here whatever the runner. Every frame is drawn
(PERF_REDRAW=false) and the figure of a screen is the median of its steady
state, the last 4 s. The festive decor (it follows the date) is left out: its
cost is measured apart, with tools/perf_frames.sh.

The screens are the app's, in the reference: each has its `keys`, pressed
before the measure (xdotool names, tools/perf_frames.sh; "" for the screen
the app opens on), and its two counters. To add one, write its name and its
keys, then run --update.

A screen fails when a counter goes over its reference by more than the
tolerance (TOLERANCE of it, at least SLACK counts: a label that wraps one
more line must not need an update of the reference). A counter that went
down by as much is reported, not failed: run with --update and commit the file
so the new, lower figure is the one the next pull request is held to.

Screens that all measure the same are not screens: it means the keys did not
reach them (a banner or dialog took the focus, the first reference was drawn
that way: three times 1 632 calls, the update screen). The tool stops, in the
comparison and in --update, instead of holding the app to the wrong screen.

The reference carries `schema` (docs/contributing/formats.md): a reference
written by a newer version of this tool is not compared (an error that says
so), a screen without its counters asks for --update, and what this tool does
not know in the file is kept.
"""
import argparse
import json
import os
import statistics
import subprocess
import sys

from app_identity import ROOT, app_id

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(ROOT, "tests", "perf", "draw_budget.json")
SCHEMA = 1
TOLERANCE = 0.05   # 5 % over the reference
SLACK = {"draw_calls": 3, "triangles": 60}
COUNTERS = ("draw_calls", "triangles")


def measure(name, keys):
    """The median draw calls and triangles per frame of one screen."""
    out = os.path.join(ROOT, "build-desktop", "perf", f"budget-{name}")
    # The festive decor follows the date of the day: left out (the simulator's
    # <APP>_SIM_NO_FESTIVE), so that the figures are the screen's own in any
    # month: a reference taken in December would let 270 more calls through the
    # rest of the year.
    env = dict(os.environ, PERF_REDRAW="false", PERF_KEYS=keys)
    env[app_id("APP_ENV") + "_SIM_NO_FESTIVE"] = "1"
    p = subprocess.run([os.path.join(HERE, "perf_frames.sh"), f"budget-{name}"],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    rows = []
    try:
        with open(os.path.join(out, "stats.txt")) as f:
            rows = [list(map(int, l.split())) for l in f if len(l.split()) == 6]
    except OSError:
        pass
    if not rows:
        sys.exit(f"{name}: no frames recorded\n{p.stdout}")
    end = rows[-1][0]
    win = [r for r in rows if end - r[0] <= 4_000_000]
    return {
        "draw_calls": round(statistics.median(r[2] for r in win)),
        "triangles": round(statistics.median(r[3] + r[4] + r[5] for r in win)),
    }


def limit(ref, counter):
    return ref + max(SLACK[counter], int(ref * TOLERANCE))


def load():
    try:
        with open(REF) as f:
            doc = json.load(f)
    except OSError:
        sys.exit(f"no {os.path.relpath(REF, ROOT)}: write its screens and their keys (tools/draw_budget.py says how)")
    if not isinstance(doc, dict) or not isinstance(doc.get("screens"), dict):
        sys.exit(f"{os.path.relpath(REF, ROOT)}: no screens")
    if doc.get("schema", 0) > SCHEMA:
        sys.exit(f"{os.path.relpath(REF, ROOT)} is schema {doc['schema']}, newer than this tool's {SCHEMA}: nothing done")
    for name, screen in doc["screens"].items():
        if not isinstance(screen, dict) or not isinstance(screen.get("keys"), str):
            sys.exit(f"{os.path.relpath(REF, ROOT)}: {name} has no `keys`, the ones that reach it")
    return doc


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--update", action="store_true", help="rewrite the reference with what is measured")
    ap.add_argument("--only", action="append", metavar="NAME", help="measure these screens only")
    args = ap.parse_args()
    doc = load()
    ref = doc["screens"]
    names = args.only or list(ref)
    unknown = [n for n in names if n not in ref]
    if unknown or not names:
        ap.error(f"{', '.join(unknown) or 'no screen'}: not in {os.path.relpath(REF, ROOT)} ({', '.join(ref) or 'empty'})")

    got = {n: measure(n, ref[n]["keys"]) for n in names}
    for n in names:
        print(f"{n:8} {got[n]['draw_calls']:5} draw calls {got[n]['triangles']:7} triangles")

    if len(names) > 1 and len({tuple(got[n].items()) for n in names}) == 1:
        sys.exit("every screen measures the same: the keys did not reach them (a banner or dialog "
                 "has the focus?). Look at build-desktop/perf/budget-*/shot.png")

    if args.update:
        doc["schema"] = SCHEMA
        for n in names:
            ref[n].update(got[n])
        with open(REF, "w") as f:
            json.dump(doc, f, indent=2)
            f.write("\n")
        print(f"wrote {os.path.relpath(REF, ROOT)}")
        return 0

    failed = False
    for n in names:
        if not all(isinstance(ref[n].get(c), int) for c in COUNTERS):
            print(f"::error title=Draw budget ({n})::no reference for this screen: tools/draw_budget.py --update")
            failed = True
            continue
        for c in COUNTERS:
            r, g = ref[n][c], got[n][c]
            if g > limit(r, c):
                print(f"::error title=Draw budget ({n})::{c} {g} over the reference {r} "
                      f"(limit {limit(r, c)}): the screen draws more than before. Fix it, or if it is meant, "
                      f"run tools/draw_budget.py --update and commit tests/perf/draw_budget.json")
                failed = True
            elif g < r - max(SLACK[c], int(r * TOLERANCE)):
                print(f"::notice title=Draw budget ({n})::{c} {g} under the reference {r}: "
                      f"run tools/draw_budget.py --update to hold the next change to the lower figure")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
