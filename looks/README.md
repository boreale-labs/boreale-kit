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

`tools/look_assets.py` makes it again; `tests/tools/test_look_assets.py` checks the letters the catalogs need and the weight.

The landscape behind the main screen is the app's own: it gives its pictures to `view/mosaic_home`, a sky for the night and one for the dawn, and what stands in front.
