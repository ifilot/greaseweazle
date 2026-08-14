// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "disktestdata.h"

#include <QCryptographicHash>

namespace {

void putLittleEndian32(QByteArray &data, int offset, quint32 value)
{
    data[offset] = char(value);
    data[offset + 1] = char(value >> 8);
    data[offset + 2] = char(value >> 16);
    data[offset + 3] = char(value >> 24);
}

void putLittleEndian64(QByteArray &data, int offset, quint64 value)
{
    for (int byte = 0; byte < 8; ++byte)
        data[offset + byte] = char(value >> (byte * 8));
}

quint64 nextSplitMix64(quint64 &state)
{
    state += Q_UINT64_C(0x9e3779b97f4a7c15);
    quint64 value = state;
    value = (value ^ (value >> 30)) * Q_UINT64_C(0xbf58476d1ce4e5b9);
    value = (value ^ (value >> 27)) * Q_UINT64_C(0x94d049bb133111eb);
    return value ^ (value >> 31);
}

} // namespace

QByteArray DiskTestData::image1440(quint64 patternSeed)
{
    constexpr int sectorCount = Cylinders * Heads * SectorsPerTrack;
    const QByteArray marker("GREASEGUI-TEST-V2");
    QByteArray image(ImageBytes, char(0));

    for (int logicalSector = 0; logicalSector < sectorCount; ++logicalSector) {
        const int base = logicalSector * BytesPerSector;
        const int cylinder = logicalSector / (Heads * SectorsPerTrack);
        const int withinCylinder = logicalSector % (Heads * SectorsPerTrack);
        const int head = withinCylinder / SectorsPerTrack;
        const int sector = withinCylinder % SectorsPerTrack + 1;

        image.replace(base, marker.size(), marker);
        putLittleEndian32(image, base + marker.size(), quint32(logicalSector));
        const int coordinateOffset = base + marker.size() + 4;
        image[coordinateOffset] = char(cylinder);
        image[coordinateOffset + 1] = char(head);
        image[coordinateOffset + 2] = char(sector);
        const int seedOffset = coordinateOffset + 3;
        putLittleEndian64(image, seedOffset, patternSeed);

        quint64 state = patternSeed
            ^ (Q_UINT64_C(0xd1b54a32d192ed03) * quint64(logicalSector + 1));
        quint64 randomWord = 0;
        for (int offset = seedOffset + 8 - base; offset < BytesPerSector; ++offset) {
            const int byteInWord = offset % 8;
            if (byteInWord == 0)
                randomWord = nextSplitMix64(state);
            image[base + offset] = char(randomWord >> (byteInWord * 8));
        }
    }
    return image;
}

QByteArray DiskTestData::sha256(const QByteArray &image)
{
    return QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex();
}
