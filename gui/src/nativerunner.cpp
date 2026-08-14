// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nativerunner.h"

#include "disktestdata.h"
#include "diskformats.h"
#include "greaseweazledevice.h"

#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMetaObject>
#include <QSaveFile>
#include <QtConcurrent>

#include <cmath>
#include <stdexcept>

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error(QStringLiteral("Cannot open %1: %2").arg(path, file.errorString()).toStdString());
    return file.readAll();
}

void saveFile(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        throw std::runtime_error(QStringLiteral("Cannot save %1: %2").arg(path, file.errorString()).toStdString());
}

QVector<quint32> scaleFlux(const FluxTrack &track, quint32 targetRevolution)
{
    const quint32 sourceRevolution = track.ticksPerRevolution();
    if (!sourceRevolution)
        throw std::runtime_error("Image track has no revolution timing");
    const double factor = double(targetRevolution) / sourceRevolution;
    QVector<quint32> result;
    double remainder = 0;
    quint64 elapsed = 0;
    for (quint32 interval : track.fluxTicks) {
        if (elapsed + interval > sourceRevolution)
            break;
        elapsed += interval;
        const double scaled = interval * factor + remainder;
        const quint32 value = quint32(std::max(1.0, std::round(scaled)));
        remainder = scaled - value;
        result.append(value);
    }
    const quint32 fourUs = std::max(1u, quint32(std::round(targetRevolution / 0.2 * 4e-6)));
    for (int i = 0; i < int(targetRevolution / (10 * fourUs)); ++i)
        result.append(fourUs);
    return result;
}

class DriveGuard final {
public:
    DriveGuard(GreaseweazleDevice &device, const DriveSelection &selection)
        : m_device(device), m_selection(selection) { m_device.selectDrive(m_selection); }
    ~DriveGuard() { m_device.deselectDrive(m_selection); }
private:
    GreaseweazleDevice &m_device;
    DriveSelection m_selection;
};

} // namespace

NativeRunner::NativeRunner(QObject *parent) : QObject(parent) {}

NativeRunner::~NativeRunner()
{
    cancel();
    if (m_watcher)
        m_watcher->waitForFinished();
}

bool NativeRunner::isRunning() const { return m_watcher && !m_watcher->isFinished(); }

void NativeRunner::start(const QString &activity, Work work)
{
    if (isRunning()) return;
    if (m_watcher) { m_watcher->deleteLater(); m_watcher = nullptr; }
    m_cancelled.store(false);
    m_error.clear();
    emit started(activity);
    auto *watcher = new QFutureWatcher<void>(this);
    m_watcher = watcher;
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher] {
        emit finished(m_error.isEmpty(), m_error);
    });
    watcher->setFuture(QtConcurrent::run([this, work = std::move(work)] {
        try { work(); }
        catch (const std::exception &error) { m_error = QString::fromUtf8(error.what()); }
        catch (...) { m_error = tr("Unknown native backend error"); }
    }));
}

void NativeRunner::deviceInfo(const QString &port)
{
    start(tr("Checking Greaseweazle…"), [this, port] {
        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(port);
        const FirmwareInfo info = device.firmwareInfo();
        const QString speed = info.usbSpeed == 2 ? QStringLiteral("High Speed (480 Mbit/s)")
                                                 : QStringLiteral("Full Speed (12 Mbit/s)");
        logFromWorker(tr("Port: %1\nFirmware: %2.%3\nHardware model: %4.%5\n"
                         "Sample clock: %6 MHz\nUSB: %7\nMCU: ID %8, %9 MHz, %10 KiB SRAM")
                          .arg(device.portName()).arg(info.major).arg(info.minor)
                          .arg(info.hardwareModel).arg(info.hardwareSubmodel)
                          .arg(info.sampleFrequency / 1000000.0, 0, 'f', 2).arg(speed)
                          .arg(info.mcuId).arg(info.mcuMHz).arg(info.mcuSramKiB));
    });
}

void NativeRunner::readDisk(const NativeReadOptions &options)
{
    start(tr("Reading disk directly…"), [this, options] {
        if (options.noClobber && QFileInfo::exists(options.outputFile))
            throw std::runtime_error("The output file already exists");
        const DiskGeometry geometry = DiskFormats::geometry(options.format, options.outputFile);
        const QVector<TrackAddress> tracks = DiskFormats::tracks(geometry, options.tracks);
        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(options.port);
        const DriveSelection selection = GreaseweazleDevice::parseDrive(options.drive);
        DriveGuard guard(device, selection);
        const int revolutions = options.revolutions > 0 ? options.revolutions
                              : (geometry.encoding == DiskGeometry::RawScp ? 2 : 3);

        ScpImage scp;
        QByteArray image(geometry.encoding == DiskGeometry::RawScp ? 0 : geometry.imageBytes(), char(0));
        for (int index = 0; index < tracks.size(); ++index) {
            if (m_cancelled.load()) throw std::runtime_error("Operation cancelled");
            const TrackAddress address = tracks[index];
            progressFromWorker(index, tracks.size());
            logFromWorker(tr("Track %1.%2: reading").arg(address.cylinder).arg(address.head));
            device.seek(address.cylinder, address.head);
            if (geometry.encoding == DiskGeometry::RawScp) {
                scp.addTrack(address.cylinder, address.head,
                             device.readFlux(revolutions, options.retries, &m_cancelled), revolutions);
            } else {
                QString lastError;
                for (int attempt = 0; attempt <= options.retries; ++attempt) {
                    try {
                        QString diagnostic;
                        const QByteArray data = DiskFormats::decodeSectorTrack(
                            geometry, address.cylinder, address.head,
                            device.readFlux(revolutions, options.retries, &m_cancelled), &diagnostic);
                        const int offset = (address.cylinder * geometry.heads + address.head) * geometry.trackBytes();
                        image.replace(offset, data.size(), data);
                        logFromWorker(tr("Track %1.%2: %3").arg(address.cylinder).arg(address.head).arg(diagnostic));
                        lastError.clear();
                        break;
                    } catch (const std::exception &error) {
                        lastError = QString::fromUtf8(error.what());
                        if (attempt < options.retries)
                            logFromWorker(tr("%1; retrying (%2/%3)").arg(lastError).arg(attempt + 1).arg(options.retries));
                    }
                }
                if (!lastError.isEmpty()) throw std::runtime_error(lastError.toStdString());
            }
        }
        progressFromWorker(tracks.size(), tracks.size());
        saveFile(options.outputFile, geometry.encoding == DiskGeometry::RawScp ? scp.serialize() : image);
        logFromWorker(tr("Saved %1").arg(QFileInfo(options.outputFile).fileName()));
    });
}

void NativeRunner::writeDisk(const NativeWriteOptions &options)
{
    start(tr("Writing disk directly…"), [this, options] {
        const QByteArray image = readFile(options.inputFile);
        const DiskGeometry geometry = DiskFormats::geometry(options.format, options.inputFile, image.size());
        if (geometry.encoding != DiskGeometry::RawScp && image.size() != geometry.imageBytes())
            throw std::runtime_error(QStringLiteral("Image size is %1 bytes; %2 requires %3 bytes")
                                         .arg(image.size()).arg(geometry.id).arg(geometry.imageBytes()).toStdString());
        const QVector<TrackAddress> tracks = DiskFormats::tracks(geometry, options.tracks);
        const ScpImage scp = geometry.encoding == DiskGeometry::RawScp ? ScpImage::parse(image) : ScpImage();
        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(options.port);
        const DriveSelection selection = GreaseweazleDevice::parseDrive(options.drive);
        DriveGuard guard(device, selection);
        device.seek(0, 0);
        const FluxTrack timing = DiskFormats::cueAtIndex(device.readFlux(2, options.retries, &m_cancelled), 1);
        const quint32 driveTicks = timing.ticksPerRevolution();
        logFromWorker(tr("Measured drive speed: %1 RPM")
                          .arg(60.0 * device.firmwareInfo().sampleFrequency / driveTicks, 0, 'f', 1));

        for (int index = 0; index < tracks.size(); ++index) {
            if (m_cancelled.load()) throw std::runtime_error("Operation cancelled");
            const TrackAddress address = tracks[index];
            progressFromWorker(index, tracks.size());
            device.seek(address.cylinder, address.head);
            QVector<quint32> writeFlux;
            QByteArray expected;
            if (geometry.encoding == DiskGeometry::RawScp) {
                if (!scp.hasTrack(address.cylinder, address.head)) {
                    logFromWorker(tr("Track %1.%2: absent from image; skipped").arg(address.cylinder).arg(address.head));
                    continue;
                }
                writeFlux = scaleFlux(scp.track(address.cylinder, address.head), driveTicks);
            } else {
                const int offset = (address.cylinder * geometry.heads + address.head) * geometry.trackBytes();
                expected = image.mid(offset, geometry.trackBytes());
                const QByteArray bits = DiskFormats::encodeSectorTrack(geometry, address.cylinder, address.head,
                                                                       expected, device.firmwareInfo().sampleFrequency,
                                                                       driveTicks);
                writeFlux = DiskFormats::bytesToFlux(bits, driveTicks);
            }
            if (options.preErase) {
                logFromWorker(tr("Track %1.%2: erasing").arg(address.cylinder).arg(address.head));
                device.eraseTrack(quint32(driveTicks * 1.1));
            }
            logFromWorker(tr("Track %1.%2: writing").arg(address.cylinder).arg(address.head));
            device.writeFlux(writeFlux, true, true, options.retries, &m_cancelled);
            if (options.verify && geometry.encoding != DiskGeometry::RawScp) {
                const QByteArray actual = DiskFormats::decodeSectorTrack(
                    geometry, address.cylinder, address.head,
                    device.readFlux(3, options.retries, &m_cancelled));
                if (actual != expected)
                    throw std::runtime_error(QStringLiteral("Track %1.%2 failed verification")
                                                 .arg(address.cylinder).arg(address.head).toStdString());
                logFromWorker(tr("Track %1.%2: verified").arg(address.cylinder).arg(address.head));
            }
        }
        progressFromWorker(tracks.size(), tracks.size());
        if (options.verify && geometry.encoding == DiskGeometry::RawScp)
            logFromWorker(tr("Raw SCP tracks were written without sector-level verification."));
    });
}

void NativeRunner::eraseDisk(const QString &port, const QString &drive)
{
    start(tr("Erasing disk directly…"), [this, port, drive] {
        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(port);
        const DriveSelection selection = GreaseweazleDevice::parseDrive(drive);
        DriveGuard guard(device, selection);
        device.seek(0, 0);
        const quint32 ticks = DiskFormats::cueAtIndex(device.readFlux(2, 3, &m_cancelled), 1).ticksPerRevolution();
        const int total = 82 * 2;
        for (int cylinder = 0; cylinder < 82; ++cylinder) {
            for (int head = 0; head < 2; ++head) {
                if (m_cancelled.load()) throw std::runtime_error("Operation cancelled");
                const int current = cylinder * 2 + head;
                progressFromWorker(current, total);
                logFromWorker(tr("Track %1.%2: erasing").arg(cylinder).arg(head));
                device.seek(cylinder, head);
                device.eraseTrack(quint32(ticks * 1.1));
            }
        }
        progressFromWorker(total, total);
    });
}

void NativeRunner::eraseTestDisk(const QString &port, const QString &drive)
{
    start(tr("Step 1 of 3 — blanking the 1.44 MB test disk…"), [this, port, drive] {
        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(port);
        const DriveSelection selection = GreaseweazleDevice::parseDrive(drive);
        DriveGuard guard(device, selection);
        device.seek(0, 0);
        const quint32 ticks = DiskFormats::cueAtIndex(
            device.readFlux(2, 3, &m_cancelled), 1).ticksPerRevolution();
        const int total = DiskTestData::Cylinders * DiskTestData::Heads;
        for (int cylinder = 0; cylinder < DiskTestData::Cylinders; ++cylinder) {
            for (int head = 0; head < DiskTestData::Heads; ++head) {
                if (m_cancelled.load())
                    throw std::runtime_error("Operation cancelled");
                const int current = cylinder * DiskTestData::Heads + head;
                progressFromWorker(current, total);
                logFromWorker(tr("Track %1.%2: erasing").arg(cylinder).arg(head));
                device.seek(cylinder, head);
                device.eraseTrack(quint32(ticks * 1.1));
            }
        }
        progressFromWorker(total, total);
        logFromWorker(tr("Blanked all 160 tracks used by a 1.44 MB disk."));
    });
}

void NativeRunner::writeTestDisk(const QString &port, const QString &drive,
                                 quint64 patternSeed)
{
    start(tr("Step 2 of 3 — writing the 1.44 MB test pattern…"),
          [this, port, drive, patternSeed] {
        const QByteArray image = DiskTestData::image1440(patternSeed);
        const DiskGeometry geometry = DiskFormats::geometry(
            QStringLiteral("ibm.1440"), QStringLiteral("GreaseGUI-test.img"), image.size());
        const QVector<TrackAddress> tracks = DiskFormats::tracks(geometry, {});

        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(port);
        const DriveSelection selection = GreaseweazleDevice::parseDrive(drive);
        DriveGuard guard(device, selection);
        device.seek(0, 0);
        const FluxTrack timing = DiskFormats::cueAtIndex(
            device.readFlux(2, 3, &m_cancelled), 1);
        const quint32 driveTicks = timing.ticksPerRevolution();
        logFromWorker(tr("Measured drive speed: %1 RPM")
                          .arg(60.0 * device.firmwareInfo().sampleFrequency / driveTicks, 0, 'f', 1));
        logFromWorker(tr("Test pattern ID: %1")
                          .arg(patternSeed, 16, 16, QLatin1Char('0')));
        logFromWorker(tr("Test-data SHA-256: %1")
                          .arg(QString::fromLatin1(DiskTestData::sha256(image))));

        for (int index = 0; index < tracks.size(); ++index) {
            if (m_cancelled.load())
                throw std::runtime_error("Operation cancelled");
            const TrackAddress address = tracks[index];
            progressFromWorker(index, tracks.size());
            device.seek(address.cylinder, address.head);
            const int offset = (address.cylinder * geometry.heads + address.head)
                * geometry.trackBytes();
            const QByteArray expected = image.mid(offset, geometry.trackBytes());
            const QByteArray bits = DiskFormats::encodeSectorTrack(
                geometry, address.cylinder, address.head, expected,
                device.firmwareInfo().sampleFrequency, driveTicks);
            logFromWorker(tr("Track %1.%2: writing test data")
                              .arg(address.cylinder).arg(address.head));
            device.writeFlux(DiskFormats::bytesToFlux(bits, driveTicks),
                             true, true, 3, &m_cancelled);
        }
        progressFromWorker(tracks.size(), tracks.size());
        logFromWorker(tr("Wrote all %1 bytes of newly generated test data.").arg(image.size()));
    });
}

void NativeRunner::verifyTestDisk(const QString &port, const QString &drive,
                                  quint64 patternSeed)
{
    start(tr("Step 3 of 3 — reading and verifying the test disk…"),
          [this, port, drive, patternSeed] {
        const QByteArray expectedImage = DiskTestData::image1440(patternSeed);
        const DiskGeometry geometry = DiskFormats::geometry(
            QStringLiteral("ibm.1440"), QStringLiteral("GreaseGUI-test.img"), expectedImage.size());
        const QVector<TrackAddress> tracks = DiskFormats::tracks(geometry, {});

        GreaseweazleDevice device([this](const QString &text) { logFromWorker(text); });
        device.open(port);
        logFromWorker(tr("Verifying test pattern ID: %1")
                          .arg(patternSeed, 16, 16, QLatin1Char('0')));
        const DriveSelection selection = GreaseweazleDevice::parseDrive(drive);
        DriveGuard guard(device, selection);

        for (int index = 0; index < tracks.size(); ++index) {
            if (m_cancelled.load())
                throw std::runtime_error("Operation cancelled");
            const TrackAddress address = tracks[index];
            progressFromWorker(index, tracks.size());
            device.seek(address.cylinder, address.head);
            const int imageOffset = (address.cylinder * geometry.heads + address.head)
                * geometry.trackBytes();
            const QByteArray expected = expectedImage.mid(imageOffset, geometry.trackBytes());

            QString lastError;
            for (int attempt = 0; attempt <= 3; ++attempt) {
                try {
                    QString diagnostic;
                    const QByteArray actual = DiskFormats::decodeSectorTrack(
                        geometry, address.cylinder, address.head,
                        device.readFlux(3, 3, &m_cancelled), &diagnostic);
                    if (actual != expected) {
                        int mismatch = 0;
                        while (mismatch < actual.size() && mismatch < expected.size()
                               && actual[mismatch] == expected[mismatch])
                            ++mismatch;
                        if (mismatch == std::min(actual.size(), expected.size())) {
                            throw std::runtime_error(
                                tr("Track %1.%2 decoded %3 bytes; expected %4")
                                    .arg(address.cylinder).arg(address.head)
                                    .arg(actual.size()).arg(expected.size()).toStdString());
                        }
                        const int sector = mismatch / DiskTestData::BytesPerSector + 1;
                        throw std::runtime_error(
                            tr("Track %1.%2 sector %3 differs at track byte %4")
                                .arg(address.cylinder).arg(address.head)
                                .arg(sector).arg(mismatch).toStdString());
                    }
                    logFromWorker(tr("Track %1.%2: verified — %3")
                                      .arg(address.cylinder).arg(address.head).arg(diagnostic));
                    lastError.clear();
                    break;
                } catch (const std::exception &error) {
                    lastError = QString::fromUtf8(error.what());
                    if (attempt < 3)
                        logFromWorker(tr("%1; retrying track (%2/3)")
                                          .arg(lastError).arg(attempt + 1));
                }
            }
            if (!lastError.isEmpty())
                throw std::runtime_error(lastError.toStdString());
        }
        progressFromWorker(tracks.size(), tracks.size());
        logFromWorker(tr("PASS: all %1 test-data bytes were read and matched exactly. SHA-256: %2")
                          .arg(expectedImage.size())
                          .arg(QString::fromLatin1(DiskTestData::sha256(expectedImage))));
    });
}

void NativeRunner::cancel() { m_cancelled.store(true); }

void NativeRunner::logFromWorker(const QString &message)
{
    QMetaObject::invokeMethod(this, [this, message] { emit outputReceived(message); }, Qt::QueuedConnection);
}

void NativeRunner::progressFromWorker(int current, int total)
{
    QMetaObject::invokeMethod(this, [this, current, total] { emit progressChanged(current, total); }, Qt::QueuedConnection);
}
