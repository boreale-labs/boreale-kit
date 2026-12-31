# The web simulators' page

Each app runs in the browser (its `make web`), in a page whose logic is here:

| File | What it does |
|---|---|
| `simulator.js` | the page: settings from the URL, the panel, start-up, the pad, screenshots, steps and tour |
| `sim_logic.js` | what touches neither the page nor the app (languages, URL, variables, steps); tested with Node |
| `sw.js` | the service worker: the headers threads need, and the app's files kept |

The smoke test is [`tools/web_smoke.py`](../tools/web_smoke.py).

## What the app keeps

Its own `web/`: `index.html`, `theme.js`, `params.json`, `i18n/`, `manifest.webmanifest`, and `app.js`. Its build copies the three files above next to them, and `index.html` loads `app.js` first, before `sw.js`, then `sim_logic.js` and `simulator.js`.

`app.js` defines `SimApp` (and exports it for Node's tests). It is read by the page and by the service worker, so only definitions run when it loads.

| Key | What it is |
|---|---|
| `name` | the app's name (`PlayGuard`) |
| `id` | its files (`<id>.js`), ccalls (`<id>_web_*`), variables (`<ID>_SIM_*`) and `<body data-<id>>` |
| `storage` | the prefix of what the page keeps in `localStorage` (`theme.js` reads `<storage>-theme`) |
| `repo` | where a report goes without `build.json` |
| `siteSource` | `utm_source` of the links to Boréale's sites |
| `data` | the data folder (`util/paths.cpp`), kept in IndexedDB with `keep` |
| `keptPerDeployment` | a database per deployment rather than one named after `data` |
| `configSchema` | `config.json`'s schema: a newer file is not written over (`null`: none) |
| `config` | what `config.json` always starts with |
| `lookAskWith` | the setting that starts a console never set up, which asks for its look |
| `buildFiles` | files of the build the service worker keeps, besides `<id>.js`, `.wasm`, `.data` and `cjk.otf` |
| `reports` | whether the report button opens an issue (`false`: it says "soon") |
| `reportQuery(body, build)` | the issue's query, for an issue form (optional) |
| `tourSteps(sim)` | the tour's steps |
| `page` | optional hooks: `setUp(sim)` once the texts are there, `env(env, sim)` and `preRun(module, sim)` before the app starts, `ready(sim)` at its first screen, `applied(sim)` after a setting changed without a restart |

`sim` is what a hook gets of the page (see `simulator.js`): `$`, `el`, `t`, `log`, `toast`, `apply`, `writeData`, `freeze`, `canvas`, `current`, `startValues`, `known`, `language`, `running` and `version`.

Tests: `node --test tests/web/*.test.js`, on a made-up app. An app tests its own `app.js` and `params.json` with `require('…/web/sim_logic.js')(require('…/web/app.js'))`.
