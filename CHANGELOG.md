# Changelog

## [0.8.0](https://github.com/boreale-labs/boreale-kit/compare/v0.7.0...v0.8.0) (2026-12-19)


### 🚀 Features

* **core:** detect the system platform (Atmosphère, kaiHEN) and the Switch 2 ([#108](https://github.com/boreale-labs/boreale-kit/issues/108)) ([48a9b6c](https://github.com/boreale-labs/boreale-kit/commit/48a9b6c0c27cb61bf3a0134f933f3c5a9a888a36))
* **log:** write what the journal costs as its last Debug line ([#103](https://github.com/boreale-labs/boreale-kit/issues/103)) ([900c219](https://github.com/boreale-labs/boreale-kit/commit/900c219e83e3c8a6691f684797bdbcc30f65fc68))
* **perf:** let the desktop smokes turn the freeze watch on ([#104](https://github.com/boreale-labs/boreale-kit/issues/104)) ([b5cca82](https://github.com/boreale-labs/boreale-kit/commit/b5cca82c465042dbc938c2351f072cbbf6a11653))
* **perf:** tell counted freezes from loading ones, expose a summary ([#101](https://github.com/boreale-labs/boreale-kit/issues/101)) ([085fa07](https://github.com/boreale-labs/boreale-kit/commit/085fa0735d2774b157a7be160fdead1d7baa18fc))


### 🐞 Bug Fixes

* **core:** read NACP titles tolerantly ([#109](https://github.com/boreale-labs/boreale-kit/issues/109)) ([ea44c76](https://github.com/boreale-labs/boreale-kit/commit/ea44c761acce6467cc6d6d793e15cfce9adec0f3))
* **security:** resolve CodeQL alerts ([#110](https://github.com/boreale-labs/boreale-kit/issues/110)) ([6dce9d2](https://github.com/boreale-labs/boreale-kit/commit/6dce9d2057867a8e82703075be68477f28d78876))


### ✨ Polish

* **festive:** draw the garland's lights from three bitmaps ([#105](https://github.com/boreale-labs/boreale-kit/issues/105)) ([bf55386](https://github.com/boreale-labs/boreale-kit/commit/bf55386fb951370a2fc5890a046a5967be93ad78))
* **festive:** paint the firs', tree's and lamps' lights from bitmaps ([#106](https://github.com/boreale-labs/boreale-kit/issues/106)) ([83ac74a](https://github.com/boreale-labs/boreale-kit/commit/83ac74a37f982eba0fb3989605f7c21514a2470b))

## [0.7.0](https://github.com/boreale-labs/boreale-kit/compare/v0.6.0...v0.7.0) (2026-12-15)


### 🚀 Features

* **about:** show RC #n on the version line of a release PR build ([#72](https://github.com/boreale-labs/boreale-kit/issues/72)) ([a3d0c99](https://github.com/boreale-labs/boreale-kit/commit/a3d0c99c9a30011429fabf18fb2fc7b3266a00bc))
* **clock:** share the time server picker and the agent's copy of it ([#87](https://github.com/boreale-labs/boreale-kit/issues/87)) ([92d6a62](https://github.com/boreale-labs/boreale-kit/commit/92d6a62efbe6c42c004b4841be0afceaee01b8b8))
* **dev:** add the Build reading to dev_rows ([#74](https://github.com/boreale-labs/boreale-kit/issues/74)) ([a154a39](https://github.com/boreale-labs/boreale-kit/commit/a154a398d5e4e9461b8e5db320b7fafb3094e067))
* **diagnostics:** add a caches section to the report ([#60](https://github.com/boreale-labs/boreale-kit/issues/60)) ([ec974a6](https://github.com/boreale-labs/boreale-kit/commit/ec974a6eee51a42e39316331c621cd32c5e422e9))
* **festive:** a winter village along the bottom edge ([#51](https://github.com/boreale-labs/boreale-kit/issues/51)) ([484d614](https://github.com/boreale-labs/boreale-kit/commit/484d6146146facdd6772b23cfe32db8fa0797018))
* **festive:** fade the bottom frieze in from its top ([#53](https://github.com/boreale-labs/boreale-kit/issues/53)) ([95aba37](https://github.com/boreale-labs/boreale-kit/commit/95aba379333d9f3b9e5345b3fa74b23c94794141))
* **festive:** the seasonal decor switch in the quick settings ([#52](https://github.com/boreale-labs/boreale-kit/issues/52)) ([f0c3aa9](https://github.com/boreale-labs/boreale-kit/commit/f0c3aa9fec88a478eef994737f051ffa5515e052))
* **festive:** the village under the screens, clear of the hints ([#55](https://github.com/boreale-labs/boreale-kit/issues/55)) ([58bc231](https://github.com/boreale-labs/boreale-kit/commit/58bc23183cff5d12356e526a62e1ff1d0715f4f9))
* **frame-stats:** count frames drawn and skipped without cutting redraw on demand ([#78](https://github.com/boreale-labs/boreale-kit/issues/78)) ([565486e](https://github.com/boreale-labs/boreale-kit/commit/565486e691d28a899c8299a0590877bc282062a8))
* **http:** conditional requests with ETag ([#62](https://github.com/boreale-labs/boreale-kit/issues/62)) ([06ade37](https://github.com/boreale-labs/boreale-kit/commit/06ade37b35386689601f26222176739c108e3952))
* **journal:** shared terminal journal screen and logs settings ([#61](https://github.com/boreale-labs/boreale-kit/issues/61)) ([3c8a733](https://github.com/boreale-labs/boreale-kit/commit/3c8a733c9158588921db0bd15c4d91dd248ee149))
* **log:** add levels, common line format and rotation to the session journal ([#58](https://github.com/boreale-labs/boreale-kit/issues/58)) ([8d1a23a](https://github.com/boreale-labs/boreale-kit/commit/8d1a23a5a470bfff1908e54f1e682986abe5d57f))
* **log:** feed the journal through Aurore's Logger sink ([#70](https://github.com/boreale-labs/boreale-kit/issues/70)) ([9d99a44](https://github.com/boreale-labs/boreale-kit/commit/9d99a447e92542f0020449f59344829ae833d10c))
* **log:** five journal levels and detailed Debug and Verbose lines ([#59](https://github.com/boreale-labs/boreale-kit/issues/59)) ([6305d18](https://github.com/boreale-labs/boreale-kit/commit/6305d1827249861fbc4964b273c0844db5694b2e))
* **log:** share the whole journal file, filtered or not ([#85](https://github.com/boreale-labs/boreale-kit/issues/85)) ([c91e90f](https://github.com/boreale-labs/boreale-kit/commit/c91e90f2fab45dc0414e34911d14ca8bb7871282))
* **log:** time the Journal screen opening and bump Aurore and boreale-link ([#86](https://github.com/boreale-labs/boreale-kit/issues/86)) ([8b379fe](https://github.com/boreale-labs/boreale-kit/commit/8b379fe7d7880f05b65ff2ad5d30b2579d43c9dc))
* **perf:** build the diagnostic report off the UI thread and time its steps ([#81](https://github.com/boreale-labs/boreale-kit/issues/81)) ([7937e7c](https://github.com/boreale-labs/boreale-kit/commit/7937e7c9aa2228337ca2d1290655e4b56a30648f))
* **perf:** count UI thread freezes in the diagnostic report ([#80](https://github.com/boreale-labs/boreale-kit/issues/80)) ([fa12888](https://github.com/boreale-labs/boreale-kit/commit/fa1288860793df77c908af53945321d0796f56dd))
* **perf:** profile nested scopes, stalls and freezes in developer mode ([#57](https://github.com/boreale-labs/boreale-kit/issues/57)) ([d2e012a](https://github.com/boreale-labs/boreale-kit/commit/d2e012a7010661c750e34f80d793cfb3f7bbe35f))
* **restore:** partial restore screen shared by the apps ([#90](https://github.com/boreale-labs/boreale-kit/issues/90)) ([eab1206](https://github.com/boreale-labs/boreale-kit/commit/eab12060ed7ca6773301fe832daaa4f67959ff4f))
* **ui:** show a chevron on lines that open a screen ([#54](https://github.com/boreale-labs/boreale-kit/issues/54)) ([42f1cb5](https://github.com/boreale-labs/boreale-kit/commit/42f1cb54899d74a697a777cac226300c8fbc464f))
* **view:** shared About parts and the developer-mode presses ([#65](https://github.com/boreale-labs/boreale-kit/issues/65)) ([6361b80](https://github.com/boreale-labs/boreale-kit/commit/6361b80b50bbc432858402c21c098eb383e3a128))
* **view:** shared general preferences rows ([#66](https://github.com/boreale-labs/boreale-kit/issues/66)) ([22fc20f](https://github.com/boreale-labs/boreale-kit/commit/22fc20fb810fc0a724bd6bb5015d92b97edef76f))
* **view:** shared help and developer rows ([#64](https://github.com/boreale-labs/boreale-kit/issues/64)) ([2696687](https://github.com/boreale-labs/boreale-kit/commit/2696687ae0a0538dac34ad46326042a74280ae05))
* **view:** shared updates rows for About ([#63](https://github.com/boreale-labs/boreale-kit/issues/63)) ([dc7023c](https://github.com/boreale-labs/boreale-kit/commit/dc7023c3f911a3cffea023b1e118e4fccf75d998))


### 🐞 Bug Fixes

* **activity:** drop the journal unused remembered source ([#68](https://github.com/boreale-labs/boreale-kit/issues/68)) ([84a9755](https://github.com/boreale-labs/boreale-kit/commit/84a97559e79a1e1a88179e41ca8fc0922979d232))
* **dev-builds:** list the build of every open pull request ([#97](https://github.com/boreale-labs/boreale-kit/issues/97)) ([dd30195](https://github.com/boreale-labs/boreale-kit/commit/dd301958b1daffce26c990c51c7f936593aae389))
* **diagnostic:** rename the report loop variable that shadows a parameter ([#83](https://github.com/boreale-labs/boreale-kit/issues/83)) ([69f6f4d](https://github.com/boreale-labs/boreale-kit/commit/69f6f4dc263b83cace7dfa249f83aa307322214d))
* **log:** open the journal on every level so Debug and Verbose lines are exported ([#84](https://github.com/boreale-labs/boreale-kit/issues/84)) ([3c70926](https://github.com/boreale-labs/boreale-kit/commit/3c70926b79470880cd4b9af65a310ff7c4ba3198))
* **log:** route multi-word prefixes in the journal sink ([#71](https://github.com/boreale-labs/boreale-kit/issues/71)) ([51de0a7](https://github.com/boreale-labs/boreale-kit/commit/51de0a75bd38c361f8ad7cad26de22aa1e35b5b8))
* **restore:** stop the partial restore lambda shadowing plan ([#91](https://github.com/boreale-labs/boreale-kit/issues/91)) ([d481bb6](https://github.com/boreale-labs/boreale-kit/commit/d481bb601563400755e11a110b11d0420e78cb93))
* **ui:** stop the journal flush from tracing itself ([#69](https://github.com/boreale-labs/boreale-kit/issues/69)) ([cf0e842](https://github.com/boreale-labs/boreale-kit/commit/cf0e8426edd4a32ee1d1d2102c851af32e7d2902))
* **view:** journal list crash on reload ([#67](https://github.com/boreale-labs/boreale-kit/issues/67)) ([0f646cf](https://github.com/boreale-labs/boreale-kit/commit/0f646cf15fcaf7e55b76e69e7eb6a3210aa9b765))


### ✨ Polish

* :Timed and perf::record do nothing until the app turns them on, which frame_stats_flow::apply() does from developer mode: no clock read, lock or entry outside it. The diagnostic report says so instead of listing no timings. ([05d7e75](https://github.com/boreale-labs/boreale-kit/commit/05d7e754d359a267b4ced92855dfc933c26549c2))
* **dev-builds:** list the development builds faster ([#79](https://github.com/boreale-labs/boreale-kit/issues/79)) ([d646615](https://github.com/boreale-labs/boreale-kit/commit/d64661565d79c9750939a6ca00e219f4fa96a256))
* **diagnostics:** time the screens only in developer mode ([#56](https://github.com/boreale-labs/boreale-kit/issues/56)) ([05d7e75](https://github.com/boreale-labs/boreale-kit/commit/05d7e754d359a267b4ced92855dfc933c26549c2))
* **festive:** paint the Christmas frieze once into a bitmap and move the lights less ([#82](https://github.com/boreale-labs/boreale-kit/issues/82)) ([0c42d12](https://github.com/boreale-labs/boreale-kit/commit/0c42d12fa5dcdfdf589c0b90437d4a7be0f8d8de))


### 🧰 Other

* **deps:** bump library/aurore from 77328a4 to 3bfef65 ([#95](https://github.com/boreale-labs/boreale-kit/issues/95)) ([eb222ec](https://github.com/boreale-labs/boreale-kit/commit/eb222ecbcd7202ed0c8724d3fac79a42b770b1c9))
* **deps:** bump library/boreale-link from ac2c914 to 1ef51f9 ([#96](https://github.com/boreale-labs/boreale-kit/issues/96)) ([a15721a](https://github.com/boreale-labs/boreale-kit/commit/a15721aff8abe2c5b0770cbc2fc64a67d3e94842))
* **deps:** check submodule pins daily ([#73](https://github.com/boreale-labs/boreale-kit/issues/73)) ([8c1bfee](https://github.com/boreale-labs/boreale-kit/commit/8c1bfeeaa5ea1784c2bb3821cdc2370acde4d690))
* **deps:** pin Aurore v1.4.0 and boreale-link v0.3.0 ([#100](https://github.com/boreale-labs/boreale-kit/issues/100)) ([b751d23](https://github.com/boreale-labs/boreale-kit/commit/b751d23cd06c2c874eba1233f312b9492e1f5c34))
* **repo:** point repository references to boreale-labs ([#89](https://github.com/boreale-labs/boreale-kit/issues/89)) ([2e67d8c](https://github.com/boreale-labs/boreale-kit/commit/2e67d8c1e76eeaafd1e35d78df02634cad389d66))


### 📚 Documentation

* **readme:** align the README on the shared template ([#88](https://github.com/boreale-labs/boreale-kit/issues/88)) ([fd06427](https://github.com/boreale-labs/boreale-kit/commit/fd064276984fae3d656bcdf87461ec36bed1efaf))

## 0.6.0 (2026-12-01)

### 🚀 Features

* **diagnostics:** attach the newest crash file to the report (boreale-kit#42)
* **settings:** default visual effects to full (boreale-kit#43)
* **festive:** snow and a sleigh over the firs (boreale-kit#44)
* **festive:** more flights and falling gifts on 24 and 25 December (boreale-kit#45)
* **festive:** snow on the firs and twinkling stars on dark screens (boreale-kit#46)
* **festive:** a Seasonal decor setting (boreale-kit#47)
* **festive:** Halloween and Lunar New Year decor (boreale-kit#48)

### 🐞 Bug Fixes

* **ui:** show the app name in the What's new title (boreale-kit#41)

## 0.5.0 (2026-11-30)

### 🚀 Features

* **sysmodule:** install, update with a rollback and remove an app's sysmodules (boreale-kit#21)
* **sysmodule:** the update flow of a resident sysmodule, with a rollback (boreale-kit#22)
* **bell:** the registry file carries the app's publish setting (boreale-kit#23)
* **sysmodule:** the console's process control for a sysmodule, with its simulator (boreale-kit#24)
* **agent:** the shared agent's screen and flow, for any Boréale app that carries it (boreale-kit#25)
* **link:** the broker settings screen, for any Boréale app (boreale-kit#26)
* **agent:** the agent flow takes an app's own way to make it leave and to see it answer (boreale-kit#27)
* **agent:** take the agent from boreale-link's latest release (boreale-kit#29)
* **ui:** Christmas garland and firs drawn over the screens (boreale-kit#38)

### 🐞 Bug Fixes

* **agent:** the no-answer text is a reason, not a sentence (boreale-kit#28)
* **link:** turn TLS on when the broker port is set to 8883 (boreale-kit#30)

### 🧰 Other

* **github:** new pull request template layout (boreale-kit#31)
* **aurore:** bump submodule to v1.2.0 (boreale-kit#32)
* **deps:** bump aurore to v1.2.1 and rename make_help_tab to make_dev_tab (boreale-kit#36)
* **deps:** point submodules at boreale-link v0.1.0 and Aurore v1.3.0 (boreale-kit#39)

## 0.4.0 (2026-11-13)

### 🚀 Features

* **action:** the registry of the Boréale apps, the shared bell and the shared look, which the apps had twice (boreale-kit#12)
* **update:** keep the app's entry in sphaira's GitHub menu (boreale-kit#14)
* **http:** ask for compressed answers when they are kept in memory: several times fewer bytes for a JSON, files and ranges left as they are (boreale-kit#19)

### 🐞 Bug Fixes

* **crypto:** one OK button and translated texts for the encryption screens (boreale-kit#13)

### 🔧 Build

* **ci:** fail when `library/aurore` points at a commit that is no release tag (boreale-kit#15)

## 0.3.0 (2026-11-06)

### 🚀 Features

* **kit:** the screens and flows PlayShelf and PlayGuard had twice, now shared: `ui/`, `view/`, `activity/` and `action/` (update, rollback, cleanup, crypto, dev builds, support, upload, diagnostic, changelog, what's new, funding, release notes, error hints), with `ui::app_hooks` and `rollback_flow::hooks()` for what differs per app (boreale-kit#10)
* **kit:** `kit_text.hpp` and `kit_settings.hpp`, the string helper and the `Settings` base struct, plus the kit string catalogs in 15 languages, overridable per app under `<app id>/kit/<key>` (boreale-kit#10)

### 🔧 Build

* **ci:** `tools/check_resources.py` checks the catalogs and runs in CI (boreale-kit#10)

## 0.2.0 (2026-11-06)

### 🚀 Features

* **sim:** let an app give the simulated user clock, `sim_local_time_set_now()` (boreale-kit#8)

## 0.1.0 (2026-11-06)

First release: the foundations of the kit.

### 🚀 Features

* **kit:** `util/`, `core/` and `sim/` with their host tests, taken from PlayShelf and PlayGuard (the superset of the two), and `kit_app.hpp`, the contract with the app (boreale-kit#4)

### 🔧 Build

* **ci:** the repository's tests, CI, layer rules and release-please (boreale-kit#3)
