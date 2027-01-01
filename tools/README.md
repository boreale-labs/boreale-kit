# The kit's tools

Six are the kit's own: three checks (`make check`), `check_sources.py` (the layers of `source/`), `check_icons.py` (every icon the screens name is one Aurore draws; an app may run it against its own Aurore), `check_resources.py` (the string catalogs; `same_as_english.json` lists the texts a language rightly writes as English does), and `look_assets.py`, which makes the fonts and the pictures of [`looks/`](../looks/README.md) from their sources. `look_feasts.py` draws the pictures of the feasts from the websites' own, and `feast_days.js` writes what their calendar answers for `tests/feasts`.

The others are the apps', shared here: an app runs them from its own folder, out of its submodule (`python3 library/boreale-kit/tools/visual_check.py …`), so a job that runs one checks the submodule out. They find the app and its names (`source/app_id.h`) through `app_identity.py`; what else differs from one app to the other is in the app's files, never in a tool.

| Tool | What it does | What it reads in the app |
|---|---|---|
| `app_resources.py` | The static checks on an app's resources every app shares (catalogs, keys, layouts, docs against code, files that may not ship); not run by itself: the app's `tools/check_resources.py` imports it, adds its own rules (`AppRules`) and calls `main()` | `source/app_id.h`, `source/`, `resources/`, `docs/` |
| `carry_agent.py` | The agent the `.nro` carries (`--switch2`: the kaiHEN plugin) and its `version.txt` | `library/boreale-link`; `CARRY_RELEASE_ONLY=1` for a release |
| `pack_catalogs.py` | The string catalogs of the assembled resources, compressed (Switch build) | The folder given |
| `next_version.py` | The release a development build leads to | `CMakeLists.txt`, the open release pull request |
| `boreale_shot.py` | A release's screenshot offered to boreale.dev, as a pull request there | The screenshot given; `--name`, `--tag` |
| `check_nro.py` | The Switch binaries carry libnx's 21.0.0 marker, and their RomFS | The files given |
| `visual_check.py` | The smoke test's screenshots against the reference ones | `library/aurore` (the footer's font) |
| `visual_refs.py` | Those references: kept, fetched, zipped for a release, compared between two | `tests/visual/<scenario>/SCREENS`, `.visual-refs/` |
| `perf_frames.sh` | One screen's cost per frame, in the desktop build | `build-desktop/<app id>`, `tests/perf/app.env` (optional: a `VAR=value` a line) |
| `draw_budget.py` | Each screen's draw calls and triangles against a reference | `tests/perf/draw_budget.json`: the screens, their `keys` and their counters |
| `web_smoke.py` | The web simulator in headless Chromium: what every app's page does (needs Playwright) | `tools/web_smoke_app.py`: the app's own scenarios and values |
| `art_scenes.py` | The scenes of the simulators' made-up games, as SVG: imported by the app's renderer | The renderer (`tools/sim_art.py`, `tools/web_demo_art.py`) |
| `linked_apps_fixture.py` | The linked apps (`bl:link`) of a simulated card, one waiting and one allowed, for a smoke test that imports it | The `config/boreale/` it is given |
| `check_web_params.py` | The web simulator's settings have every simulator variable, and their texts | `source/`, `web/params.json`, `web/i18n/`, `docs/contributing/simulator.md` |
| `web_cjk_font.py` | The web simulator's Japanese, Korean and Chinese font, cut out of Noto Sans CJK (needs fontTools) | `resources/i18n/`, the kit's and Aurore's |
| `simulator_audience.py` | The published simulator's visits counted as its website's | `library/boreale-site` |
| `release_page.sh` | The page of a GitHub release laid out, with its summary, its screens and its discussion | `source/app_id.h`, `.github/release-notes/`, `resources/img/emoji/` |

## The release page

`release_page.sh vX.Y.Z` prints the page of an app's release; with `--apply`, it publishes it and keeps the release's discussion the same. On a draft it opens no discussion (the app does when it publishes) and, while the image of the screens is missing, leaves the title, which holds the publication; on a locked (immutable) release it keeps the image already there. It calls `release_notes.py` (the layout, from release-please's notes), `summarize_release.py` (a summary by a language model, only without a hand-written one) and `visual_refs.py` (the screens that changed). An app's words are in its `.github/release-notes/`, all optional:

- `<version>.md`: the summary of that release, written by hand;
- `install.md`: the *Install* section, heading included. `{dl}` is the address of the release's assets, `{repo}` the repository's, `{tag}` `vX.Y.Z`, `{utm}` the parameters of a link to the app's site, `{size:<asset>}` its size in brackets and `{firmware}` a sentence on the firmware checked (from the release's `compat.json`), both empty when not known. Without the file, no such section;
- `about.md`: what the app is and who reads its notes, a paragraph each, for the language model. Without the file, no model is asked.

The page counts on the assets `<app id>.zip`, `<app id>.nro`, `SHA256SUMS.txt` with a provenance attestation, and, for the screens, `<app id>-screens.zip` (`visual_refs.py zip`).

`python3 -m unittest discover -s tests/tools` tests them on a made-up app (ImageMagick for the visual ones).

The apps' host tests share `tests/check.h`, `tests/fs.hpp`, `tests/temp_dir.hpp` and `tests/fake_switch_base.h` the same way, with `-Ilibrary/boreale-kit/tests`.

## The kit's own CI

`ci_summary.py` writes the job summaries of `.github/workflows/ci.yml`, and `compile_each.sh` runs its compile-only passes, one file at a time on every core, keeping each failure apart for the summary. Compilations go through ccache (`.github/actions/ccache`): main's runs write the caches, pull requests only read them.
