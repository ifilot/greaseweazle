# GreaseGUI and derivative Greaseweazle hardware

This repository combines two related community projects:

- a revised Greaseweazle PCB/layout based on the published Greaseweazle
  schematics and adapted for practical SMD hand assembly; and
- **GreaseGUI**, a stand-alone Qt 6 desktop application which communicates
  directly with compatible Greaseweazle firmware. It does not require or run
  `gw.exe`, Python, or the official host tools.

This is an independent, unofficial derivative. It is not maintained,
sponsored, or endorsed by Keir Fraser or the official Greaseweazle project.

## Original project and credit

[Greaseweazle](https://github.com/keirf/greaseweazle) was created by
**Keir Fraser**. The official project supplies the underlying USB floppy
controller concept, firmware, host tools, protocol documentation, and published
hardware schematics. Its host tools and firmware are released into the public
domain under the [Unlicense](https://github.com/keirf/greaseweazle/blob/master/COPYING).

The [official design-files page](https://github.com/keirf/greaseweazle/wiki/Design-Files)
also credits **George R. Mezzomo** for hardware layouts and collaboration on
schematic design for multiple original board revisions.

## License

Except where otherwise noted, the original modifications and application code
in this repository are copyright © 2025–2026 Ivo Filot and contributors and are
licensed under the **GNU General Public License, version 3 or (at your option)
any later version** (`GPL-3.0-or-later`). See [LICENSE](LICENSE).

Upstream and third-party material remains under its own license. In particular:

- original Greaseweazle host tools and firmware: Unlicense;
- GNOME Adwaita icons: LGPL v3 or CC BY-SA 3.0;
- Qt libraries: their applicable open-source or commercial licenses; and
- exploratory icon-theme assets under `gui/mockups`: the licenses documented
  in that directory.

See [gui/THIRD_PARTY_LICENSES.md](gui/THIRD_PARTY_LICENSES.md) for details.
