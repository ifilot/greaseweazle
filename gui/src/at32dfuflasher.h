// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "dfuseimage.h"

#include <QString>

#include <functional>

class At32DfuFlasher final
{
public:
    enum class ProbeStatus {
        Ready,
        NotFound,
        MultipleDevices,
        DriverUnavailable,
        IncompatibleDevice,
        Unsupported
    };

    struct ProbeResult {
        ProbeStatus status = ProbeStatus::Unsupported;
        QString message;
        QString details;

        bool ready() const { return status == ProbeStatus::Ready; }
    };

    using Log = std::function<void(const QString &)>;
    using Progress = std::function<void(qsizetype, qsizetype)>;

    static bool supported();
    static ProbeResult probe();
    static void flashAndVerify(const DfuSeImage &image, Log log = {}, Progress progress = {});
};
