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
