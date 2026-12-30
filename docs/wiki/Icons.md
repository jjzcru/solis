# Icons

Icons come from [Phosphor](https://phosphoricons.com) (MIT licence, copied to `tools/icons/LICENSE-phosphor`): all 1,512, in regular and fill weights. They're drawn as text, with generated LVGL fonts.

```c
lv_obj_t *icon = lv_label_create(parent);
lv_obj_set_style_text_font(icon, &solis_icons_32, 0);   /* sizes: 16, 24, 32, 48 */
lv_label_set_text(icon, SOLIS_ICON_TIMER);              /* or SOLIS_ICON_TIMER_FILL */
```

The name is the icon's name on phosphoricons.com in capitals with `-` as `_`: `hand-tap` is `SOLIS_ICON_HAND_TAP`. An app's launcher icon is `.icon = SOLIS_ICON_…`. Because icons are text, they take the label's colour.

## Only what's used is built

1. **Icons.** On every build, `tools/icons/generate.mjs` scans the `.c` and `.h` files under `ui/`, with comments stripped, for `SOLIS_ICON_…` names. It runs LVGL's `lv_font_conv` to make each size's font with just those glyphs, plus `QUESTION` as a stand-in. The generated `solis_icons.h` declares all 3,024 names, so any icon compiles; only the used ones cost flash. Mentioning an icon in a comment doesn't ship it.
2. **Sizes.** Each size is its own `.c` file. On the Mac, an object nothing references isn't pulled from the static library; on the board, ESP-IDF links with `--gc-sections`. A size no code uses never reaches the binary.

Measured on the board: the 14 icons in use take 17 KB of flash across all four sizes (9 KB of it at 48 px). Glyphs are 4 bits per pixel.

## How it's wired

`tools/icons/icons.cmake`, used by both builds through `ui/CMakeLists.txt`:

- A custom command produces `solis_icons.stamp`, with `solis_icons.h` and the fonts as byproducts, in `<build>/…/ui/icons/`.
- It depends on every file under `ui/` and on a list of those files, which CMake rewrites only when it changes. The list makes adding or **deleting** a file rerun the scan; a deleted input alone wouldn't.
- The generator rewrites a file only when its content changes, so an edit that doesn't change which icons are used recompiles nothing. With nothing to do, it takes about 0.2 s.
- Regular and fill share codepoints in Phosphor, so fill glyphs are remapped to codepoint + `0x100000` (Supplementary Private Use Area-B): one font holds both weights.
- In ESP-IDF, the setup is skipped during the requirements pass (`CMAKE_BUILD_EARLY_EXPANSION`), where custom commands aren't allowed.
- It needs Node.js. The first configure installs the npm packages pinned by `tools/icons/package-lock.json` (Phosphor 2.1.2 and `lv_font_conv` 1.5.3) into `tools/icons/node_modules/`.

To add a size, add it to `SOLIS_ICON_SIZES` in `ui/CMakeLists.txt`; the font is `solis_icons_<size>`.
