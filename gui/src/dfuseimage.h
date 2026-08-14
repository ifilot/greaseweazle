// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

struct DfuSeElement {
    int alternateSetting = 0;
    quint32 address = 0;
    QByteArray data;
};

struct DfuSeImage {
    quint16 vendorId = 0;
    quint16 productId = 0;
    quint16 deviceVersion = 0;
    quint16 dfuVersion = 0;
    QVector<DfuSeElement> elements;
    qsizetype payloadBytes = 0;
};

class DfuSeImageParser final
{
public:
    static DfuSeImage parse(const QByteArray &data);
    static DfuSeImage parseIntelHex(const QByteArray &data);
    static QByteArray extractAt32Image(const QByteArray &releaseZip,
                                       QString *archivePath = nullptr);
};
