// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

class DiskTestData final
{
public:
    static constexpr int BytesPerSector = 512;
    static constexpr int SectorsPerTrack = 18;
    static constexpr int Heads = 2;
    static constexpr int Cylinders = 80;
    static constexpr int ImageBytes = BytesPerSector * SectorsPerTrack * Heads * Cylinders;

    static QByteArray image1440(quint64 patternSeed);
    static QByteArray sha256(const QByteArray &image);
};
