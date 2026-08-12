// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "flux.h"

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QVector>

struct TrackAddress {
    int cylinder = 0;
    int head = 0;
};

struct DiskGeometry {
    enum Encoding { RawScp, IbmMfm, AmigaDos } encoding = RawScp;
    QString id;
    int cylinders = 82;
    int heads = 2;
    int sectors = 0;
    int bytesPerSector = 512;
    int dataRateKbps = 250;
    int rpm = 300;
    int gap3 = 84;
    bool indexAddressMark = true;
    int cylinderSkew = 0;
    int headSkew = 0;

    int trackBytes() const { return sectors * bytesPerSector; }
    int imageBytes() const { return cylinders * heads * trackBytes(); }
    double timePerRevolution() const { return 60.0 / rpm; }
};

class DiskFormats final
{
public:
    static DiskGeometry geometry(const QString &format, const QString &fileName,
                                 qsizetype fileSize = -1);
    static QVector<TrackAddress> tracks(const DiskGeometry &geometry,
                                        const QString &trackSpec);
    static FluxTrack cueAtIndex(FluxTrack flux, int revolutions = -1);
    static QByteArray encodeSectorTrack(const DiskGeometry &geometry, int cylinder,
                                        int head, const QByteArray &sectorData,
                                        quint32 deviceFrequency, quint32 driveTicksPerRev);
    static QByteArray decodeSectorTrack(const DiskGeometry &geometry, int cylinder,
                                        int head, const FluxTrack &flux,
                                        QString *diagnostic = nullptr);
    static QVector<quint32> bytesToFlux(const QByteArray &rawBits,
                                       quint32 ticksPerRevolution);
};

class ScpImage final
{
public:
    void addTrack(int cylinder, int head, const FluxTrack &flux, int revolutions = 2);
    FluxTrack track(int cylinder, int head) const;
    bool hasTrack(int cylinder, int head) const;
    QByteArray serialize() const;
    static ScpImage parse(const QByteArray &data);

private:
    struct Track { QVector<quint32> index; QVector<quint32> flux; };
    QMap<int, Track> m_tracks;
    int m_revolutions = 0;
};
