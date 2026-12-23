<div align="center">

<picture>
  <source media="(prefers-color-scheme: light)" srcset=".github/readme/banner-light.webp">
  <img src=".github/readme/banner-dark.webp" alt="boreale-kit: what the Boréale apps share, written once" width="100%">
</picture>

### boreale-kit — The C++23 kit shared by Boréale apps.

A screen two apps need is written once, and gets better in both.

[![latest release](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fraw.githubusercontent.com%2Fboreale-labs%2Fboreale-kit%2Fmain%2F.release-please-manifest.json&query=%24%5B%27.%27%5D&prefix=v&label=release&color=blue)](https://github.com/boreale-labs/boreale-kit/tags)
[![license: GPLv3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)

[**What&nbsp;it&nbsp;does**](docs/features.md) ·
[**Using&nbsp;it**](docs/using.md) ·
[**Changelog**](CHANGELOG.md) ·
[**Boréale**](https://boreale.dev/?utm_source=github&utm_medium=readme)

</div>

## The parts every app needs, already there

<picture>
  <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/boreale-labs/PlayGuard/main/.github/readme/week-light.webp">
  <img src="https://raw.githubusercontent.com/boreale-labs/PlayGuard/main/.github/readme/week-dark.webp" alt="PlayGuard's week, drawn with the kit's screens on a shore: the places at the top, bars over the lake, and the notifications' bell" width="100%">
</picture>

[PlayGuard](https://github.com/boreale-labs/PlayGuard) and [Pulka](https://github.com/boreale-labs/Pulka) are built with it, in the same looks and the same 15 languages. An app says who it is, what its settings are and which screens to hook; the kit brings the rest:

- **Updates that can be undone.** The check, the install and the way back, for the app and its sysmodules.
- **Looks.** The choice of an appearance at the first start and in the settings, a main screen over a landscape, seasonal decor.
- **Everyday screens.** Start-up, notifications, help on a setting, About, What's new, exporting a list.
- **Care with the console.** It does not fall asleep in the middle of a job, and a write to the SD card is not cut short.
- **Reports that name no one.** Serial numbers, ids and addresses are masked before anything leaves the console.
- **Lantern.** Signing in by QR code, encrypted backups, a server's messages, and one clear question about what is shared.

[Everything it does](docs/features.md), part by part.

> [!NOTE]
> A library for the Boréale apps, not an app: there is nothing to install on a console. It sits on [Aurore](https://github.com/boreale-labs/Aurore) (the interface) and [boreale-link](https://github.com/boreale-labs/boreale-link) (the remote link).

## Try it on your computer

```sh
git clone --recursive https://github.com/boreale-labs/boreale-kit && cd boreale-kit
make test    # the host tests, gcc or clang, with the sanitizers
make check   # the tests, the layer rules and the string catalogs
```

In an app it is a submodule, `library/boreale-kit`, built with the app's own toolchain: [using it](docs/using.md).

## Documentation

[What the kit does](docs/features.md) · [Using it in an app](docs/using.md) · [its tools](tools/README.md)

The code is the reference: `source/<layer>/` (util, core, sim, lantern_kit, action, activity, view, ui) with the layer rules in `tools/check_sources.py`, the host tests in `tests/<suite>/`, and the string catalogs checked by `tools/check_resources.py`. The apps also share its [tools](tools/README.md) (visual check, draw budget, web simulator) and its test headers. What each app does with it is described on its own page: [PlayGuard](https://guard.boreale.dev/?utm_source=github&utm_medium=readme) and [Pulka](https://github.com/boreale-labs/Pulka).

## Contributing

[![ci](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml/badge.svg)](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml)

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
