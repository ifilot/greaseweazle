// SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The main window as Windows users see it, with the Flash page. Qt is included
// first, so that Q_OS_WIN only affects the window itself.
#include <QtConcurrent>
#include <QtNetwork>
#include <QtWidgets>
#define Q_OS_WIN
#include "mainwindow.cpp"
