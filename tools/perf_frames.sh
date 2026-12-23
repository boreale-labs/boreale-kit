#!/bin/bash
# Per-frame cost of one screen of an app's desktop build, headlessly.
#
#   tools/perf_frames.sh <name> [VAR=value ...]
#
# Starts the app's build-desktop/<app id> on an Xvfb display (software GL, the
# same conditions as the smoke test: fixed console time, still focus), presses
# the keys of PERF_KEYS, lets the screen settle, takes a screenshot and quits.
# The app records one line per frame while it runs (<APP>_SIM_STATS, its
# main.cpp): the frame time with the FPS limiter off and nanovg's own counters
# (draw calls, triangles). The summary covers the last 4 s, the steady state.
# Everything lands in build-desktop/perf/<name>/.
#
# PERF_KEYS: the keys pressed before the screenshot, 0.6 s apart (xdotool
# names; Return is A, Escape B): "Right Down Right Return" reaches a deeper
# screen, none stays on the one the app opens on. PERF_START: the seconds the
# app gets to open before them (4). PERF_REDRAW=false draws every frame
# (redraw_on_demand off, the app's default is on: the lines then count the
# frames drawn, not the frames run). PERF_THEME=light runs the light variant,
# PERF_LOOK=horizon (or mosaique) another look than Boréale.
# Extra VAR=value pairs go to the app: <APP>_SIM_CADRAN_NOGLOW=1 and
# <APP>_SIM_CADRAN_NORING=1 leave out the look's two custom draws (the
# background glow, the ring's arcs), any <APP>_SIM_* knob of the simulated
# console works.
#
# What one app always needs is in its tests/perf/app.env, when it has one: a
# VAR=value a line (the value as it is, no quotes; # starts a comment line),
# its defaults for the PERF_* above and its simulator's variables (no network,
# a made-up version...). The environment, then the command line, win over it.
#
# Software GL rasterises on the CPU, so these figures weigh fills (pixels)
# far more than the console's GPU does; compare screens with each other,
# do not read them as console milliseconds. Needs xvfb-run, xdotool,
# ImageMagick and dbus (dbus-run-session: Aurore asks the session bus for
# a screensaver inhibitor and aborts without one).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
NAME="${1:?usage: tools/perf_frames.sh <name> [VAR=value ...]}"; shift
# The app's folder and names (tools/app_identity.py).
names="$(python3 "$HERE/app_identity.py")" || exit 1
{ read -r ROOT; read -r _; read -r ID; read -r PREFIX; } <<< "$names"
APP="$ROOT/build-desktop/$ID"
DIR="$ROOT/build-desktop/perf/$NAME"
[ -x "$APP" ] || { echo "no desktop build ($APP): make desktop first"; exit 1; }

# default NAME VALUE: exported, unless the environment has it (even empty).
default() { [ -n "${!1+set}" ] || export "$1=$2"; }
if [ -f "$ROOT/tests/perf/app.env" ]; then
  while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in ''|'#'*) continue ;; esac
    [[ "$line" =~ ^[A-Z][A-Z0-9_]*= ]] || { echo "tests/perf/app.env: not a VAR=value line: $line"; exit 1; }
    default "${line%%=*}" "${line#*=}"
  done < "$ROOT/tests/perf/app.env"
fi
default "${PREFIX}_SIM_NOW" 1791475200
default "${PREFIX}_SIM_STILL_FOCUS" 1
export "${PREFIX}_SIM_STATS=$DIR/stats.txt"

rm -rf "$DIR"; mkdir -p "$DIR/run/${ID}_data"
# French, dark (PERF_THEME=light for the other variant).
echo "{\"language\":\"fr\",\"theme\":\"${PERF_THEME:-dark}\",\"redraw_on_demand\":${PERF_REDRAW:-true},\"look_extra\":{\"schema\":1,\"values\":{\"kit/appearance\":\"${PERF_LOOK:-boreale}\"}}}" > "$DIR/run/${ID}_data/config.json"

# The steps on the display, as a script: an exported function does not
# survive xvfb-run and dbus-run-session.
cat > "$DIR/inner.sh" <<INNER
cd "$DIR/run" || exit 1
export LIBGL_ALWAYS_SOFTWARE=1 TZ=UTC
"$APP" > app.log 2>&1 &
pid=\$!
sleep ${PERF_START:-4}
for k in ${PERF_KEYS:-}; do xdotool keydown "\$k" sleep 0.05 keyup "\$k"; sleep 0.6; done
sleep 6
import -window root "$DIR/shot.png"
kill -TERM \$pid; sleep 1; kill -KILL \$pid 2>/dev/null; wait \$pid 2>/dev/null
INNER
BUS=""; command -v dbus-run-session > /dev/null && BUS="dbus-run-session --"
env "$@" xvfb-run -a -s "-screen 0 1280x720x24" $BUS bash "$DIR/inner.sh"

python3 - "$DIR/stats.txt" <<'PY'
import statistics, sys
rows = [list(map(int, l.split())) for l in open(sys.argv[1]) if len(l.split()) == 6]
if not rows:
    print("no frames recorded (see app.log)"); sys.exit(1)
end = rows[-1][0]
win = [r for r in rows if end - r[0] <= 4_000_000]
ft = sorted(r[1] for r in win)
p95 = ft[min(len(ft) - 1, int(0.95 * len(ft)))]
print(f"frames: {len(win)} in the last 4 s ({len(win) / 4:.0f} fps, limiter off)")
print(f"frame time: median {statistics.median(ft) / 1000:.2f} ms, p95 {p95 / 1000:.2f} ms, mean {statistics.mean(ft) / 1000:.2f} ms")
m = lambda i: statistics.mean(r[i] for r in win)
print(f"nanovg per frame: {m(2):.0f} draw calls, {m(3):.0f} fill tris, {m(4):.0f} stroke tris, {m(5):.0f} text tris")
PY
