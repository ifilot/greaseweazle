// SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stands in for gui/src/nativerunner.cpp: a Greaseweazle on COM4 with a flawless
// 1.44 MB disk. It reports the same messages as the real one, without a device.
#include "nativerunner.h"

#include <QFutureWatcher>
#include <QTimer>

namespace {
constexpr int Tracks = 160;
}

NativeRunner::NativeRunner(QObject *parent) : QObject(parent) {}
NativeRunner::~NativeRunner() = default;
bool NativeRunner::isRunning() const { return false; }
void NativeRunner::cancel() {}

void NativeRunner::start(const QString &activity, Work work)
{
    emit started(activity);
    emit outputReceived(QStringLiteral("Connected directly to COM4 (firmware 1.6)"));
    work();
    // As in the real runner, the result arrives after the call has returned.
    QTimer::singleShot(0, this, [this] { emit finished(true, {}); });
}

void NativeRunner::deviceInfo(const QString &)
{
    start(tr("Checking Greaseweazle…"), [] {});
}

void NativeRunner::readDisk(const NativeReadOptions &options)
{
    start(tr("Reading disk directly…"), [this, options] {
        for (int i = 0; i < Tracks; ++i) {
            emit progressChanged(i, Tracks);
            emit outputReceived(tr("Track %1.%2: reading").arg(i / 2).arg(i % 2));
            emit outputReceived(tr("Track %1.%2: 18/18 sectors recovered").arg(i / 2).arg(i % 2));
        }
        emit progressChanged(Tracks, Tracks);
        emit outputReceived(tr("Saved %1").arg(options.outputFile.section(QLatin1Char('\\'), -1)));
    });
}

void NativeRunner::writeDisk(const NativeWriteOptions &) {}
void NativeRunner::eraseDisk(const QString &, const QString &) {}

void NativeRunner::eraseTestDisk(const QString &, const QString &)
{
    start(tr("Step 1 of 3 — blanking the 1.44 MB test disk…"),
          [this] { emit progressChanged(Tracks, Tracks); });
}

void NativeRunner::writeTestDisk(const QString &, const QString &, quint64)
{
    start(tr("Step 2 of 3 — writing the 1.44 MB test pattern…"),
          [this] { emit progressChanged(Tracks, Tracks); });
}

void NativeRunner::verifyTestDisk(const QString &, const QString &, quint64)
{
    start(tr("Step 3 of 3 — reading and verifying the test disk…"),
          [this] { emit progressChanged(Tracks, Tracks); });
}
