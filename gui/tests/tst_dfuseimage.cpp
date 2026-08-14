// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dfuseimage.h"
#include "at32dfudescriptor.h"
#include "at32dfuflasher.h"

#include <QtTest>

#include <QFile>

#include <zlib.h>

namespace {

void appendLe16(QByteArray &data, quint16 value)
{
    data.append(char(value & 0xff));
    data.append(char(value >> 8));
}

void appendLe32(QByteArray &data, quint32 value)
{
    for (int byte = 0; byte < 4; ++byte)
        data.append(char((value >> (byte * 8)) & 0xff));
}

void putLe32(QByteArray &data, int offset, quint32 value)
{
    for (int byte = 0; byte < 4; ++byte)
        data[offset + byte] = char((value >> (byte * 8)) & 0xff);
}

QByteArray validDfu(quint32 address = 0x08000000)
{
    QByteArray payload(4096, Qt::Uninitialized);
    for (int index = 0; index < payload.size(); ++index)
        payload[index] = char((index * 37 + 11) & 0xff);

    QByteArray target(274, char(0));
    target.replace(0, 6, QByteArrayLiteral("Target"));
    target[6] = 0;
    const quint32 targetSize = 8 + quint32(payload.size());
    putLe32(target, 266, targetSize);
    putLe32(target, 270, 1);
    appendLe32(target, address);
    appendLe32(target, quint32(payload.size()));
    target += payload;

    QByteArray image = QByteArrayLiteral("DfuSe");
    image.append(char(1));
    appendLe32(image, quint32(11 + target.size()));
    image.append(char(1));
    image += target;
    appendLe16(image, 0);
    appendLe16(image, 0xdf11);
    appendLe16(image, 0x2e3c);
    appendLe16(image, 0x011a);
    image += QByteArrayLiteral("UFD");
    image.append(char(16));
    const quint32 crc = ~quint32(crc32(
        0L, reinterpret_cast<const Bytef *>(image.constData()), uInt(image.size())));
    appendLe32(image, crc);
    return image;
}

QByteArray storedZip(const QString &path, const QByteArray &contents)
{
    const QByteArray name = path.toUtf8();
    const quint32 crc = quint32(crc32(
        0L, reinterpret_cast<const Bytef *>(contents.constData()), uInt(contents.size())));
    QByteArray zip;
    appendLe32(zip, 0x04034b50);
    appendLe16(zip, 20);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe32(zip, crc);
    appendLe32(zip, quint32(contents.size()));
    appendLe32(zip, quint32(contents.size()));
    appendLe16(zip, quint16(name.size()));
    appendLe16(zip, 0);
    zip += name;
    zip += contents;
    const quint32 directoryOffset = quint32(zip.size());
    appendLe32(zip, 0x02014b50);
    appendLe16(zip, 20);
    appendLe16(zip, 20);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe32(zip, crc);
    appendLe32(zip, quint32(contents.size()));
    appendLe32(zip, quint32(contents.size()));
    appendLe16(zip, quint16(name.size()));
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe32(zip, 0);
    appendLe32(zip, 0);
    zip += name;
    const quint32 directorySize = quint32(zip.size()) - directoryOffset;
    appendLe32(zip, 0x06054b50);
    appendLe16(zip, 0);
    appendLe16(zip, 0);
    appendLe16(zip, 1);
    appendLe16(zip, 1);
    appendLe32(zip, directorySize);
    appendLe32(zip, directoryOffset);
    appendLe16(zip, 0);
    return zip;
}

QByteArray at32Configuration(bool sharedFunctionalDescriptor = true)
{
    QByteArray data = QByteArray::fromHex(
        "090224000101008032"  // configuration
        "0904000000fe010204"  // interface 0, alt 0, internal-flash string 4
        "0904000100fe010205"  // interface 0, alt 1, option-byte string 5
    );
    if (sharedFunctionalDescriptor)
        data += QByteArray::fromHex("09210bff0000081a01"); // attributes 0x0b, 2048 bytes, DfuSe 1.1a
    return data;
}

} // namespace

class TestDfuSeImage final : public QObject
{
    Q_OBJECT

private slots:
    void parsesFunctionalDescriptorAfterMultipleAlternateSettings()
    {
        const At32DfuDescriptorInfo descriptor =
            At32DfuDescriptorParser::parse(at32Configuration());
        QCOMPARE(descriptor.interfaceNumber, quint8(0));
        QCOMPARE(descriptor.internalFlashString, quint8(4));
        QCOMPARE(descriptor.attributes, quint8(0x0b));
        QCOMPARE(descriptor.transferSize, quint16(2048));
        QCOMPARE(descriptor.protocolVersion, quint16(0x011a));
        QVERIFY(descriptor.diagnostic.contains(QStringLiteral("2048")));
    }

    void rejectsMissingFunctionalDescriptorWithSpecificError()
    {
        try {
            At32DfuDescriptorParser::parse(at32Configuration(false));
            QFAIL("Missing functional descriptor was accepted");
        } catch (const std::runtime_error &error) {
            QVERIFY(QString::fromUtf8(error.what()).contains(
                QStringLiteral("No DFU functional descriptor")));
        }
    }

    void probeAlwaysReturnsACompleteDiagnostic()
    {
        const At32DfuFlasher::ProbeResult result = At32DfuFlasher::probe();
        qInfo().noquote() << result.message << result.details;
        QVERIFY(!result.message.trimmed().isEmpty());
        QCOMPARE(result.ready(), result.status == At32DfuFlasher::ProbeStatus::Ready);
#ifndef Q_OS_WIN
        QCOMPARE(result.status, At32DfuFlasher::ProbeStatus::Unsupported);
        QVERIFY(!result.ready());
#else
        QVERIFY(result.status != At32DfuFlasher::ProbeStatus::Unsupported);
#endif
    }

    void parsesValidatedAt32Image()
    {
        const DfuSeImage image = DfuSeImageParser::parse(validDfu());
        QCOMPARE(image.vendorId, quint16(0x2e3c));
        QCOMPARE(image.productId, quint16(0xdf11));
        QCOMPARE(image.dfuVersion, quint16(0x011a));
        QCOMPARE(image.elements.size(), 1);
        QCOMPARE(image.elements.first().address, quint32(0x08000000));
        QCOMPARE(image.payloadBytes, qsizetype(4096));
    }

    void rejectsCorruptCrc()
    {
        QByteArray data = validDfu();
        data[300] = char(quint8(data[300]) ^ 0x80);
        QVERIFY_EXCEPTION_THROWN(DfuSeImageParser::parse(data), std::runtime_error);
    }

    void rejectsNonFlashAddress()
    {
        QVERIFY_EXCEPTION_THROWN(DfuSeImageParser::parse(validDfu(0x20000000)), std::runtime_error);
    }

    void parsesValidatedIntelHex()
    {
        const QByteArray hex = QByteArrayLiteral(
            ":020000040800F2\n"
            ":0400000001020304F2\n"
            ":00000001FF\n");
        const DfuSeImage image = DfuSeImageParser::parseIntelHex(hex);
        QCOMPARE(image.elements.size(), 1);
        QCOMPARE(image.elements.first().address, quint32(0x08000000));
        QCOMPARE(image.elements.first().data, QByteArray::fromHex("01020304"));
    }

    void rejectsIntelHexChecksumError()
    {
        const QByteArray hex = QByteArrayLiteral(
            ":020000040800F2\n"
            ":0400000001020304F3\n"
            ":00000001FF\n");
        QVERIFY_EXCEPTION_THROWN(DfuSeImageParser::parseIntelHex(hex), std::runtime_error);
    }

    void extractsNamedAt32ImageFromRelease()
    {
        const QByteArray dfu = validDfu();
        QString path;
        const QByteArray extracted = DfuSeImageParser::extractAt32Image(
            storedZip(QStringLiteral("greaseweazle-firmware-1.6/dfu/greaseweazle-at32f4-1.6.dfu"), dfu),
            &path);
        QCOMPARE(extracted, dfu);
        QCOMPARE(path, QStringLiteral("greaseweazle-firmware-1.6/dfu/greaseweazle-at32f4-1.6.dfu"));
    }

    void rejectsUnexpectedArchivePath()
    {
        QVERIFY_EXCEPTION_THROWN(
            DfuSeImageParser::extractAt32Image(storedZip(QStringLiteral("dfu/other.dfu"), validDfu())),
            std::runtime_error);
    }

    void validatesExternalReleaseIfProvided()
    {
        const QString path = qEnvironmentVariable("GREASEGUI_TEST_DFU_ZIP");
        if (path.isEmpty())
            QSKIP("GREASEGUI_TEST_DFU_ZIP is not set");
        QFile file(path);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        QString archivePath;
        const QByteArray dfu = DfuSeImageParser::extractAt32Image(file.readAll(), &archivePath);
        const DfuSeImage image = archivePath.endsWith(QStringLiteral(".hex"), Qt::CaseInsensitive)
            ? DfuSeImageParser::parseIntelHex(dfu) : DfuSeImageParser::parse(dfu);
        QVERIFY(archivePath.contains(QStringLiteral("at32f4")));
        QCOMPARE(image.vendorId, quint16(0x2e3c));
        QCOMPARE(image.productId, quint16(0xdf11));
        QVERIFY(image.payloadBytes > 0);
    }
};

QTEST_APPLESS_MAIN(TestDfuSeImage)

#include "tst_dfuseimage.moc"
