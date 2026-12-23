# The files of a look

What an appearance of the kit needs besides code: fonts and pictures. They are not in `resources/`, which every app copies whole: an app takes the ones it shows.

## `mosaique`

| Folder | What | Copied to (in the app's resources) |
|---|---|---|
| `font/` | The look's three fonts, with their licences | `font/` |
| `mint/` | The pictures of the tiles in the look's own accent (PlayGuard) | `img/mosaic/` |
| `ice/` | Pictures in the ice blue `#4db8ff` (Pulka) | `img/mosaic/` |

```cmake
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/mosaique/font ${MERGED_RESOURCES}/font
COMMAND ${CMAKE_COMMAND} -E copy_directory ${BOREALE_KIT}/../looks/mosaique/mint ${MERGED_RESOURCES}/img/mosaic
```

`action/appearance_flow` loads the fonts when the look is chosen, and `view/mosaic_home` the pictures while the main screen is there. Without the files the look still works: the figures in Cadran's display face, the tiles without a picture.

**Fonts**, all under the SIL Open Font License 1.1, cut down to the Latin and Cyrillic scripts at one weight:

| File | From | Where it is seen | Languages |
|---|---|---|---|
| `jersey10_latin.ttf` | [Jersey 10](https://github.com/scfried/soft-type-jersey) | The large figures, the app's name | Latin only: in Russian, Japanese, Korean and Chinese the figures are its own, the words after them in the display or the text font |
| `jetbrains_mono_medium.ttf` | [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | The small captions | The 15, but the four below |
| `inter_semibold.ttf` | [Inter](https://github.com/rsms/inter) | The names, the states | The 15, but the four below |

Japanese, Korean and Chinese (simplified and traditional) are read from the console's own fonts, which Aurore puts behind each of the three.

**Pictures**: modelled and rendered for these apps, under the kit's licence. Each is as high as a docked console draws it, with a palette of 256 colours.

`tools/look_assets.py` makes all of them again; `tests/tools/test_look_assets.py` checks the letters the catalogs need, the sizes and the weight.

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
