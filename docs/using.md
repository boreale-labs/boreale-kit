# Using the kit in an app

Back to the [README](../README.md) · [what the kit does](features.md)

The kit is a submodule of each app (all in the `boreale-labs` organisation), `library/boreale-kit`, pinned on a release tag (`vX.Y.Z`) for a release, and on a commit of `main` in between. Its `source/` is added to the app's include path and its files to the app's build, with the app's own toolchain and flags (the Switch's, the desktop's). The kit asks the app for its identity and settings through `kit_app.hpp` and `kit_settings.hpp` (which the app implements), for its names through the app's `app_id.h`, and for its screens through `ui/app_hooks.hpp`.

The kit's own texts are in `resources/i18n/<lang>/kit.json`, which the app copies into its resources before its own; the code reads them with `kit_text::str("section/key", args…)`, where `{0}` is the app's name, `{1}` its id and the arguments start at `{2}`. An app that must word one differently gives the key `<app id>/kit/<section>/<key>` in its own catalog.

## The developer mode

It is saved once for every Boréale app (`util/developer_mode`), no longer in the app's own settings:

1. At the start, once the settings are read and before the journal's level is set, call `developer_mode::start(own)` with the `dev_mode` the app's `config.json` still holds. When it returns true, drop that key for good; false, keep it for the next start.
2. `app::dev_mode()` answers `developer_mode::on()` (or a mode for this run only), and the app's switch saves with `developer_mode::set()`, which says when it could not.
3. Once it is turned on, say it with `kit_text::str("dev/on_all")`. The kit's own question before turning it off says that every app follows.

The GitHub sign-in needs nothing: `github_auth::token()` hands the app's own token over the first time.

## With a Lantern server

An app that talks to a Lantern server also links the C++ client of [lantern-sdk](https://github.com/boreale-labs/lantern-sdk) and its transport:

1. `library/lantern-sdk` as a submodule of the app, on the same commit as the kit's, and `add_subdirectory(library/lantern-sdk/cpp)`: `Lantern::lantern` everywhere, with `Lantern::mbedtls` on the Switch and `Lantern::curl` on a desktop. With its headers on the include path, `source/lantern_kit`, `lantern_find_flow`, `lantern_sign_in_flow`, `app_backup_flow`, `server_messages_flow` and `sharing_flow` compile; without them, to nothing.
2. The certificate authorities as `resources/data/ca-bundle.pem` (the console gives none to an app).
3. At the start, before any screen: `lantern_kit::set_up({ .scopes = { … } })`, the rights the app asks for when it signs in. The kit adds the two it needs, `account` and `app_backups`; an access given earlier does not gain them, so its owner signs in again. An app that reads a file over several connections at once also sets `kept_connections`, and takes one per lane (`Platform::lane()`).
4. For its backups, `app_backup_flow::App`: the app's id on every server (never changed afterwards), what a backup holds, how to make one and how to put it back. Show the entry only when `app_backup::shown(app_backup_flow::offer(server))` (or `lantern_kit::offer_of(client)`, for an app already connected), and call `start_daily()` once the first screen is there: a backup that the server refuses goes to the bell, as the entry `server_backup` (`app_backup_flow::NOTICE`) of the app's notice table. `util/backup_pack` makes one file of several.
5. For the messages of its servers, ask for the `messages` right (step 3) and put `message_flow::slot()` at the top of the main screen. `server_messages_flow::start()` is the last start-up step: its `App` says which servers, what a message's button opens (`can`, `press`), the PIN to ask before (`guard`), where to see and stop what is shared (`stop_targeting`, for a message chosen from it) and when nothing may come over the main screen (`may_show`). Call `tick()` every minute and each time the main screen is back on top, `open()` from the menu line that `shown()` allows, and `forget()` after a sign-in or a sign-out. The bell's entries are `messages.<server>` and `messages_again.<server>` in the app's notice table.
6. For what it shares, `sharing_flow::App`: the same id, the sections the app reads (and `Item::SEEN` when it shows the messages, with the `messages` right), how it fills them, whether it has read them yet (`ready`), and a parent's code to ask before a yes. An app that measures its downloads adds `Item::TRANSFERS` to what it reads and calls `measured()` with a `lantern::MeasuredDownload` when one ends (only the bytes of that server and of the mirrors it names, never those of another console): the kit keeps it only for a person who agreed, writes the section and shows it. Call `ask_at_start()` once the first screen is up and `ask()` after a sign-in, `send_if_due()` off the UI thread when the app starts, and show the setting (`open()`) when `offer()` is not `NONE`. To disconnect a server, call `lantern_sign_in_flow::leave()`: it has the access withdrawn and what was shared erased there, forgets the yes, and says so when the server could not be told.
7. For a user with several servers, `server_order_flow::line()` in the app's Connections (it hides itself with fewer than two). `lantern_kit::load_servers()` is in the user's order: the first one that has them gives a game's name, picture and description. Pass `{ .elsewhere = true }` once the app's downloads can go on with another server, and ask `lantern_kit::may_help(a, b)` before each use of a second one.
