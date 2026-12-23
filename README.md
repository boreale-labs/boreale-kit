<div align="center">

<img src=".github/readme/banner.png" alt="boreale-kit" width="100%">

### boreale-kit — The C++23 kit shared by Boréale apps.

**C++23&nbsp;·&nbsp;library&nbsp;·&nbsp;homebrew**

[![ci](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml/badge.svg)](https://github.com/boreale-labs/boreale-kit/actions/workflows/ci.yml)
[![latest release](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fraw.githubusercontent.com%2Fboreale-labs%2Fboreale-kit%2Fmain%2F.release-please-manifest.json&query=%24%5B%27.%27%5D&prefix=v&label=release&color=blue)](https://github.com/boreale-labs/boreale-kit/tags)
[![license: GPLv3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)

[**Using&nbsp;it**](#-using-it) ·
[**Contributing**](CONTRIBUTING.md) ·
[**Changelog**](CHANGELOG.md) ·
[**Boréale**](https://boreale.dev/?utm_source=github&utm_medium=readme)

</div>

---

boreale-kit is the library the [Boréale](https://boreale.dev/?utm_source=github&utm_medium=readme) apps ([PlayGuard](https://github.com/boreale-labs/PlayGuard), [Pulka](https://github.com/boreale-labs/Pulka)) share, so a screen or a flow that two of them have is written once. It sits on top of [Aurore](https://github.com/boreale-labs/Aurore) (the interface) and [boreale-link](https://github.com/boreale-labs/boreale-link) (the remote link), and knows nothing of any app in particular: the app tells it who it is, what its settings are and which screens to hook.

> [!NOTE]
> A library for the Boréale apps, not an app: it is not meant to be installed on a console by itself. Each app pins it as a submodule.

## ✨ Features

- 🌐 **Updates**: the update check and the install of a new release, with a rollback. Once a day, whichever app asks first also looks up the newest release of every other Boréale app installed (`updates_for_all`), so each app's bell can show it without the network.
- 🧪 **Development builds**: install another build of an app, from its own CI.
- 🧱 **Component updates**: the shared agent, the console probe and an app's own module that acts at boot are listed, downloaded and checked by the same code as the app, from a release (no account), from `main` or from a pull request (developer mode, signed in to GitHub, never a fork). Each one is a sheet (`util/component`): repository, workflow, artifact, manifest, place on the SD card and contract with the app. The size and the SHA-256 are checked for the download and for the file in it, and the manifest must name the right component, console, commit and contract; a build that fails any of these leaves the copy already there untouched. A module that runs at boot has its test builds closed until the app opens them, and asks for a warning first.
- 🧰 **The Components screens**: one list and one page per component (`component_flow`): what is installed and what is available, whether it works with this app, what is new, going back to the version kept, and, in developer mode, a build of `main` or of a pull request. For the agent, the page also reads which releases go together (`util/compat`, boreale-link's [`compat.json`](https://github.com/boreale-labs/boreale-link/blob/main/docs/compatibility.md)): it lists them, offers the newest one this app can use when the latest is not one, and says which version of the app to install first. Without that document nothing more is claimed, and the agent in place stays. An app with a session of its own with the agent gives that protocol in `agent_manage_flow::hooks().ipc`. Up to date, update, restart needed, not compatible, not installed and test build each say what to do next; an agent that does not answer within 10 s is replaced by the version before it, and the page says so. The app gives its list with `component_flow::set()` and its gate (a PIN) with `Entry::allowed`; the daily check only speaks of an update nobody turned down.
- 📜 **Logs**: one journal for the app and its agent, five levels, rotated files, a viewer screen.
- 🩺 **Diagnostics**: the report an app attaches to an issue, with the newest crash file, and its QR code and upload.
- 🕶️ **Nothing that names you in what leaves the console**: a report and its files, a shared or exported journal and the QR codes go through one filter (`util/outgoing`), which puts a mark (`<serial>`, `<id>`, `<broker>`, `<lan-ip>`…) in the place of a serial number, a console or account id, the broker's address, a network address or a secret. An app adds its own values and rules with `outgoing::add_words()` and `outgoing::add_rule()`.
- 🔑 **Signing in**: one screen for any server, as on a web site: a QR code to approve on a phone or an invitation's code, never a password on the console. The GitHub sign-in uses it.
- 🏠 **A server's screens**: who provides it (its logo, name, address, software and key), the person's account there (devices, recent activity, sign-out) and their messages with the people who run it. The app fills plain structures (`util/server_space.hpp`); nothing of its protocol is in the kit, and what a server sends is cleaned, bounded and never read as mark-up.
- 💬 **A server's rich messages**: headings, lists and words in bold, an image, up to three buttons (a game's page, a screen of the app, an answer, a link shown as a QR code). `message_flow` shows them as the app opens or as they come: a full-screen poster, a banner on the main screen, a toast, one summary a day, and nothing over a game. Its user has the last word, server by server (`MessageSettingsActivity`), in settings all the Boréale apps share on the SD card (`config/boreale/messages.json`). The app says what a message may do (`message_view::Host`); a part it does not take, or that is not known, is left out and the whole text stays. The sizes are those of the preview the server's administrators have. With the Lantern SDK, `lantern_kit/message_parts` reads them.
- 🔐 **Encrypted backups of an app**: what an app holds, sent to the person's own [Lantern](https://lantern.boreale.dev/?utm_source=github&utm_medium=readme) server, encrypted on the console before it leaves (`app_backup_flow`, given what the app puts in one and how it puts it back). The key is written down as a recovery phrase of 14 groups, then asked for in part to check it was; it is shared by the Boréale apps of the console and sealed for that console, so a new one needs the phrase and the server can open nothing. The screen lists the backups of every console, restores or erases one, and stops it all. Nothing is offered unless the server has the feature and its owner opened it to the account; a console signed in before that is told to sign in again, and why. After the first yes, one backup a day at most, and only when something changed (`send_if_due()`).
- 🤝 **What is shared with a server**: one question for everything a Lantern server asks to know of the console and of its player (the system, the games, the homebrew, the time played by week; who sees it, the statistics, the messages, the rankings, the downloads, a history; which messages were seen), only what that server offers and that app can read (`sharing_flow`). Three answers of the same weight: turn it all on, choose line by line with nothing on beforehand, or no thanks. Nothing leaves before a yes, not even a no, which is not asked again; a longer history or rankings that need fewer accounts are asked again, alone. The setting stops one thing or all of it as easily, server away or not, and has it erased. Signing out forgets it all.
- 📡 **A Lantern server**: signing in by QR code or invitation (`lantern_sign_in_flow`; signing in again withdraws the access it replaces), signing out told to the server, the servers and accesses kept on the SD card (the secrets sealed), the address used at home or away, the server found again on the network when its address changed (`source/lantern_kit`), a new one looked for on the network or its address typed (`lantern_find_flow`). For an app that links the Lantern SDK; the others compile none of it.
- 🧩 **Sysmodules**: install, update with a rollback, and remove an app's sysmodules. Two copies are compared by version, never by checksum, and only when their numbers come from the same place (`source=` in the module's `version.txt`: boreale-link's releases, or the app that built it), so two apps do not swap the shared agent back and forth; a build of `main` (`channel=`) comes after the release it names and before the next one, and after another build of `main` only when both say their date (`date=`, the commit's, in UTC) and its is later, so a newer agent is never swapped for an older one; a build of a pull request is never replaced unasked; the build the user went back from, or that did not start, is not proposed again unasked (`left=`); the version an update replaced stays beside the module (`exefs.nsp.previous`) until the module is removed.
- 🌙 **Keep awake**: the console does not fall asleep in the middle of a long job (a download, an install, a sysmodule update) and, on request, as long as the app runs (Preferences, off by default); the app keeps drawing when a TV's backlight is off.
- 🔒 **Critical section**: while a restore, a build swap, a rollback or a sysmodule update writes to the SD card, the HOME button is blocked and a close request is held back until the end (`critical_section_flow::install()` wires it to Aurore); a console that refuses the block still gets the held-back exit.
- ♻️ **Partial restore**: the screen of a backup's items, each with what it would change, and the choice of which to write back (the app lists the items and writes them).
- 🏷️ **An app that changes its name**: `app_rename::run()` takes over what it kept under the earlier one. Its files go from the earlier data folder to the new one, by a closed list and, where the app says how, by what they contain, so another program that uses the same folder keeps its own; its secrets are sealed again under the new name. A power cut goes on at the next start, a file already in place is never written over, and a full card loses nothing: the app keeps to the earlier folder until there is room.
- 💡 **Controller light**: the HOME light of a right Joy-Con or a Pro Controller as a status (work, done, error, restart needed), bounded and renewed so it never stays stuck; a setting in Preferences, off by default until tested on a console.
- 🎨 **Appearance**: Preferences › Appearance picks the Aurore profile the app wears: its own look (Boréale, the default), a landscape (Mosaic, once the app's Aurore has that profile) or the system's (the Switch, Windows, macOS, GNOME…). Only the profiles Aurore has are offered, and the screens are built again at once. The app calls `appearance_flow::apply(false)` before `Application::init()`; it needs an Aurore whose default profile is `boreale`.
- 🏔️ **A main screen over a landscape** (`view/mosaic_home`), for the Mosaic appearance: the app's name, a state and the date, a stage in the middle that opens on the landscape with an arc, a large figure and what A does, panes of glass around it, each with a state, a line of shortcuts, and what the app wants under them. The app gives the pictures of its landscape, night and dawn, its tiles, their texts and what they open, and shows it in place of its sidebar when `cadran::mosaic::wanted()`. The pictures are decoded off the UI thread, freed with the screen, and left out in applet mode or when a theme brings its own. The font of the look is in [`looks/`](looks/README.md), which an app copies into its resources.
- 🧩 **The kit's own look settings**: Seasonal decor and Appearance live in Aurore's `ui::Prefs::extra` (`util/look_extra`), a versioned map of texts. The app reads and writes the whole of it with two calls, `look_extra::read()` and `look_extra::write()`, so a new one needs no line in the app; the keys older versions kept in `config.json` are taken over once.
- 🚀 **Start-up**: the loading screen (the app's icon and wordmark, a progress bar over the start-up steps, an optional intro) and the screen shown when the console cannot run the app; the app brings its pictures, its tagline and the result of its probe.
- 🎮 **The console's games**: a game's name in the console's language, its version, its icon and the room it takes (`core/game_control`), and what an app needs to show many icons without slowing down: a JPEG or PNG decoded and reduced to the size it is drawn at, off the UI thread (`util/icon_decode`), and the latest ones kept in memory within a bound (`util/icon_cache`). A picture that claims a huge size is refused before it takes any memory.
- 📤 **Exporting a list**: any list an app shows, saved to the app's `exports/` folder as CSV, JSON, XLSX or PDF (`export_flow::choose()`, given a title, columns and rows by the app; `util/table_export` for the files). The format chosen last is proposed first, the file is encoded and written off the UI thread, and a text that looks like a formula stays text in a spreadsheet. The journal screen exports through it.
- 🔢 **Behind the PIN screen**: the console's PIN screen shows the app's last frame, blurred, over its upper part; the kit draws that frame (`pin_backdrop::show()`, `ui/pin_backdrop`) in the theme's colours with why the PIN is asked, so the screen being protected is not the one seen through.
- 🗂️ **Sidebar**: which tabs the user hid, the tab to start on and the separators left (`sidebar_logic`, given the app's own tabs).
- 🔔 **Notifications**: the bell in the main screen's header, its list and what it remembers. The app says what it knows of its entries in one table (their order, the tab where each is dealt with, the preference that shows it, whether it can be ignored) and sets them as it sees them; the kit counts them on the bell, on the tabs and in the footer, keeps what was read or ignored (counted again after 30 days if wished) in the app's settings, and shares it with the other Boréale homebrews, whose own notices are listed too. What was read stays read in another language when the source says what it is about (`print`: a version). Last in the list, not counted, the messages that went by since the app started can be read again.
- 🛰️ **The agent's flow** and the broker settings screen.
- 🎄 **Screens and flows in common**: About, Preferences, Help, What's new, seasonal decor, optional haptic feedback (a short controller vibration for a confirmation, a task done or an error; off by default).
- 🌍 **15 languages**: the kit's own texts, in `resources/i18n/<lang>/kit.json`.

## 📦 Using it

The kit is a submodule of each app (all in the `boreale-labs` organisation), `library/boreale-kit`, pinned on a release tag (`vX.Y.Z`) for a release, and on a commit of `main` in between. Its `source/` is added to the app's include path and its files to the app's build, with the app's own toolchain and flags (the Switch's, the desktop's). The kit asks the app for its identity and settings through `kit_app.hpp` and `kit_settings.hpp` (which the app implements), for its names through the app's `app_id.h`, and for its screens through `ui/app_hooks.hpp`.

The kit's own texts are in `resources/i18n/<lang>/kit.json`, which the app copies into its resources before its own; the code reads them with `kit_text::str("section/key", args…)`, where `{0}` is the app's name, `{1}` its id and the arguments start at `{2}`. An app that must word one differently gives the key `<app id>/kit/<section>/<key>` in its own catalog.

An app that talks to a Lantern server also links the C++ client of [lantern-sdk](https://github.com/boreale-labs/lantern-sdk) and its transport:

1. `library/lantern-sdk` as a submodule of the app, on the same commit as the kit's, and `add_subdirectory(library/lantern-sdk/cpp)`: `Lantern::lantern` everywhere, with `Lantern::mbedtls` on the Switch and `Lantern::curl` on a desktop. With its headers on the include path, `source/lantern_kit`, `lantern_find_flow`, `lantern_sign_in_flow`, `app_backup_flow`, `server_messages_flow` and `sharing_flow` compile; without them, to nothing.
2. The certificate authorities as `resources/data/ca-bundle.pem` (the console gives none to an app).
3. At the start, before any screen: `lantern_kit::set_up({ .scopes = { … } })`, the rights the app asks for when it signs in. The kit adds the two it needs, `account` and `app_backups`; an access given earlier does not gain them, so its owner signs in again. An app that reads a file over several connections at once also sets `kept_connections`, and takes one per lane (`Platform::lane()`).
4. For its backups, `app_backup_flow::App`: the app's id on every server (never changed afterwards), what a backup holds, how to make one and how to put it back. Show the entry only when `app_backup::shown(app_backup_flow::offer(server))` (or `lantern_kit::offer_of(client)`, for an app already connected), and call `start_daily()` once the first screen is there: a backup that the server refuses goes to the bell, as the entry `server_backup` (`app_backup_flow::NOTICE`) of the app's notice table. `util/backup_pack` makes one file of several.
5. For the messages of its servers, ask for the `messages` right (step 3) and put `message_flow::slot()` at the top of the main screen. `server_messages_flow::start()` is the last start-up step: its `App` says which servers, what a message's button opens (`can`, `press`), the PIN to ask before (`guard`), where to see and stop what is shared (`stop_targeting`, for a message chosen from it) and when nothing may come over the main screen (`may_show`). Call `tick()` every minute and each time the main screen is back on top, `open()` from the menu line that `shown()` allows, and `forget()` after a sign-in or a sign-out. The bell's entries are `messages.<server>` and `messages_again.<server>` in the app's notice table.
6. For what it shares, `sharing_flow::App`: the same id, the sections the app reads (and `Item::SEEN` when it shows the messages, with the `messages` right), how it fills them, whether it has read them yet (`ready`), and a parent's code to ask before a yes. Call `ask_at_start()` once the first screen is up and `ask()` after a sign-in, `send_if_due()` off the UI thread when the app starts, and show the setting (`open()`) when `offer()` is not `NONE`. To disconnect a server, call `lantern_sign_in_flow::leave()`: it has the access withdrawn and what was shared erased there, forgets the yes, and says so when the server could not be told.

```sh
git clone --recursive https://github.com/boreale-labs/boreale-kit && cd boreale-kit
make test    # the host tests, gcc or clang, with the sanitizers
make check   # the tests, the layer rules and the string catalogs
```

## 📖 Documentation

The code is the reference: `source/<layer>/` (util, core, sim, lantern_kit, action, activity, view, ui) with the layer rules in `tools/check_sources.py`, the host tests in `tests/<suite>/`, and the string catalogs checked by `tools/check_resources.py`. The apps also share its [tools](tools/README.md) (visual check, draw budget, web simulator) and its test headers. What each app does with it is described on its own page: [PlayGuard](https://guard.boreale.dev/?utm_source=github&utm_medium=readme) and [Pulka](https://github.com/boreale-labs/Pulka).

## 🤝 Contributing

Changes are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) for the build, the tests and the pull request rules, the [changelog](CHANGELOG.md) for what each release changed, the [code of conduct](CODE_OF_CONDUCT.md), and [SECURITY.md](SECURITY.md) to report a vulnerability.

## 🧭 How it's made

[![Human-led, AI-assisted](https://raw.githubusercontent.com/boreale-labs/boreale/main/branding/badge-ai.svg)](https://boreale.dev/how/?utm_source=github&utm_medium=readme)

boreale-kit is built by [JigSawFr](https://github.com/JigSawFr), a full-stack engineer who has shipped production software for years, with AI coding assistants as part of the toolbox.

- **I decide**: architecture, scope, what ships and what doesn't.
- **AI helps write**: first drafts of code and tests, docs, and the translations.
- **I review everything**: every change is read, tested and signed before it reaches `main`.

Nothing in the kit calls an AI service. More on [boreale.dev](https://boreale.dev/how/?utm_source=github&utm_medium=readme).

## 📜 License and credits

[GPL-3.0](LICENSE). Part of [Boréale](https://boreale.dev/?utm_source=github&utm_medium=readme). The kit is not affiliated with Nintendo.
