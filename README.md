<div align="center">

<picture>
  <source media="(prefers-color-scheme: light)" srcset=".github/readme/banner-light.webp">
  <img src=".github/readme/banner-dark.webp" alt="boreale-kit: the C++23 kit shared by Boréale's apps" width="760">
</picture>

</div>

# boreale-kit

The C++23 library that [PlayGuard](https://github.com/boreale-labs/PlayGuard) and [Pulka](https://github.com/boreale-labs/Pulka) share: the screens, flows and helpers that both apps need. It sits on [Aurore](https://github.com/boreale-labs/Aurore) (UI) and [boreale-link](https://github.com/boreale-labs/boreale-link) (MQTT, TLS) and knows nothing of a particular app, which describes itself through `kit_app.hpp`, `kit_settings.hpp` and `ui/app_hooks.hpp`.

It is written for these apps. There is nothing to install on a console, and the interface can change between releases.

[![latest release](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fraw.githubusercontent.com%2Fboreale-labs%2Fboreale-kit%2Fmain%2F.release-please-manifest.json&query=%24%5B%27.%27%5D&prefix=v&label=release&color=blue)](https://github.com/boreale-labs/boreale-kit/tags)
[![ci](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml/badge.svg)](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml)
[![license: GPLv3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)

[Features](docs/features.md) · [Using it](docs/using.md) · [Tools](tools/README.md) · [Changelog](CHANGELOG.md)

## What it contains

- **Updates**: check, install and rollback of the app and its sysmodules, development builds from CI, SHA-256 and manifest checks.
- **Appearance**: choice of the look and palette, the landscape screens (Mosaic, Horizon), seasonal decor.
- **Shared screens**: start-up, notifications, help on a setting, About, What's new, sign-in by QR code, list export (CSV, JSON, XLSX, PDF).
- **System care**: no sleep during a long job, HOME button blocked while the SD card is written.
- **Logs and reports**: journal, diagnostics, masking of serial numbers, ids and addresses in anything that leaves the console.
- **Lantern client flows**: pairing, encrypted app backups (with what is being sent, how far, what a backup holds when the app names it: `App::contents`, and one left on the SD card for the console's agent to finish when the app is closed: link `core/outbox.c` and boreale-link's `bl_relay_nx.c`, `bl_jread.c` and `bl_json.c`), messages, sharing consent, servers in maintenance, waiting lines (for an app that links lantern-sdk).

[Each feature, with its entry points](docs/features.md)

<picture>
  <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/boreale-labs/PlayGuard/main/.github/readme/week-light.webp">
  <img src="https://raw.githubusercontent.com/boreale-labs/PlayGuard/main/.github/readme/week-dark.webp" alt="PlayGuard's week screen, drawn with view/horizon_scene" width="640">
</picture>

<sub>PlayGuard's week, drawn with `view/horizon_scene`.</sub>

## Use it in an app

It is a git submodule, `library/boreale-kit`, compiled with the app's own toolchain and flags: [using it](docs/using.md). The keys the apps share: [docs/keys.md](docs/keys.md).

## Build and test

```sh
git clone --recursive https://github.com/boreale-labs/boreale-kit && cd boreale-kit
make test    # host tests, gcc or clang, with the sanitizers
make check   # the tests, the layer rules and the string catalogs
```

## Layout

| Path | |
|---|---|
| `source/util/`, `source/core/` | helpers without UI, and what talks to the console |
| `source/action/` | flows: update, sign-in, backup, export |
| `source/view/`, `source/activity/`, `source/ui/` | widgets, screens, hooks |
| `source/lantern_kit/` | the Lantern client side |
| `source/sim/` | stand-ins for the desktop build |
| `web/` | [the web simulators' page](web/README.md) |
| `resources/i18n/` | the 15 string catalogs, checked by `tools/check_resources.py` |
| `tests/<suite>/` | host tests |

`tools/check_sources.py` enforces which layer may include which.

## Contributing

Changes are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) for the build, the tests and the pull request rules, the [changelog](CHANGELOG.md) for what each release changed, the [code of conduct](CODE_OF_CONDUCT.md), and [SECURITY.md](SECURITY.md) to report a vulnerability.

## How it's made

[![Human-led, AI-assisted](https://raw.githubusercontent.com/boreale-labs/boreale/main/branding/badge-ai.svg)](https://boreale.dev/how/?utm_source=github&utm_medium=readme)

boreale-kit is built by [JigSawFr](https://github.com/JigSawFr), a full-stack engineer who has shipped production software for years, with AI coding assistants as part of the toolbox.

- **I decide**: architecture, scope, what ships and what doesn't.
- **AI helps write**: first drafts of code and tests, docs, and the translations.
- **I review everything**: every change is read, tested and signed before it reaches `main`.

Nothing in the kit calls an AI service. More on [boreale.dev](https://boreale.dev/how/?utm_source=github&utm_medium=readme).

## License and credits

[GPL-3.0](LICENSE). Part of [Boréale](https://boreale.dev/?utm_source=github&utm_medium=readme). The kit is not affiliated with Nintendo.
