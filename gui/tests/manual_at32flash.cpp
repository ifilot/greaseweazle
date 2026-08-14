// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "at32dfuflasher.h"
#include "dfuseimage.h"

#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>
#include <stdexcept>

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    QTextStream output(stdout);
    QTextStream error(stderr);
    const QStringList arguments = application.arguments();
    const bool stagedFirst4K = arguments.size() == 3
        && arguments.at(1) == QStringLiteral("--program-verify-first-4k")
        && arguments.at(2) == QStringLiteral("I-understand-this-modifies-the-connected-board");
    const bool stagedSecondRegion4K = arguments.size() == 3
        && arguments.at(1) == QStringLiteral("--program-verify-second-region-4k")
        && arguments.at(2) == QStringLiteral("I-understand-this-modifies-the-connected-board");
    const bool completeImage = arguments.size() == 3
        && arguments.at(1) == QStringLiteral("--erase-program-verify-main-flash")
        && arguments.at(2) == QStringLiteral("I-understand-this-modifies-the-connected-board");
    if (!stagedFirst4K && !stagedSecondRegion4K && !completeImage) {
        error << "Refusing to run without the explicit physical-acceptance confirmation.\n";
        return 2;
    }

    const QString archiveFile = qEnvironmentVariable("GREASEGUI_ACCEPTANCE_FIRMWARE_ZIP");
    if (archiveFile.isEmpty()) {
        error << "GREASEGUI_ACCEPTANCE_FIRMWARE_ZIP is not set.\n";
        return 2;
    }

    try {
        QFile archive(archiveFile);
        if (!archive.open(QIODevice::ReadOnly))
            throw std::runtime_error(archive.errorString().toStdString());
        QString archivePath;
        const QByteArray firmware = DfuSeImageParser::extractAt32Image(
            archive.readAll(), &archivePath);
        const QRegularExpression officialPath(QStringLiteral(
            "^greaseweazle-firmware-[0-9]+(?:\\.[0-9]+){1,2}/(?:dfu|hex)/"
            "greaseweazle-(?:firmware-)?at32f4-[0-9]+(?:\\.[0-9]+){1,2}\\.(?:dfu|hex)$"),
            QRegularExpression::CaseInsensitiveOption);
        if (!officialPath.match(archivePath).hasMatch())
            throw std::runtime_error("Archive does not contain an official versioned AT32F4 image path");
        DfuSeImage image = archivePath.endsWith(QStringLiteral(".hex"), Qt::CaseInsensitive)
            ? DfuSeImageParser::parseIntelHex(firmware)
            : DfuSeImageParser::parse(firmware);

        if (stagedFirst4K || stagedSecondRegion4K) {
            constexpr qsizetype stagedBytes = 4096;
            const quint32 expectedAddress = stagedFirst4K ? 0x08000000 : 0x08004000;
            auto selected = std::find_if(
                image.elements.cbegin(), image.elements.cend(),
                [expectedAddress](const DfuSeElement &element) {
                    return element.address == expectedAddress;
                });
            if (selected == image.elements.cend() || selected->data.size() < stagedBytes) {
                throw std::runtime_error(
                    QStringLiteral("Official image does not contain 4 KiB at 0x%1")
                        .arg(expectedAddress, 8, 16, QLatin1Char('0')).toStdString());
            }
            DfuSeElement staged = *selected;
            staged.data.truncate(stagedBytes);
            image.elements = {staged};
            image.payloadBytes = stagedBytes;
        }

        output << "Validated image: " << archivePath << '\n'
               << "Payload bytes: " << image.payloadBytes << '\n'
               << (stagedFirst4K
                       ? "Beginning staged first-4-KiB erase, programming, and full read-back verification.\n"
                       : stagedSecondRegion4K
                           ? "Beginning staged second-region 4-KiB erase, programming, and full read-back verification.\n"
                           : "Beginning main-flash page erase, programming, and full read-back verification.\n");
        output.flush();
        At32DfuFlasher::flashAndVerify(
            image,
            [&output](const QString &message) {
                output << message << '\n';
                output.flush();
            },
            [&output](qsizetype completed, qsizetype total) {
                output << "Progress: " << completed << '/' << total << '\n';
                output.flush();
            });
        output << "ACCEPTANCE FLASH VERIFIED\n";
        return 0;
    } catch (const std::exception &exception) {
        error << "ACCEPTANCE FLASH FAILED: " << exception.what() << '\n';
        return 1;
    }
}
