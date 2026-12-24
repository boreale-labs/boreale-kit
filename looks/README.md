# The files of a look

What an appearance of the kit needs besides code. They are not in `resources/`, which every app copies whole: an app takes the ones it shows.

## `mosaique`

`font/` holds the look's font and its licence, copied to `font/` in the app's resources:

```cmake
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/mosaique/font ${MERGED_RESOURCES}/font
```

`action/appearance_flow` loads it when the look is chosen. Without it the look still works, in the text's font.

| File | From | Where it is seen | Languages |
|---|---|---|---|
| `inter_semibold.ttf` | [Inter](https://github.com/rsms/inter), SIL Open Font License 1.1, cut down to the Latin and Cyrillic scripts at one weight | The names, the states | The 15; Japanese, Korean and Chinese (simplified and traditional) are read from the console's own fonts, which Aurore puts behind it |

`tools/look_assets.py fonts` makes it again; `tests/tools/test_look_assets.py` checks the letters the catalogs need and the weight.

The landscape behind the main screen is the app's own: it gives its pictures to `view/mosaic_home`, a sky for the night and one for the dawn, and what stands in front.

## `horizon`

`img/` holds the landscape of `view/horizon_scene`, `font/` the look's font and the licences of what it is made of. An app that has made its main screen with `view/horizon_home` copies both, and says it has that screen before it applies the look:

```cmake
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/horizon/img ${MERGED_RESOURCES}/img
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/horizon/font ${MERGED_RESOURCES}/font
```

```cpp
appearance_flow::set_home_looks({ appearance::MOSAIQUE, appearance::HORIZON });   // or HORIZON alone
appearance_flow::apply(false);
```

| File | What |
|---|---|
| `img/horizon/sky_dark.jpg`, `sky_light.jpg` | The night and the dawn of the websites, 1280 x 586, their shore 446 px down a screen of 720: 3 MB of texture, one at a time. The dawn has no sun, as the app draws the light at the present time; the night's green is held back where the large words are, so that they read at 4.5:1 |
| `img/horizon/trees_dark.png`, `trees_light.png` | The far shore's trees alone, cut out, in front of a game's picture: 0.4 MB of texture |
| `img/feasts/<what>_<name>_<dark\|light>.png` | What the landscape wears on a feast, `view/horizon_feast`: the shore, the boat and what it brings, who crosses the sky, the moon, the great tree. The websites' own drawings; 0.6 MB for all, and those of one feast at a time as textures, 0.8 MB at most |
| `font/sora_semibold.ttf` | [Sora](https://github.com/sora-xor/sora-font), cut down to the Latin script at one weight, with the Cyrillic of [Inter](https://github.com/rsms/inter), which Sora has not. Both under the SIL Open Font License 1.1. The other scripts are read from the console's own fonts |

The house at the end of the line is drawn by the kit, not a picture. Without the pictures, or in applet mode where none is loaded, hills are drawn on the same shore. `tools/look_assets.py horizon` and `fonts` make the files again; `tests/tools/test_look_assets.py` checks them.

### The feasts

With *Seasonal decor* on, `view/horizon_feast` puts the feast of the day in the landscape itself, behind every text: at Christmas snow, a town lit under the mountains, the great tree beside the house, a boat, a sleigh in the sky now and then; then the new year, the Epiphany and the rest of the year. `util/feasts` holds the calendar, the websites' own, by the language of the console. A screen has as much of it as it has room for: all of it where the house ends the line, no more than what stands on the shore where the words are over the house, the snow alone where the shore carries figures, something small at its end under a game's picture. In applet mode the snow and the lights stay, without a picture.

To follow the websites when their feasts change: `tools/look_feasts.py <boreale-site>` draws the pictures again, `node tools/feast_days.js <boreale-site> > tests/feasts/days.txt` writes what their calendar answers, and `make test` says where `util/feasts` differs.

## `landscape`

The palette *Landscape* (*Preferences › Palette*): Cadran's screens, in their places, over the landscape of Boréale's websites, at night in the dark theme and at dawn in the light one. A theme folder as any other ([Aurore's `docs/themes.md`](https://github.com/boreale-labs/Aurore/blob/main/docs/themes.md)), without a line of code: an app that takes it copies the folder to its resources and tells the palette list where it is.

```cmake
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/landscape ${MERGED_RESOURCES}/themes/landscape
```

```cpp
h.app_themes_dir = []() { return std::string("@res/themes"); };   // ui::hooks
```

| File | What |
|---|---|
| `theme.theme` | The colours, the inks and the surfaces of both |
| `night.jpg`, `dawn.jpg` | The picture behind the screens, 1280 x 720: 3.5 MB of texture, one at a time |
| `preview-night.jpg`, `preview-dawn.jpg` | Its thumbnails in the palette list |

The pictures are drawn by [boreale-site](https://github.com/boreale-labs/boreale-site)'s `tools/draw_landscape.py`, then their light is bent by `tools/look_assets.py landscape` so that every ink of the theme reads at 4.5:1 on every pixel, whatever scrolls over them, and on the tinted cards that let them through: `tests/tools/test_look_assets.py` measures it. Its name is `kit/prefs/theme_landscape`.
