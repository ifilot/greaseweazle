# Third-party notices

GreaseGUI and this repository's original modifications are licensed under the
GNU General Public License v3 or later. These notices identify upstream and
third-party works which retain their own licenses.

## Original Greaseweazle project

Greaseweazle was created by **Keir Fraser**. The native device-protocol and
disk-format code in GreaseGUI was developed with reference to the original
Greaseweazle host-tool sources by Keir Fraser and contributors. The official
host tools and firmware are free and unencumbered software released into the
public domain under the Unlicense. No upstream executable or Python runtime is
packaged. A verbatim copy of the upstream notice is distributed as
`GREASEWEAZLE-UNLICENSE.txt`.

Source: <https://github.com/keirf/greaseweazle>

Firmware: <https://github.com/keirf/greaseweazle-firmware>

License: <https://github.com/keirf/greaseweazle/blob/master/COPYING>

The official Greaseweazle design-files page credits **George R. Mezzomo** for
hardware layouts and collaboration on schematic design for multiple board
revisions, and states that those designs may be freely reproduced.

Design files and credit: <https://github.com/keirf/greaseweazle/wiki/Design-Files>

This repository is an independent derivative and is not maintained, sponsored,
or endorsed by Keir Fraser or the official Greaseweazle project.

## Adwaita icon theme

The symbolic icons in `assets/icons` come from the Adwaita icon theme by the
GNOME Project. They are used under GNU LGPL v3; upstream also offers them under
CC BY-SA 3.0. The upstream notice is included at
`assets/licenses/ADWAITA-COPYING.txt`.

Source: <https://gitlab.gnome.org/GNOME/adwaita-icon-theme>

## Qt

Qt is copyright The Qt Company Ltd. and other contributors. Deployment must
comply with the license under which Qt is obtained (commonly LGPL v3 for the
open-source dynamic libraries). The packaging workflow uses dynamically linked
Qt libraries and preserves them as separate files.

Source and licensing information: <https://www.qt.io/licensing/open-source-lgpl-obligations>

## MSYS2/MinGW runtime libraries

The Windows packages include the compiler runtime and non-system libraries
required by the MSYS2/MinGW Qt build. Their exact package names and versions,
together with the license files supplied by those MSYS2 packages, are included
under `licenses/msys2-runtime`. These libraries retain their respective
upstream licenses; in particular, the GCC runtime libraries are distributed
under GPLv3 with the GCC Runtime Library Exception.

Source packages and build recipes: <https://packages.msys2.org/>

## zlib

GreaseGUI uses zlib to decompress the official firmware release ZIP and to
validate its ZIP and DfuSe checksums. zlib is distributed under the zlib
license and is deployed as a separate runtime library where required.

Source and license: <https://zlib.net/>
