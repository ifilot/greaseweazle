// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dfuseimage.h"

#include <QRegularExpression>
#include <QMap>

#include <zlib.h>

#include <limits>
#include <stdexcept>

namespace {

constexpr quint16 At32VendorId = 0x2e3c;
constexpr quint16 DfuProductId = 0xdf11;
constexpr qsizetype MaximumArchiveBytes = 32 * 1024 * 1024;
constexpr qsizetype MaximumImageBytes = 4 * 1024 * 1024;

[[noreturn]] void fail(const QString &message)
{
    throw std::runtime_error(message.toStdString());
}

void require(bool condition, const QString &message)
{
    if (!condition)
        fail(message);
}

quint16 le16(const QByteArray &data, qsizetype offset)
{
    require(offset >= 0 && offset + 2 <= data.size(), QStringLiteral("Truncated binary data"));
    return quint16(quint8(data[offset])) | (quint16(quint8(data[offset + 1])) << 8);
}

quint32 le32(const QByteArray &data, qsizetype offset)
{
    require(offset >= 0 && offset + 4 <= data.size(), QStringLiteral("Truncated binary data"));
    return quint32(quint8(data[offset]))
        | (quint32(quint8(data[offset + 1])) << 8)
        | (quint32(quint8(data[offset + 2])) << 16)
        | (quint32(quint8(data[offset + 3])) << 24);
}

quint32 invertedCrc32(const QByteArray &data, qsizetype length)
{
    const auto *bytes = reinterpret_cast<const Bytef *>(data.constData());
    const uLong standard = crc32(0L, bytes, uInt(length));
    return ~quint32(standard);
}

QByteArray inflateRaw(const QByteArray &compressed, qsizetype expectedSize)
{
    require(expectedSize >= 0 && expectedSize <= MaximumImageBytes,
            QStringLiteral("Firmware image is unreasonably large"));
    QByteArray output(expectedSize, Qt::Uninitialized);
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(compressed.constData()));
    stream.avail_in = uInt(compressed.size());
    stream.next_out = reinterpret_cast<Bytef *>(output.data());
    stream.avail_out = uInt(output.size());
    require(inflateInit2(&stream, -MAX_WBITS) == Z_OK,
            QStringLiteral("Could not initialise ZIP decompression"));
    const int result = inflate(&stream, Z_FINISH);
    const bool valid = result == Z_STREAM_END
        && stream.total_out == uLong(expectedSize)
        && stream.total_in == uLong(compressed.size());
    inflateEnd(&stream);
    require(valid, QStringLiteral("The firmware ZIP contains invalid compressed data"));
    return output;
}

} // namespace

DfuSeImage DfuSeImageParser::parse(const QByteArray &data)
{
    require(data.size() >= 11 + 274 + 8 + 16, QStringLiteral("DFU image is too small"));

    const qsizetype suffix = data.size() - 16;
    require(data.mid(suffix + 8, 3) == QByteArrayLiteral("UFD") && quint8(data[suffix + 11]) == 16,
            QStringLiteral("DFU image has no valid suffix"));
    const quint32 expectedCrc = le32(data, suffix + 12);
    require(invertedCrc32(data, data.size() - 4) == expectedCrc,
            QStringLiteral("DFU image failed its CRC check"));

    DfuSeImage image;
    image.deviceVersion = le16(data, suffix);
    image.productId = le16(data, suffix + 2);
    image.vendorId = le16(data, suffix + 4);
    image.dfuVersion = le16(data, suffix + 6);
    require(image.vendorId == At32VendorId && image.productId == DfuProductId,
            QStringLiteral("DFU image is not for the AT32 bootloader (expected 2e3c:df11)"));
    require(image.dfuVersion == 0x011a,
            QStringLiteral("Unsupported DfuSe image version"));

    require(data.left(5) == QByteArrayLiteral("DfuSe") && quint8(data[5]) == 1,
            QStringLiteral("Invalid DfuSe file header"));
    require(le32(data, 6) == quint32(data.size() - 16),
            QStringLiteral("DfuSe file length does not match its header"));
    const int targets = quint8(data[10]);
    require(targets >= 1 && targets <= 8, QStringLiteral("Invalid DfuSe target count"));

    qsizetype cursor = 11;
    for (int target = 0; target < targets; ++target) {
        require(cursor + 274 <= suffix, QStringLiteral("Truncated DfuSe target header"));
        require(data.mid(cursor, 6) == QByteArrayLiteral("Target"),
                QStringLiteral("Invalid DfuSe target signature"));
        const int alternate = quint8(data[cursor + 6]);
        const quint32 targetSize = le32(data, cursor + 266);
        const quint32 elementCount = le32(data, cursor + 270);
        require(elementCount >= 1 && elementCount <= 64,
                QStringLiteral("Invalid DfuSe element count"));
        cursor += 274;
        const qsizetype targetStart = cursor;

        for (quint32 element = 0; element < elementCount; ++element) {
            require(cursor + 8 <= suffix, QStringLiteral("Truncated DfuSe element header"));
            const quint32 address = le32(data, cursor);
            const quint32 size = le32(data, cursor + 4);
            cursor += 8;
            require(size > 0 && size <= quint32(MaximumImageBytes),
                    QStringLiteral("Invalid DfuSe element size"));
            require(cursor + qsizetype(size) <= suffix,
                    QStringLiteral("DfuSe element extends beyond the file"));
            require(address >= 0x08000000u && address < 0x09000000u
                        && quint64(address) + size <= 0x09000000ull,
                    QStringLiteral("DFU image contains an address outside MCU flash"));
            image.elements.append({alternate, address, data.mid(cursor, size)});
            image.payloadBytes += size;
            cursor += size;
        }
        require(cursor - targetStart == targetSize,
                QStringLiteral("DfuSe target length does not match its header"));
    }
    require(cursor == suffix, QStringLiteral("Unexpected trailing data in DfuSe image"));
    require(!image.elements.isEmpty() && image.payloadBytes <= MaximumImageBytes,
            QStringLiteral("Invalid total firmware size"));
    return image;
}

DfuSeImage DfuSeImageParser::parseIntelHex(const QByteArray &data)
{
    require(!data.isEmpty() && data.size() <= MaximumImageBytes,
            QStringLiteral("Intel HEX firmware has an invalid size"));
    auto nibble = [](char value) -> int {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        return -1;
    };
    auto decode = [&](const QByteArray &text, int lineNumber) {
        require((text.size() & 1) == 0, QStringLiteral("Odd-length Intel HEX record on line %1").arg(lineNumber));
        QByteArray decoded(text.size() / 2, Qt::Uninitialized);
        for (int index = 0; index < decoded.size(); ++index) {
            const int high = nibble(text[index * 2]);
            const int low = nibble(text[index * 2 + 1]);
            require(high >= 0 && low >= 0,
                    QStringLiteral("Invalid hexadecimal digit on Intel HEX line %1").arg(lineNumber));
            decoded[index] = char((high << 4) | low);
        }
        return decoded;
    };

    QMap<quint32, QByteArray> records;
    quint32 base = 0;
    qsizetype total = 0;
    bool eof = false;
    const QList<QByteArray> lines = data.split('\n');
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        QByteArray line = lines[lineIndex].trimmed();
        if (line.isEmpty())
            continue;
        const int lineNumber = lineIndex + 1;
        require(!eof, QStringLiteral("Data found after Intel HEX end record"));
        require(line.startsWith(':') && line.size() >= 11,
                QStringLiteral("Invalid Intel HEX record on line %1").arg(lineNumber));
        const QByteArray record = decode(line.mid(1), lineNumber);
        const int count = quint8(record[0]);
        require(record.size() == count + 5,
                QStringLiteral("Intel HEX byte count mismatch on line %1").arg(lineNumber));
        int checksum = 0;
        for (char byte : record)
            checksum = (checksum + quint8(byte)) & 0xff;
        require(checksum == 0, QStringLiteral("Intel HEX checksum failed on line %1").arg(lineNumber));
        const quint16 offset = (quint16(quint8(record[1])) << 8) | quint8(record[2]);
        const quint8 type = quint8(record[3]);
        const QByteArray payload = record.mid(4, count);
        switch (type) {
        case 0x00: {
            require(count > 0, QStringLiteral("Empty Intel HEX data record"));
            const quint64 address64 = quint64(base) + offset;
            require(address64 >= 0x08000000ull && address64 + count <= 0x09000000ull,
                    QStringLiteral("Intel HEX contains an address outside MCU flash"));
            const quint32 address = quint32(address64);
            require(!records.contains(address), QStringLiteral("Duplicate Intel HEX record address"));
            records.insert(address, payload);
            total += count;
            require(total <= MaximumImageBytes, QStringLiteral("Intel HEX firmware is unreasonably large"));
            break;
        }
        case 0x01:
            require(count == 0 && offset == 0, QStringLiteral("Invalid Intel HEX end record"));
            eof = true;
            break;
        case 0x02:
            require(count == 2 && offset == 0, QStringLiteral("Invalid Intel HEX segment-address record"));
            base = quint32((quint16(quint8(payload[0])) << 8) | quint8(payload[1])) << 4;
            break;
        case 0x04:
            require(count == 2 && offset == 0, QStringLiteral("Invalid Intel HEX linear-address record"));
            base = quint32((quint16(quint8(payload[0])) << 8) | quint8(payload[1])) << 16;
            break;
        case 0x03:
        case 0x05:
            require(count == 4 && offset == 0, QStringLiteral("Invalid Intel HEX start-address record"));
            break;
        default:
            fail(QStringLiteral("Unsupported Intel HEX record type %1").arg(type));
        }
    }
    require(eof && !records.isEmpty(), QStringLiteral("Intel HEX firmware is incomplete"));

    DfuSeImage image;
    image.vendorId = At32VendorId;
    image.productId = DfuProductId;
    image.dfuVersion = 0x011a;
    for (auto iterator = records.cbegin(); iterator != records.cend(); ++iterator) {
        const quint32 address = iterator.key();
        if (!image.elements.isEmpty()) {
            DfuSeElement &previous = image.elements.last();
            const quint64 previousEnd = quint64(previous.address) + previous.data.size();
            require(address >= previousEnd, QStringLiteral("Overlapping Intel HEX data records"));
            if (address == previousEnd) {
                previous.data += iterator.value();
                image.payloadBytes += iterator.value().size();
                continue;
            }
        }
        image.elements.append({0, address, iterator.value()});
        image.payloadBytes += iterator.value().size();
    }
    return image;
}

QByteArray DfuSeImageParser::extractAt32Image(const QByteArray &releaseZip, QString *archivePath)
{
    require(!releaseZip.isEmpty() && releaseZip.size() <= MaximumArchiveBytes,
            QStringLiteral("Firmware release archive has an invalid size"));

    const QByteArray eocdSignature = QByteArray::fromHex("504b0506");
    const qsizetype searchStart = std::max<qsizetype>(0, releaseZip.size() - 65557);
    qsizetype eocd = -1;
    for (qsizetype candidate = releaseZip.lastIndexOf(eocdSignature);
         candidate >= searchStart;
         candidate = releaseZip.lastIndexOf(eocdSignature, candidate - 1)) {
        if (candidate + 22 <= releaseZip.size()
            && candidate + 22 + le16(releaseZip, candidate + 20) == releaseZip.size()) {
            eocd = candidate;
            break;
        }
        if (candidate == 0)
            break;
    }
    require(eocd >= searchStart && eocd + 22 <= releaseZip.size(),
            QStringLiteral("Firmware download is not a valid ZIP archive"));
    require(le16(releaseZip, eocd + 4) == 0 && le16(releaseZip, eocd + 6) == 0,
            QStringLiteral("Multi-part ZIP archives are not supported"));
    const quint16 entries = le16(releaseZip, eocd + 10);
    const quint32 directorySize = le32(releaseZip, eocd + 12);
    const quint32 directoryOffset = le32(releaseZip, eocd + 16);
    require(entries > 0 && entries <= 1024
                && quint64(directoryOffset) + directorySize <= quint64(eocd),
            QStringLiteral("Invalid ZIP central directory"));

    const QRegularExpression wanted(
        QStringLiteral("^[^/]+/(?:dfu|hex)/greaseweazle-(?:firmware-)?at32f4-[^/]+\\.(dfu|hex)$"),
        QRegularExpression::CaseInsensitiveOption);
    QByteArray dfuResult;
    QByteArray hexResult;
    QString dfuPath;
    QString hexPath;
    qsizetype cursor = directoryOffset;
    for (quint16 entry = 0; entry < entries; ++entry) {
        require(cursor + 46 <= releaseZip.size() && le32(releaseZip, cursor) == 0x02014b50u,
                QStringLiteral("Invalid ZIP directory entry"));
        const quint16 flags = le16(releaseZip, cursor + 8);
        const quint16 method = le16(releaseZip, cursor + 10);
        const quint32 crc = le32(releaseZip, cursor + 16);
        const quint32 compressedSize = le32(releaseZip, cursor + 20);
        const quint32 uncompressedSize = le32(releaseZip, cursor + 24);
        const quint16 nameLength = le16(releaseZip, cursor + 28);
        const quint16 extraLength = le16(releaseZip, cursor + 30);
        const quint16 commentLength = le16(releaseZip, cursor + 32);
        const quint32 localOffset = le32(releaseZip, cursor + 42);
        const qsizetype next = cursor + 46 + nameLength + extraLength + commentLength;
        require(next <= releaseZip.size(), QStringLiteral("Truncated ZIP directory entry"));
        const QString name = QString::fromUtf8(releaseZip.mid(cursor + 46, nameLength));
        cursor = next;
        const auto wantedMatch = wanted.match(name);
        if (!wantedMatch.hasMatch())
            continue;
        const bool isDfu = wantedMatch.captured(1).compare(QStringLiteral("dfu"), Qt::CaseInsensitive) == 0;
        require(isDfu ? dfuResult.isEmpty() : hexResult.isEmpty(),
                QStringLiteral("Release archive contains multiple AT32 firmware images of one type"));
        require((flags & 1) == 0 && (method == 0 || method == 8),
                QStringLiteral("AT32 firmware uses an unsupported ZIP encoding"));
        require(uncompressedSize > 0 && uncompressedSize <= quint32(MaximumImageBytes)
                    && compressedSize <= quint32(MaximumArchiveBytes),
                QStringLiteral("AT32 firmware entry has an invalid size"));
        require(quint64(localOffset) + 30 <= quint64(releaseZip.size())
                    && le32(releaseZip, localOffset) == 0x04034b50u,
                QStringLiteral("Invalid ZIP local header"));
        const quint16 localNameLength = le16(releaseZip, localOffset + 26);
        const quint16 localExtraLength = le16(releaseZip, localOffset + 28);
        const quint64 dataOffset = quint64(localOffset) + 30 + localNameLength + localExtraLength;
        require(dataOffset + compressedSize <= quint64(releaseZip.size()),
                QStringLiteral("Truncated firmware in ZIP archive"));
        const QByteArray compressed = releaseZip.mid(qsizetype(dataOffset), compressedSize);
        QByteArray result = method == 0 ? compressed : inflateRaw(compressed, uncompressedSize);
        require(result.size() == uncompressedSize
                    && quint32(crc32(0L, reinterpret_cast<const Bytef *>(result.constData()),
                                     uInt(result.size()))) == crc,
                QStringLiteral("Firmware entry failed its ZIP CRC check"));
        if (isDfu) {
            dfuResult = std::move(result);
            dfuPath = name;
        } else {
            hexResult = std::move(result);
            hexPath = name;
        }
    }
    require(cursor == qsizetype(directoryOffset) + directorySize,
            QStringLiteral("ZIP central-directory length mismatch"));
    require(!dfuResult.isEmpty() || !hexResult.isEmpty(),
            QStringLiteral("Release archive contains no AT32F4 firmware image"));
    const bool useDfu = !dfuResult.isEmpty();
    const QByteArray &result = useDfu ? dfuResult : hexResult;
    const QString &resultPath = useDfu ? dfuPath : hexPath;
    if (useDfu)
        parse(result);
    else
        parseIntelHex(result);
    if (archivePath)
        *archivePath = resultPath;
    return result;
}
