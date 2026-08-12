# GreaseGUI

A standalone Qt 6 desktop application which communicates directly with
Greaseweazle firmware over its USB serial interface. It does not execute or
package `gw.exe`, Python, or any other Greaseweazle host-side program.

The current application version is **v0.1.0**. Windows builds are distributed
as the graphical `GreaseGUI-v0.1.0-win64-setup.exe` installer and the optional
portable `GreaseGUI-v0.1.0-win64.zip` archive.

GitHub releases use the title **Patch v0.1.0** and the corresponding Git tag
`v0.1.0`. Future releases follow the same `Patch vX.X.X` title convention.

GreaseGUI is part of an independent repository which also contains a revised
PCB/layout based on the published Greaseweazle schematics. This is an
unofficial community derivative and is not maintained or endorsed by original
Greaseweazle author Keir Fraser.

## Features

- Guided read and write workflows with common disk-format presets
- Automatic Greaseweazle detection and device information
- Drive, port, retry, revolution, and track-range controls
- Write verification and pre-erase options
- Explicit confirmation before writing or erasing media
- Cancellation and a persistent, timestamped activity log
- Bundled Adwaita symbolic icons
- Qt deployment scripts and CI builds for Windows, Linux, and macOS
- Native SCP raw-flux, IBM MFM IMG/IMA, Atari ST, and Amiga ADF handling

## Build

Qt 6.4 or newer is required, including Widgets, SVG, SerialPort, Concurrent,
and Test components.

```sh
cmake -S gui -B build-gui -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-gui
ctest --test-dir build-gui --output-on-failure
```

The application detects Greaseweazle using its USB identifiers and opens its
serial port directly. A port such as `COM4` can also be selected manually.

## Standalone Windows packages

The packaging script expects an MSYS2/MinGW Qt build. Install NSIS alongside
the build dependencies. For UCRT64, use:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-nsis
```

It runs `windeployqt` and produces both the graphical Windows installer and a
portable ZIP containing the native GUI, Qt runtime libraries, and notices:

```sh
cmake -S gui -B gui/build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build gui/build-windows
BUILD_DIR=gui/build-windows bash gui/packaging/package-windows.sh
```

The installer uses the application icon, presents the GPLv3 license, installs
under Program Files, offers Start-menu and desktop shortcuts, and registers a
standard Windows uninstaller. Re-running a newer installer upgrades the same
stable application location. Windows may show a SmartScreen warning because
the installer is not Authenticode-signed.

Neither package requires a separate Qt installation, Python, `gw.exe`, or a
separate Greaseweazle software installation. Set `CREATE_INSTALLER=0` when
only the portable ZIP is wanted.

## Safety

The GUI shows the selected drive and image before writing and requires a second
confirmation before disk erasure. Hardware write protection remains the safest
way to protect valuable media.

## Third-party components

See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). The native protocol and
format implementations were written from the disclosed upstream Greaseweazle
source and the SCP format specification.

## License

GreaseGUI and this repository's original modifications are licensed under the
GNU General Public License v3 or later (`GPL-3.0-or-later`). See the repository
root [LICENSE](../LICENSE). Original Greaseweazle and other third-party works
retain their respective licenses.
