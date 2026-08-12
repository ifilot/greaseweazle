// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "greaseweazledevice.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

QByteArray bytes(std::initializer_list<int> values)
{
    QByteArray data;
    for (int value : values) data.append(char(value));
    return data;
}

enum Command : quint8 {
    GetInfo = 0, Seek = 2, Head = 3, Motor = 6, ReadFlux = 7,
    WriteFlux = 8, GetFluxStatus = 9, Select = 12, Deselect = 13,
    SetBusType = 14, EraseFlux = 17, GetPin = 20
};

enum Acknowledgement : quint8 {
    Okay = 0, BadCommand = 1, NoIndex = 2, NoTrackZero = 3,
    FluxOverflow = 4, FluxUnderflow = 5, WriteProtected = 6,
    NoUnit = 7, NoBus = 8, BadUnit = 9, BadPin = 10,
    BadCylinder = 11, OutOfSram = 12, OutOfFlash = 13
};

const char *acknowledgementText(quint8 code)
{
    static const char *messages[] = {
        "Okay", "Bad command", "No index pulse", "Track zero not found",
        "Flux overflow", "Flux underflow", "Disk is write protected",
        "No drive selected", "No bus type selected", "Invalid drive",
        "Invalid pin", "Invalid cylinder", "Out of SRAM", "Out of flash"
    };
    return code < std::size(messages) ? messages[code] : "Unknown device error";
}

void appendLe16(QByteArray &data, quint16 value)
{
    data.append(char(value & 0xff));
    data.append(char(value >> 8));
}

void appendLe32(QByteArray &data, quint32 value)
{
    for (int shift = 0; shift < 32; shift += 8)
        data.append(char((value >> shift) & 0xff));
}

quint16 readLe16(const QByteArray &data, int offset)
{
    return quint16(quint8(data[offset])) | (quint16(quint8(data[offset + 1])) << 8);
}

quint32 readLe32(const QByteArray &data, int offset)
{
    return quint32(quint8(data[offset]))
        | (quint32(quint8(data[offset + 1])) << 8)
        | (quint32(quint8(data[offset + 2])) << 16)
        | (quint32(quint8(data[offset + 3])) << 24);
}

QString serialError(const QSerialPort &serial, const QString &context)
{
    return QStringLiteral("%1: %2").arg(context, serial.errorString());
}

} // namespace

GreaseweazleDevice::GreaseweazleDevice(Log log)
    : m_serial(std::make_unique<QSerialPort>()), m_log(std::move(log))
{
}

GreaseweazleDevice::~GreaseweazleDevice() = default;

QStringList GreaseweazleDevice::candidatePorts()
{
    struct Candidate { int score; QString port; };
    QVector<Candidate> candidates;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        int score = 0;
        if (info.hasVendorIdentifier() && info.hasProductIdentifier()) {
            if (info.vendorIdentifier() == 0x1209 && info.productIdentifier() == 0x4d69)
                score = 20;
            else if (info.vendorIdentifier() == 0x1209 && info.productIdentifier() == 0x0001)
                score = 10;
        }
        if (info.description().contains(QStringLiteral("Greaseweazle"), Qt::CaseInsensitive))
            score = 20;
        if (info.description().contains(QStringLiteral("gw-compat"), Qt::CaseInsensitive))
            score = std::max(score, 19);
        if (info.serialNumber().startsWith(QStringLiteral("GW"), Qt::CaseInsensitive))
            score = std::max(score, 20);
        if (score > 0)
            candidates.append({score, info.portName()});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        return a.score > b.score;
    });
    QStringList ports;
    for (const Candidate &candidate : candidates)
        ports.append(candidate.port);
    return ports;
}

QString GreaseweazleDevice::bestPort()
{
    const QStringList ports = candidatePorts();
    if (ports.isEmpty())
        throw std::runtime_error("No Greaseweazle device was found");
    return ports.first();
}

DriveSelection GreaseweazleDevice::parseDrive(const QString &drive)
{
    const QString value = drive.trimmed().toUpper();
    if (value == QStringLiteral("A")) return {1, 0};
    if (value == QStringLiteral("B")) return {1, 1};
    bool ok = false;
    const int unit = value.toInt(&ok);
    if (ok && unit >= 0 && unit <= 3)
        return {2, unit};
    throw std::runtime_error("Invalid floppy drive selection");
}

void GreaseweazleDevice::open(const QString &requestedPort)
{
    close();
    const QString port = requestedPort.trimmed().isEmpty() ? bestPort() : requestedPort.trimmed();
    m_serial->setPortName(port);
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);
    m_serial->setBaudRate(10000);
    if (!m_serial->open(QIODevice::ReadWrite))
        throw std::runtime_error(serialError(*m_serial, QStringLiteral("Cannot open %1").arg(port)).toStdString());
    m_serial->setBaudRate(10000);
    QThread::msleep(20);
    m_serial->setBaudRate(9600);
    m_serial->clear(QSerialPort::AllDirections);

    const QByteArray response = transact(bytes({GetInfo, 3, 0}), 32);
    m_info.major = quint8(response[0]);
    m_info.minor = quint8(response[1]);
    m_info.mainFirmware = quint8(response[2]) != 0;
    m_info.maxCommand = quint8(response[3]);
    m_info.sampleFrequency = readLe32(response, 4);
    m_info.hardwareModel = quint8(response[8]);
    m_info.hardwareSubmodel = quint8(response[9]);
    m_info.usbSpeed = quint8(response[10]);
    m_info.mcuId = quint8(response[11]);
    m_info.mcuMHz = readLe16(response, 12);
    m_info.mcuSramKiB = readLe16(response, 14);
    m_info.usbBufferKiB = readLe16(response, 16);
    if (!m_info.mainFirmware)
        throw std::runtime_error("The device is in firmware-update mode");
    if (m_info.major == 0 && m_info.minor < 31)
        throw std::runtime_error("Greaseweazle firmware 0.31 or newer is required");
    log(QStringLiteral("Connected directly to %1 (firmware %2.%3)")
            .arg(port).arg(m_info.major).arg(m_info.minor));
}

void GreaseweazleDevice::close()
{
    if (m_serial->isOpen())
        m_serial->close();
}

QString GreaseweazleDevice::portName() const { return m_serial->portName(); }
FirmwareInfo GreaseweazleDevice::firmwareInfo() const { return m_info; }

void GreaseweazleDevice::selectDrive(const DriveSelection &drive, bool motorOn)
{
    transact(bytes({SetBusType, 3, drive.busType}));
    transact(bytes({Select, 3, drive.unit}));
    try {
        if (motorOn)
            transact(bytes({Motor, 4, drive.unit, 1}));
    } catch (...) {
        try { transact(bytes({Deselect, 2})); } catch (...) {}
        throw;
    }
}

void GreaseweazleDevice::deselectDrive(const DriveSelection &drive)
{
    try {
        transact(bytes({Motor, 4, drive.unit, 0}));
        transact(bytes({Deselect, 2}));
    } catch (...) {
    }
}

void GreaseweazleDevice::seek(int cylinder, int head)
{
    QByteArray command = bytes({Seek});
    if (cylinder >= -128 && cylinder <= 127) {
        command.append(char(3));
        command.append(char(qint8(cylinder)));
    } else {
        command.append(char(4));
        appendLe16(command, quint16(qint16(cylinder)));
    }
    transact(command);
    transact(bytes({Head, 3, head}));
}

FluxTrack GreaseweazleDevice::readFlux(int revolutions, int retries, std::atomic_bool *cancel)
{
    for (int attempt = 0;; ++attempt) {
        checkCancelled(cancel);
        QByteArray command = bytes({ReadFlux, 8});
        appendLe32(command, 0);
        appendLe16(command, quint16(revolutions == 0 ? 0 : revolutions + 1));
        try {
            transact(command);
            const QByteArray stream = readFluxStream(cancel);
            transact(bytes({GetFluxStatus, 2}));
            return decodeFluxStream(stream, m_info.sampleFrequency);
        } catch (const std::exception &error) {
            if (attempt >= retries || QString::fromUtf8(error.what()).contains(QStringLiteral("Flux overflow")) == false)
                throw;
            log(QStringLiteral("Flux overflow; retrying capture (%1/%2)").arg(attempt + 1).arg(retries));
        }
    }
}

void GreaseweazleDevice::writeFlux(const QVector<quint32> &flux, bool cueAtIndex,
                                   bool terminateAtIndex, int retries,
                                   std::atomic_bool *cancel)
{
    const QByteArray encoded = encodeFluxStream(flux, m_info.sampleFrequency);
    for (int attempt = 0;; ++attempt) {
        checkCancelled(cancel);
        try {
            transact(bytes({WriteFlux, 4, cueAtIndex, terminateAtIndex}));
            writeAll(encoded, cancel);
            readExactly(1, 10000);
            transact(bytes({GetFluxStatus, 2}));
            return;
        } catch (const std::exception &error) {
            if (attempt >= retries || QString::fromUtf8(error.what()).contains(QStringLiteral("Flux underflow")) == false)
                throw;
            log(QStringLiteral("Flux underflow; retrying write (%1/%2)").arg(attempt + 1).arg(retries));
        }
    }
}

void GreaseweazleDevice::eraseTrack(quint32 ticks)
{
    QByteArray command = bytes({EraseFlux, 6});
    appendLe32(command, ticks);
    transact(command);
    readExactly(1, 10000);
    transact(bytes({GetFluxStatus, 2}));
}

QByteArray GreaseweazleDevice::transact(const QByteArray &command, int responseSize)
{
    writeAll(command);
    const QByteArray ack = readExactly(2);
    if (quint8(ack[0]) != quint8(command[0]))
        throw std::runtime_error("The device returned an invalid command acknowledgement");
    if (quint8(ack[1]) != Okay)
        throw std::runtime_error(acknowledgementText(quint8(ack[1])));
    return responseSize ? readExactly(responseSize) : QByteArray();
}

QByteArray GreaseweazleDevice::readExactly(qsizetype count, int timeoutMs)
{
    QByteArray data;
    QElapsedTimer timer;
    timer.start();
    while (data.size() < count) {
        if (timer.elapsed() >= timeoutMs)
            throw std::runtime_error(serialError(*m_serial, QStringLiteral("Timed out reading from device")).toStdString());
        if (m_serial->bytesAvailable() == 0
            && !m_serial->waitForReadyRead(std::max(1, std::min(250, timeoutMs - int(timer.elapsed()))))) {
            if (timer.elapsed() >= timeoutMs)
                throw std::runtime_error(serialError(*m_serial, QStringLiteral("Timed out reading from device")).toStdString());
            continue;
        }
        data += m_serial->read(count - data.size());
    }
    return data;
}

void GreaseweazleDevice::writeAll(const QByteArray &data, std::atomic_bool *cancel)
{
    qsizetype offset = 0;
    while (offset < data.size()) {
        checkCancelled(cancel);
        const qsizetype chunkSize = std::min<qsizetype>(65536, data.size() - offset);
        const qint64 written = m_serial->write(data.constData() + offset, chunkSize);
        if (written < 0)
            throw std::runtime_error(serialError(*m_serial, QStringLiteral("Failed writing to device")).toStdString());
        offset += written;
        while (m_serial->bytesToWrite() > 0) {
            checkCancelled(cancel);
            if (!m_serial->waitForBytesWritten(5000))
                throw std::runtime_error(serialError(*m_serial, QStringLiteral("Failed writing to device")).toStdString());
        }
    }
}

QByteArray GreaseweazleDevice::readFluxStream(std::atomic_bool *cancel)
{
    QByteArray data;
    QElapsedTimer inactivity;
    inactivity.start();
    while (true) {
        checkCancelled(cancel);
        if (m_serial->bytesAvailable() == 0 && !m_serial->waitForReadyRead(250)) {
            if (inactivity.elapsed() > 10000)
                throw std::runtime_error("Timed out receiving flux data");
            continue;
        }
        const QByteArray chunk = m_serial->readAll();
        if (!chunk.isEmpty())
            inactivity.restart();
        data += chunk;
        if (!data.isEmpty() && data.back() == '\0')
            return data;
    }
}

FluxTrack GreaseweazleDevice::decodeFluxStream(const QByteArray &encoded, quint32 sampleFrequency)
{
    FluxTrack result;
    result.sampleFrequency = sampleFrequency;
    result.indexCued = false;
    quint64 pending = 0;
    qint64 sinceIndex = 0;
    int position = 0;
    auto read28 = [&]() -> quint32 {
        if (position + 4 > encoded.size())
            throw std::runtime_error("Truncated flux opcode");
        quint32 value = (quint8(encoded[position++]) & 0xfe) >> 1;
        value += quint32(quint8(encoded[position++]) & 0xfe) << 6;
        value += quint32(quint8(encoded[position++]) & 0xfe) << 13;
        value += quint32(quint8(encoded[position++]) & 0xfe) << 20;
        return value;
    };
    while (position < encoded.size()) {
        const quint8 byte = quint8(encoded[position++]);
        if (byte == 0)
            break;
        if (byte == 0xff) {
            if (position >= encoded.size())
                throw std::runtime_error("Truncated flux stream");
            const quint8 opcode = quint8(encoded[position++]);
            if (opcode == 1) {
                const quint32 value = read28();
                result.indexTicks.append(quint32(sinceIndex + qint64(pending) + value));
                sinceIndex = -qint64(pending + value);
            } else if (opcode == 2) {
                pending += read28();
            } else {
                throw std::runtime_error("Unsupported flux-stream opcode");
            }
            continue;
        }
        quint32 value = byte;
        if (byte >= 250) {
            if (position >= encoded.size())
                throw std::runtime_error("Truncated flux interval");
            value = 250 + (byte - 250) * 255 + quint8(encoded[position++]) - 1;
        }
        pending += value;
        result.fluxTicks.append(quint32(pending));
        sinceIndex += qint64(pending);
        pending = 0;
    }
    return result;
}

QByteArray GreaseweazleDevice::encodeFluxStream(const QVector<quint32> &flux,
                                                quint32 sampleFrequency)
{
    QByteArray encoded;
    const quint32 nfaThreshold = quint32(std::llround(150e-6 * sampleFrequency));
    const quint32 nfaPeriod = quint32(std::llround(1.25e-6 * sampleFrequency));
    auto append28 = [&encoded](quint32 value) {
        encoded.append(char(1 | ((value << 1) & 255)));
        encoded.append(char(1 | ((value >> 6) & 255)));
        encoded.append(char(1 | ((value >> 13) & 255)));
        encoded.append(char(1 | ((value >> 20) & 255)));
    };
    QVector<quint32> values = flux;
    values.append(quint32(std::llround(100e-6 * sampleFrequency)));
    for (quint32 value : values) {
        if (value == 0)
            continue;
        if (value < 250) {
            encoded.append(char(value));
        } else if (value > nfaThreshold) {
            encoded.append(char(0xff)); encoded.append(char(2)); append28(value);
            encoded.append(char(0xff)); encoded.append(char(3)); append28(nfaPeriod);
        } else {
            const quint32 high = (value - 250) / 255;
            if (high < 5) {
                encoded.append(char(250 + high));
                encoded.append(char(1 + (value - 250) % 255));
            } else {
                encoded.append(char(0xff)); encoded.append(char(2)); append28(value - 249);
                encoded.append(char(249));
            }
        }
    }
    encoded.append(char(0));
    return encoded;
}

void GreaseweazleDevice::checkCancelled(std::atomic_bool *cancel) const
{
    if (cancel && cancel->load())
        throw std::runtime_error("Operation cancelled");
}

void GreaseweazleDevice::log(const QString &message) const
{
    if (m_log)
        m_log(message);
}
