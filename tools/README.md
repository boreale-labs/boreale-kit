# The kit's tools

Two are the kit's own checks (`make check`): `check_sources.py` (the layers of `source/`) and `check_resources.py` (the string catalogs; `same_as_english.json` lists the texts a language rightly writes as English does).

The others are the apps', shared here: an app runs them from its own folder, out of its submodule (`python3 library/boreale-kit/tools/visual_check.py …`), so a job that runs one checks the submodule out. They find the app and its names (`source/app_id.h`) through `app_identity.py`; what else differs from one app to the other is in the app's files, never in a tool.

| Tool | What it does | What it reads in the app |
|---|---|---|
| `check_nro.py` | The Switch binaries carry libnx's 21.0.0 marker, and their RomFS | The files given |
| `visual_check.py` | The smoke test's screenshots against the reference ones | `library/aurore` (the footer's font) |
| `visual_refs.py` | Those references: kept, fetched, zipped for a release, compared between two | `tests/visual/<scenario>/SCREENS`, `.visual-refs/` |
| `perf_frames.sh` | One screen's cost per frame, in the desktop build | `build-desktop/<app id>`, `tests/perf/app.env` (optional: a `VAR=value` a line) |
| `draw_budget.py` | Each screen's draw calls and triangles against a reference | `tests/perf/draw_budget.json`: the screens, their `keys` and their counters |
| `check_web_params.py` | The web simulator's settings have every simulator variable, and their texts | `source/`, `web/params.json`, `web/i18n/`, `docs/contributing/simulator.md` |
| `web_cjk_font.py` | The web simulator's Japanese, Korean and Chinese font, cut out of Noto Sans CJK (needs fontTools) | `resources/i18n/`, the kit's and Aurore's |
| `simulator_audience.py` | The published simulator's visits counted as its website's | `library/boreale-site` |

`python3 -m unittest discover -s tests/tools` tests them on a made-up app (ImageMagick for the visual ones).

The apps' host tests share `tests/check.h`, `tests/fs.hpp`, `tests/temp_dir.hpp` and `tests/fake_switch_base.h` the same way, with `-Ilibrary/boreale-kit/tests`.
