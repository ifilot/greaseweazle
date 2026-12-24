# GreaseGUI and derivative Greaseweazle hardware

[![Qt GUI](https://github.com/ifilot/greaseweazle/actions/workflows/gui.yml/badge.svg?branch=master)](https://github.com/ifilot/greaseweazle/actions/workflows/gui.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
[![Version](https://img.shields.io/github/v/tag/ifilot/greaseweazle?sort=semver&label=version)](https://github.com/ifilot/greaseweazle/tags)

An independent Greaseweazle hardware derivative accompanied by **GreaseGUI**,
a friendly stand-alone Qt 6 application for reading, writing, and maintaining
floppy disks. GreaseGUI communicates directly with compatible Greaseweazle
firmware over USB.

> [!IMPORTANT]
> This is an unofficial community derivative. It is not maintained, sponsored,
> or endorsed by Keir Fraser or the official Greaseweazle project.

## GreaseGUI

<p align="center">
  <img src="img/screenshot.png" alt="GreaseGUI reading a floppy disk on Windows" width="100%">
</p>

GreaseGUI turns the common Greaseweazle workflows into a guided desktop
experience while retaining direct access to the important drive, format,
track-range, retry, and verification controls.

- Read floppy disks to image files and write images back to disk.
- Automatically detect a connected Greaseweazle device.
- Select PC-cable and Shugart-bus drive arrangements.
- Work with SCP raw flux, IBM MFM IMG/IMA, Atari ST, and Amiga ADF images.
- Confirm destructive operations and protect existing image files.
- Follow progress through a persistent, timestamped activity log.
- On Windows, program or recover a blank AT32F403 through its ROM USB-DFU
  bootloader from a dedicated, sequential recovery page with official firmware
  download and byte-for-byte read-back verification.

## Hardware

<p align="center">
  <img src="img/pcb.jpg" alt="Assembled derivative Greaseweazle PCB" width="100%">
</p>

The repository also contains a revised Greaseweazle PCB and schematic based on
the published upstream schematics. The layout is adapted for practical SMD hand
assembly and is provided as editable KiCad source:

- [PCB layout](pcb/greaseweazle.kicad_pcb)
- [Schematic](pcb/greaseweazle.kicad_sch)
- [Bill of materials](pcb/production/bom.csv)

Compatible Greaseweazle firmware is maintained by the original project. Refer
to the [official firmware repository](https://github.com/keirf/greaseweazle-firmware)
for firmware images and flashing instructions.

### Enclosure

[Revision 3](enclosure/rev3/README.md) is a 3D-printable case for this board.
It measures 115.7 × 54.5 × 16 mm, prints without supports and closes with four
M3 × 8 mm button-head screws and four M3 nuts.

![Exploded view of the enclosure](enclosure/rev3/exploded.png)

| File | Use |
| --- | --- |
| [`fit-test.stl`](enclosure/rev3/fit-test.stl) | Print this first to check the fit on your printer |
| [`bottom.stl`](enclosure/rev3/bottom.stl) | Base |
| [`top.stl`](enclosure/rev3/top.stl) | Lid for M3 nuts |
| [`top-selftap.stl`](enclosure/rev3/top-selftap.stl) | Alternative lid without nuts; the screws cut their own thread |

The [enclosure README](enclosure/rev3/README.md) has the printing and assembly
steps. To change the fit, open the
[OpenSCAD model](enclosure/rev3/enclosure.scad), adjust the values under *Fit*
in the Customizer and export each half separately from the repository root:

```sh
openscad -D 'layout="bottom"' -o bottom.stl enclosure/rev3/enclosure.scad
openscad -D 'layout="top"' -o top.stl enclosure/rev3/enclosure.scad
```

The mounting pattern and connector positions are specific to this PCB.

## Original project and credit

[Greaseweazle](https://github.com/keirf/greaseweazle) was created by
**Keir Fraser**. The original project provides the USB floppy-controller
concept, firmware, host tools, protocol documentation, and published hardware
schematics on which this work builds. Its host tools and firmware are released
into the public domain under the
[Unlicense](https://github.com/keirf/greaseweazle/blob/master/COPYING).

The [official design-files page](https://github.com/keirf/greaseweazle/wiki/Design-Files)
also credits **George R. Mezzomo** for hardware layouts and collaboration on
schematic design for several original board revisions.

## License

Except where otherwise noted, the original modifications and application code
in this repository are copyright © 2025–2026 Ivo Filot and contributors and are
licensed under the **GNU General Public License, version 3 or (at your option)
any later version** (`GPL-3.0-or-later`). See [LICENSE](LICENSE).

Upstream and third-party material retains its own license:

- Original Greaseweazle host tools and firmware: Unlicense.
- GNOME Adwaita icons: LGPL v3 or CC BY-SA 3.0.
- Qt libraries: the applicable open-source or commercial licenses.
- Bundled MSYS2/MinGW runtime libraries: their respective upstream licenses.
- Exploratory icon-theme assets under `gui/mockups`: the licenses documented
  in that directory.

See [gui/THIRD_PARTY_LICENSES.md](gui/THIRD_PARTY_LICENSES.md) for the complete
third-party notices.
