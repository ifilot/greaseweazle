// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>

#include "disktestdata.h"
#include "diskformats.h"
#include "greaseweazledevice.h"

class DiskFormatsTest final : public QObject
{
    Q_OBJECT

private slots:
    void resolvesGeometry();
    void parsesTrackRanges();
    void ibmTrackRoundTrip();
    void amigaTrackRoundTrip();
    void scpRoundTrip();
    void deviceFluxCodec();
    void seededTestImage();
};

void DiskFormatsTest::resolvesGeometry()
{
    const DiskGeometry ibm = DiskFormats::geometry(QStringLiteral("ibm.1440"), QStringLiteral("disk.img"));
    QCOMPARE(ibm.imageBytes(), 1474560);
    QCOMPARE(ibm.sectors, 18);
    QCOMPARE(DiskFormats::geometry({}, QStringLiteral("disk.adf")).encoding, DiskGeometry::AmigaDos);
    QCOMPARE(DiskFormats::geometry({}, QStringLiteral("disk.st")).id, QStringLiteral("atarist.720"));
    QCOMPARE(DiskFormats::geometry({}, QStringLiteral("disk.scp")).encoding, DiskGeometry::RawScp);
}

void DiskFormatsTest::parsesTrackRanges()
{
    const DiskGeometry geometry = DiskFormats::geometry(QStringLiteral("ibm.720"), QStringLiteral("disk.img"));
    const QVector<TrackAddress> tracks = DiskFormats::tracks(geometry, QStringLiteral("c=1-2:h=1"));
    QCOMPARE(tracks.size(), 2);
    QCOMPARE(tracks[0].cylinder, 1);
    QCOMPARE(tracks[1].head, 1);
}

static FluxTrack encodedFlux(const DiskGeometry &geometry, int cylinder, int head, const QByteArray &data)
{
    constexpr quint32 frequency = 72000000;
    const quint32 revolution = quint32(std::llround(frequency * geometry.timePerRevolution()));
    const QByteArray bits = DiskFormats::encodeSectorTrack(geometry, cylinder, head, data, frequency, revolution);
    return {{revolution, revolution}, DiskFormats::bytesToFlux(bits + bits, revolution * 2), frequency, true};
}

void DiskFormatsTest::ibmTrackRoundTrip()
{
    const DiskGeometry geometry = DiskFormats::geometry(QStringLiteral("ibm.720"), QStringLiteral("disk.img"));
    QByteArray data(geometry.trackBytes(), char(0));
    for (int i = 0; i < data.size(); ++i) data[i] = char(i * 17);
    const QByteArray decoded = DiskFormats::decodeSectorTrack(geometry, 4, 1, encodedFlux(geometry, 4, 1, data));
    QCOMPARE(decoded, data);
}

void DiskFormatsTest::amigaTrackRoundTrip()
{
    const DiskGeometry geometry = DiskFormats::geometry(QStringLiteral("amiga.amigados"), QStringLiteral("disk.adf"));
    QByteArray data(geometry.trackBytes(), char(0));
    for (int i = 0; i < data.size(); ++i) data[i] = char(i * 29);
    const QByteArray decoded = DiskFormats::decodeSectorTrack(geometry, 2, 0, encodedFlux(geometry, 2, 0, data));
    QCOMPARE(decoded, data);
}

void DiskFormatsTest::scpRoundTrip()
{
    FluxTrack flux{{8000000, 8000000}, {120, 260, 70000, 80, 90, 8000000, 200, 300}, 40000000, true};
    ScpImage image;
    image.addTrack(3, 1, flux, 2);
    const ScpImage parsed = ScpImage::parse(image.serialize());
    QVERIFY(parsed.hasTrack(3, 1));
    QCOMPARE(parsed.track(3, 1).indexTicks, flux.indexTicks);
}

void DiskFormatsTest::deviceFluxCodec()
{
    constexpr quint32 frequency = 72000000;
    const QVector<quint32> intervals{1, 249, 250, 251, 1274, 1275, 5000, 10000};
    const QByteArray encoded = GreaseweazleDevice::encodeFluxStream(intervals, frequency);
    const FluxTrack decoded = GreaseweazleDevice::decodeFluxStream(encoded, frequency);
    QVERIFY(decoded.fluxTicks.size() >= intervals.size());
    QCOMPARE(decoded.fluxTicks.mid(0, intervals.size()), intervals);
    const QByteArray longGap = GreaseweazleDevice::encodeFluxStream({12000000}, frequency);
    QVERIFY(longGap.contains(QByteArray::fromHex("ff03")));

    QByteArray indexed;
    indexed += QByteArray::fromHex("0aff01c101010100");
    const FluxTrack withIndex = GreaseweazleDevice::decodeFluxStream(indexed, frequency);
    QCOMPARE(withIndex.fluxTicks, QVector<quint32>({10}));
    QCOMPARE(withIndex.indexTicks, QVector<quint32>({106}));
}

void DiskFormatsTest::seededTestImage()
{
    constexpr quint64 seed = Q_UINT64_C(0x0123456789abcdef);
    const QByteArray image = DiskTestData::image1440(seed);
    QCOMPARE(image.size(), DiskTestData::ImageBytes);
    QCOMPARE(image, DiskTestData::image1440(seed));
    QVERIFY(image != DiskTestData::image1440(seed + 1));
    QVERIFY(DiskTestData::sha256(image)
            != DiskTestData::sha256(DiskTestData::image1440(seed + 1)));
    QCOMPARE(DiskTestData::sha256(image).size(), 64);

    const QByteArray marker("GREASEGUI-TEST-V2");
    const int sectorCount = DiskTestData::Cylinders * DiskTestData::Heads
        * DiskTestData::SectorsPerTrack;
    for (int logicalSector = 0; logicalSector < sectorCount; ++logicalSector) {
        const int base = logicalSector * DiskTestData::BytesPerSector;
        QCOMPARE(image.mid(base, marker.size()), marker);
        const int withinCylinder = logicalSector
            % (DiskTestData::Heads * DiskTestData::SectorsPerTrack);
        const int coordinateOffset = base + marker.size() + 4;
        QCOMPARE(quint8(image[coordinateOffset]),
                 quint8(logicalSector / (DiskTestData::Heads * DiskTestData::SectorsPerTrack)));
        QCOMPARE(quint8(image[coordinateOffset + 1]),
                 quint8(withinCylinder / DiskTestData::SectorsPerTrack));
        QCOMPARE(quint8(image[coordinateOffset + 2]),
                 quint8(withinCylinder % DiskTestData::SectorsPerTrack + 1));
    }
    QVERIFY(image.left(DiskTestData::BytesPerSector)
            != image.mid(DiskTestData::BytesPerSector, DiskTestData::BytesPerSector));

    const DiskGeometry geometry = DiskFormats::geometry(
        QStringLiteral("ibm.1440"), QStringLiteral("test.img"), image.size());
    const int cylinder = 79;
    const int head = 1;
    const int offset = (cylinder * geometry.heads + head) * geometry.trackBytes();
    const QByteArray expectedTrack = image.mid(offset, geometry.trackBytes());
    QCOMPARE(DiskFormats::decodeSectorTrack(
                 geometry, cylinder, head, encodedFlux(geometry, cylinder, head, expectedTrack)),
             expectedTrack);
}

QTEST_MAIN(DiskFormatsTest)
#include "tst_diskformats.moc"
