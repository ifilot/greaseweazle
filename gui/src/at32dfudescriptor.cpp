// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "at32dfudescriptor.h"

#include <QStringList>

#include <stdexcept>

namespace {

constexpr int InterfaceDescriptorType = 0x04;
constexpr int DfuFunctionalDescriptorType = 0x21;

quint16 readLe16(const QByteArray &data, int offset)
{
    return quint16(quint8(data[offset])) | (quint16(quint8(data[offset + 1])) << 8);
}

[[noreturn]] void fail(const QString &message)
{
    throw std::runtime_error(message.toStdString());
}

} // namespace

At32DfuDescriptorInfo At32DfuDescriptorParser::parse(const QByteArray &configuration)
{
    if (configuration.size() < 9)
        fail(QStringLiteral("AT32 returned a truncated USB configuration descriptor"));

    At32DfuDescriptorInfo result;
    QStringList interfaces;
    bool foundInternalFlash = false;
    bool foundFunctional = false;
    bool currentInterfaceIsDfu = false;

    for (int offset = 0; offset + 2 <= configuration.size();) {
        const int length = quint8(configuration[offset]);
        const int type = quint8(configuration[offset + 1]);
        if (length < 2 || offset + length > configuration.size())
            fail(QStringLiteral("AT32 returned malformed USB descriptors at byte %1").arg(offset));

        if (type == InterfaceDescriptorType && length >= 9) {
            const quint8 number = quint8(configuration[offset + 2]);
            const quint8 alternate = quint8(configuration[offset + 3]);
            const quint8 interfaceClass = quint8(configuration[offset + 5]);
            const quint8 subclass = quint8(configuration[offset + 6]);
            const quint8 protocol = quint8(configuration[offset + 7]);
            const quint8 stringIndex = quint8(configuration[offset + 8]);
            currentInterfaceIsDfu = interfaceClass == 0xfe && subclass == 1 && protocol == 2;
            interfaces.append(QStringLiteral("interface %1 alt %2: class %3/%4/%5, string %6")
                                  .arg(number).arg(alternate)
                                  .arg(interfaceClass, 2, 16, QLatin1Char('0'))
                                  .arg(subclass, 2, 16, QLatin1Char('0'))
                                  .arg(protocol, 2, 16, QLatin1Char('0'))
                                  .arg(stringIndex));
            if (currentInterfaceIsDfu && alternate == 0) {
                result.interfaceNumber = number;
                result.internalFlashString = stringIndex;
                foundInternalFlash = true;
            }
        } else if (type == DfuFunctionalDescriptorType && length >= 9
                   && currentInterfaceIsDfu) {
            const quint8 attributes = quint8(configuration[offset + 2]);
            const quint16 transferSize = readLe16(configuration, offset + 5);
            const quint16 version = readLe16(configuration, offset + 7);
            if (foundFunctional
                && (attributes != result.attributes || transferSize != result.transferSize
                    || version != result.protocolVersion))
                fail(QStringLiteral("AT32 reports inconsistent DFU functional descriptors"));
            result.attributes = attributes;
            result.transferSize = transferSize;
            result.protocolVersion = version;
            foundFunctional = true;
        }
        offset += length;
    }

    const QString interfaceDiagnostic = interfaces.isEmpty()
        ? QStringLiteral("no USB interface descriptors") : interfaces.join(QStringLiteral("; "));
    if (!foundInternalFlash) {
        fail(QStringLiteral("No DFU-mode alternate setting 0 was found (%1)")
                 .arg(interfaceDiagnostic));
    }
    if (!foundFunctional) {
        fail(QStringLiteral("No DFU functional descriptor was found (%1)")
                 .arg(interfaceDiagnostic));
    }
    if (!(result.attributes & 0x01))
        fail(QStringLiteral("AT32 DFU descriptor does not permit downloads (attributes 0x%1)")
                 .arg(result.attributes, 2, 16, QLatin1Char('0')));
    if (!(result.attributes & 0x02))
        fail(QStringLiteral("AT32 DFU descriptor does not permit read-back verification (attributes 0x%1)")
                 .arg(result.attributes, 2, 16, QLatin1Char('0')));
    if (result.transferSize == 0)
        fail(QStringLiteral("AT32 DFU descriptor reports a zero-byte transfer size"));
    if (result.internalFlashString == 0)
        fail(QStringLiteral("AT32 DFU alternate setting 0 has no flash-memory-map string"));

    result.diagnostic = QStringLiteral(
        "DFU descriptor: interface %1 alt 0, attributes 0x%2, transfer size %3, bcdDFU 0x%4")
                            .arg(result.interfaceNumber)
                            .arg(result.attributes, 2, 16, QLatin1Char('0'))
                            .arg(result.transferSize)
                            .arg(result.protocolVersion, 4, 16, QLatin1Char('0'));
    return result;
}
