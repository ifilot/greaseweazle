// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <functional>

class QFutureWatcherBase;

struct NativeReadOptions {
    QString port;
    QString drive = QStringLiteral("A");
    QString outputFile;
    QString format;
    QString tracks;
    int revolutions = 0;
    int retries = 3;
    bool noClobber = true;
};

struct NativeWriteOptions {
    QString port;
    QString drive = QStringLiteral("A");
    QString inputFile;
    QString format;
    QString tracks;
    int retries = 3;
    bool preErase = false;
    bool verify = true;
};

class NativeRunner final : public QObject
{
    Q_OBJECT

public:
    explicit NativeRunner(QObject *parent = nullptr);
    ~NativeRunner() override;

    bool isRunning() const;
    void deviceInfo(const QString &port);
    void readDisk(const NativeReadOptions &options);
    void writeDisk(const NativeWriteOptions &options);
    void eraseDisk(const QString &port, const QString &drive);
    void eraseTestDisk(const QString &port, const QString &drive);
    void writeTestDisk(const QString &port, const QString &drive, quint64 patternSeed);
    void verifyTestDisk(const QString &port, const QString &drive, quint64 patternSeed);
    void cancel();

signals:
    void started(const QString &activity);
    void outputReceived(const QString &text);
    void progressChanged(int current, int total);
    void finished(bool success, const QString &error);

private:
    using Work = std::function<void()>;
    void start(const QString &activity, Work work);
    void logFromWorker(const QString &message);
    void progressFromWorker(int current, int total);

    QFutureWatcherBase *m_watcher = nullptr;
    std::atomic_bool m_cancelled{false};
    QString m_error;
};
