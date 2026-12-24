#!/bin/sh
# SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Make the colour screenshots in render/schermen/ (Qt 6, CMake).
set -e
here=$(cd "$(dirname "$0")" && pwd)
build="$here/../../../build/schermen"
cmake -S "$here" -B "$build" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build" --parallel 4
QT_QPA_PLATFORM=offscreen "$build/schermen" "$here/.."
