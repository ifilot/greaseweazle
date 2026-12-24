<!--
SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
SPDX-License-Identifier: CC-BY-SA-4.0
-->

# Handleiding: Greaseweazle-EZ

Dutch user manual for the Greaseweazle-EZ board, its enclosure (revision 3) and GreaseGUI, written in LaTeX. It uses the same A4 two-column layout and monochrome line drawings as the manual of the PICO Flasher in `pico-sst39sf0x0-programmer`.

## Building the PDF

You need TeX Live with LuaLaTeX and `latexmk`. The Noto Sans fonts ship with TeX Live.

```sh
make            # or: latexmk
```

The PDF is written to `build/handleiding.pdf`. The `build/` folder is not tracked by git.

## Layout

| Path | Contents |
| --- | --- |
| `handleiding.tex` | Main document; `\versie` is the manual version, `\gui` and `\printplaat` the versions it describes |
| `hoofdstukken/` | One file per chapter |
| `stijl/handleiding.sty` | House style, plus the drawings of the J4 pins, the PC cable and the write protection |
| `img/renders/` | Blender line drawings and their callout anchors (`*-anchors.tex`), generated |
| `img/scherm-*.png` | Greyscale copies of the screenshots, generated |
| `render/` | Scripts that produce `img/`, and the colour screenshots in `render/schermen/` |

## Regenerating the drawings

```sh
make tekeningen                      # all views
python3 render/render.py voorkant    # a single view
```

`render/render.py` draws the case, board, screws and nuts from `../enclosure/rev3/assembled.blend`. The floppy drive and the laptop come from `render/props.py` and are pictograms. Set `BLENDER` to override the program; the default is the newest Windows installation, else `blender` on the `PATH`.

The callout text is set in LaTeX and points to the generated anchors, so a re-render does not move a label away from its part.

## Replacing the screenshots

```sh
render/schermen/bron/maak-schermen.sh    # colour screenshots (Qt 6, CMake)
make schermen                            # greyscale copies for the manual
```

The first script builds the GreaseGUI windows from `../gui/src` and operates them without a display. No device is involved: `render/schermen/bron/emulatie.cpp` stands in for the device layer and reports a flawless 1.44 MB disk on `COM4`. If its messages change in `../gui/src/nativerunner.cpp`, change them there too. After a change to the layout of the window, check the callout coordinates at the top of `hoofdstukken/06-gebruik.tex`.

After a new release, also update `\gui` in `handleiding.tex` and the quoted screen messages (`\scherm{...}`), mainly in `hoofdstukken/09-problemen.tex`.
