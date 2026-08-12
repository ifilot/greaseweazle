// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QVector>

struct FluxTrack {
    QVector<quint32> indexTicks;
    QVector<quint32> fluxTicks;
    quint32 sampleFrequency = 0;
    bool indexCued = false;

    quint32 ticksPerRevolution() const
    {
        if (indexTicks.isEmpty())
            return 0;
        quint64 sum = 0;
        for (quint32 ticks : indexTicks)
            sum += ticks;
        return quint32(sum / quint64(indexTicks.size()));
    }
};
