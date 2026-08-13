// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

struct At32DfuDescriptorInfo {
    quint8 interfaceNumber = 0;
    quint8 attributes = 0;
    quint16 transferSize = 0;
    quint16 protocolVersion = 0;
    quint8 internalFlashString = 0;
    QString diagnostic;
};

class At32DfuDescriptorParser final
{
public:
    static At32DfuDescriptorInfo parse(const QByteArray &configuration);
};
