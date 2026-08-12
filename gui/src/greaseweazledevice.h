// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "flux.h"

#include <QByteArray>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

class QSerialPort;

struct FirmwareInfo {
    int major = 0;
    int minor = 0;
    int maxCommand = 0;
    quint32 sampleFrequency = 0;
    int hardwareModel = 0;
    int hardwareSubmodel = 0;
    int usbSpeed = 0;
    int mcuId = 0;
    int mcuMHz = 0;
    int mcuSramKiB = 0;
    int usbBufferKiB = 0;
    bool mainFirmware = false;
};

struct DriveSelection {
    int busType = 1;
    int unit = 0;
};

class GreaseweazleDevice final
{
public:
    using Log = std::function<void(const QString &)>;

    explicit GreaseweazleDevice(Log log = {});
    ~GreaseweazleDevice();

    static QStringList candidatePorts();
    static QString bestPort();
    static DriveSelection parseDrive(const QString &drive);
    static FluxTrack decodeFluxStream(const QByteArray &encoded, quint32 sampleFrequency);
    static QByteArray encodeFluxStream(const QVector<quint32> &flux, quint32 sampleFrequency);

    void open(const QString &requestedPort = {});
    void close();
    QString portName() const;
    FirmwareInfo firmwareInfo() const;
    void selectDrive(const DriveSelection &drive, bool motorOn = true);
    void deselectDrive(const DriveSelection &drive);
    void seek(int cylinder, int head);
    FluxTrack readFlux(int revolutions, int retries, std::atomic_bool *cancel = nullptr);
    void writeFlux(const QVector<quint32> &flux, bool cueAtIndex,
                   bool terminateAtIndex, int retries,
                   std::atomic_bool *cancel = nullptr);
    void eraseTrack(quint32 ticks);

private:
    QByteArray transact(const QByteArray &command, int responseSize = 0);
    QByteArray readExactly(qsizetype count, int timeoutMs = 5000);
    void writeAll(const QByteArray &data, std::atomic_bool *cancel = nullptr);
    QByteArray readFluxStream(std::atomic_bool *cancel);
    void checkCancelled(std::atomic_bool *cancel) const;
    void log(const QString &message) const;

    std::unique_ptr<QSerialPort> m_serial;
    FirmwareInfo m_info;
    Log m_log;
};
