# Contributing to boreale-kit

Thanks for helping! For what the kit is, see the [README](README.md). Everyone taking part follows the [code of conduct](CODE_OF_CONDUCT.md).

## In short

```sh
git clone --recursive https://github.com/boreale-labs/boreale-kit && cd boreale-kit
make test    # the host tests, gcc or clang, with the sanitizers: no devkitPro
make check   # the tests, then the layer rules, the string catalogs and the shared tools
```

Then a pull request with a conventional title and a scope (`fix(update): …`, `feat(festive): …`), squash-merged; the [template](.github/pull_request_template.md) has the checklist.

## Where things are

| Folder | What it holds |
|---|---|
| `source/{util,core,sim,action,activity,view,ui}` | The kit, in layers: a layer only includes the ones below it (`tools/check_sources.py`). The app is seen only through `app_id.h`, `kit_app.hpp`, `kit_settings.hpp`, the `sim_*_set_*` hooks and `ui::app_hooks`. |
| `resources/i18n/<lang>/kit.json` | The kit's texts, in 15 languages (`tools/check_resources.py` checks the keys, the languages, the arguments, and that no text is left in English). |
| `looks/<look>/` | The fonts and pictures of an appearance, which an app copies into its resources ([how](looks/README.md)). |
| `tests/<suite>/` | The host tests, one suite per folder; `tests/stub/` holds the app stand-ins. |
| `tools/` | The kit's checks, and the tools the apps share ([their list](tools/README.md)), tested in `tests/tools/`. The apps' host tests also use `tests/*.h` and `tests/*.hpp`. |
| `source/lantern_kit` | What talks to a [Lantern](https://lantern.boreale.dev) server: signing in, the servers and accesses kept, an app's encrypted backups. Each file compiles to nothing in an app without the Lantern SDK on its include path. |
| `library/aurore`, `library/boreale-link`, `library/lantern-sdk` | Submodules: the interface, the remote link and the Lantern client. |

## Pull requests and releases

- Conventional title with a scope, squash merge: release-please writes the changelog from it.
- A change that adds or changes text adds the key in all 15 languages, translated: a text left in English fails the check, unless the language really says it that way (`tools/same_as_english.json`).
- A change to a file or message format keeps its `schema` rule: a field added is kept, a field that changes meaning raises the number, and a reader skips what it does not know. The formats' rules: [docs/formats.md](docs/formats.md).
- On `main` a submodule may point at a commit of its own `main`; a release pull request (`chore(main): release X.Y.Z`) needs `library/aurore`, `library/boreale-link` and `library/lantern-sdk` on a release tag. The `release-ready` label on that pull request asks for the check (`release-gate`).
