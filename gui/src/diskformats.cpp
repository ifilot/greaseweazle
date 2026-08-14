// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskformats.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

QByteArray bytes(std::initializer_list<int> values)
{
    QByteArray data;
    for (int value : values) data.append(char(value));
    return data;
}

void appendLe32(QByteArray &data, quint32 value)
{
    for (int shift = 0; shift < 32; shift += 8)
        data.append(char((value >> shift) & 0xff));
}

void appendLe64(QByteArray &data, quint64 value)
{
    for (int shift = 0; shift < 64; shift += 8)
        data.append(char((value >> shift) & 0xff));
}

void appendBe16(QByteArray &data, quint16 value)
{
    data.append(char(value >> 8));
    data.append(char(value & 0xff));
}

quint32 readLe32(const QByteArray &data, int offset)
{
    if (offset < 0 || offset + 4 > data.size())
        throw std::runtime_error("Truncated image data");
    return quint32(quint8(data[offset]))
        | (quint32(quint8(data[offset + 1])) << 8)
        | (quint32(quint8(data[offset + 2])) << 16)
        | (quint32(quint8(data[offset + 3])) << 24);
}

quint16 crc16(const QByteArray &data)
{
    quint16 crc = 0xffff;
    for (quint8 byte : data) {
        crc ^= quint16(byte) << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x8000) ? quint16((crc << 1) ^ 0x1021) : quint16(crc << 1);
    }
    return crc;
}

QByteArray oddBitEncode(const QByteArray &data)
{
    QByteArray encoded;
    encoded.reserve(data.size() * 2);
    for (quint8 byte : data) {
        quint16 value = 0;
        for (int bit = 7; bit >= 0; --bit)
            value = quint16((value << 2) | ((byte >> bit) & 1));
        appendBe16(encoded, value);
    }
    return encoded;
}

QByteArray mfmFillClocks(const QByteArray &data)
{
    QByteArray encoded;
    encoded.reserve(data.size());
    quint16 previous = 0;
    for (quint8 byte : data) {
        previous = quint16((previous << 8) | byte);
        if ((byte & 0xaa) == 0)
            previous |= quint16(~((previous >> 1) | (previous << 1)) & 0xaaaa);
        encoded.append(char(previous & 0xff));
    }
    return encoded;
}

quint8 decodeOddBits(const QVector<quint8> &bits, int offset)
{
    quint8 value = 0;
    for (int bit = 0; bit < 8; ++bit)
        value = quint8((value << 1) | bits.value(offset + bit * 2 + 1));
    return value;
}

QByteArray packBits(const QVector<quint8> &bits, int offset, int count)
{
    QByteArray data((count + 7) / 8, char(0));
    for (int i = 0; i < count && offset + i < bits.size(); ++i) {
        if (bits[offset + i])
            data[i / 8] = char(quint8(data[i / 8]) | (0x80 >> (i % 8)));
    }
    return data;
}

bool bitsMatch(const QVector<quint8> &bits, int offset, const QByteArray &pattern)
{
    if (offset < 0 || offset + pattern.size() * 8 > bits.size())
        return false;
    for (int i = 0; i < pattern.size() * 8; ++i) {
        if (bits[offset + i] != ((quint8(pattern[i / 8]) >> (7 - i % 8)) & 1))
            return false;
    }
    return true;
}

QVector<quint8> fluxToBits(const FluxTrack &input, double expectedClock,
                           double expectedTimePerRev)
{
    FluxTrack flux = DiskFormats::cueAtIndex(input);
    const double ticksPerRev = flux.ticksPerRevolution();
    if (ticksPerRev <= 0 || flux.sampleFrequency == 0)
        throw std::runtime_error("Flux capture has no usable index timing");
    const double effectiveFrequency = ticksPerRev / expectedTimePerRev;
    double clock = expectedClock;
    const double centre = clock;
    const double minimum = clock * 0.90;
    const double maximum = clock * 1.10;
    double ticks = 0.0;
    QVector<quint8> bits;
    bits.reserve(int(flux.fluxTicks.size() * 3));
    for (quint32 interval : flux.fluxTicks) {
        ticks += interval / effectiveFrequency;
        if (ticks < clock / 2)
            continue;
        int zeros = 0;
        while (true) {
            ticks -= clock;
            if (ticks < clock / 2)
                break;
            ++zeros;
            bits.append(0);
        }
        bits.append(1);
        const double newTicks = ticks * 0.40;
        if (zeros <= 3)
            clock += ticks * 0.05;
        else
            clock += (centre - clock) * 0.05;
        clock = std::clamp(clock, minimum, maximum);
        ticks = newTicks;
    }
    return bits;
}

QByteArray amigaEncode(const QByteArray &data)
{
    QByteArray encoded;
    encoded.reserve(data.size() * 2);
    for (quint8 byte : data)
        encoded.append(char((byte >> 1) & 0x55));
    for (quint8 byte : data)
        encoded.append(char(byte & 0x55));
    return encoded;
}

QByteArray amigaDecode(const QByteArray &data)
{
    const int length = data.size() / 2;
    QByteArray decoded;
    decoded.reserve(length);
    for (int i = 0; i < length; ++i)
        decoded.append(char(((quint8(data[i]) << 1) & 0xaa) | (quint8(data[length + i]) & 0x55)));
    return decoded;
}

quint32 readBe32(const QByteArray &data, int offset)
{
    return (quint32(quint8(data[offset])) << 24)
        | (quint32(quint8(data[offset + 1])) << 16)
        | (quint32(quint8(data[offset + 2])) << 8)
        | quint8(data[offset + 3]);
}

void appendBe32(QByteArray &data, quint32 value)
{
    data.append(char(value >> 24)); data.append(char(value >> 16));
    data.append(char(value >> 8)); data.append(char(value));
}

quint32 amigaChecksum(const QByteArray &data)
{
    quint32 checksum = 0;
    for (int i = 0; i + 3 < data.size(); i += 4)
        checksum ^= readBe32(data, i);
    return (checksum ^ (checksum >> 1)) & 0x55555555;
}

QVector<int> parseSet(const QString &text, int maximum)
{
    QVector<int> values;
    for (const QString &item : text.split(',', Qt::SkipEmptyParts)) {
        const QStringList bounds = item.split('-');
        bool ok1 = false, ok2 = false;
        const int first = bounds[0].toInt(&ok1);
        const int last = bounds.size() == 1 ? first : bounds[1].toInt(&ok2);
        if (bounds.size() == 1) ok2 = ok1;
        if (!ok1 || !ok2 || first < 0 || last < first || last >= maximum)
            throw std::runtime_error("Invalid track range");
        for (int value = first; value <= last; ++value)
            if (!values.contains(value)) values.append(value);
    }
    std::sort(values.begin(), values.end());
    return values;
}

QVector<int> sectorOrder(int sectors, int cylinder, int head, int cskew, int hskew)
{
    QVector<int> order(sectors, -1);
    int position = sectors ? (cylinder * cskew + head * hskew) % sectors : 0;
    for (int sector = 0; sector < sectors; ++sector) {
        while (order[position] != -1)
            position = (position + 1) % sectors;
        order[position] = sector;
        position = (position + 1) % sectors;
    }
    return order;
}

} // namespace

DiskGeometry DiskFormats::geometry(const QString &format, const QString &fileName, qsizetype fileSize)
{
    QString id = format.trimmed().toLower();
    const QString extension = QFileInfo(fileName).suffix().toLower();
    if (id.isEmpty()) {
        if (extension == QStringLiteral("scp")) id = QStringLiteral("scp");
        else if (extension == QStringLiteral("adf")) id = QStringLiteral("amiga.amigados");
        else if (extension == QStringLiteral("st")) id = QStringLiteral("atarist.720");
        else if (fileSize == 1474560) id = QStringLiteral("ibm.1440");
        else if (fileSize == 1228800) id = QStringLiteral("ibm.1200");
        else if (fileSize == 737280) id = QStringLiteral("ibm.720");
        else if (fileSize == 368640) id = QStringLiteral("ibm.360");
        else throw std::runtime_error("Select a disk format; it cannot be inferred from this file");
    }
    if (id == QStringLiteral("scp") || id == QStringLiteral("__scp__"))
        return {DiskGeometry::RawScp, QStringLiteral("scp"), 82, 2};
    if (id == QStringLiteral("amiga.amigados"))
        return {DiskGeometry::AmigaDos, id, 80, 2, 11, 512, 250, 300, 0, false};
    if (id == QStringLiteral("atarist.720"))
        return {DiskGeometry::IbmMfm, id, 80, 2, 9, 512, 250, 300, 84, false, 4, 2};
    if (id == QStringLiteral("ibm.1440"))
        return {DiskGeometry::IbmMfm, id, 80, 2, 18, 512, 500, 300, 108, true};
    if (id == QStringLiteral("ibm.720"))
        return {DiskGeometry::IbmMfm, id, 80, 2, 9, 512, 250, 300, 84, true};
    if (id == QStringLiteral("ibm.1200"))
        return {DiskGeometry::IbmMfm, id, 80, 2, 15, 512, 500, 360, 84, true};
    if (id == QStringLiteral("ibm.360"))
        return {DiskGeometry::IbmMfm, id, 40, 2, 9, 512, 250, 300, 84, true};
    throw std::runtime_error(QStringLiteral("Unsupported native disk format: %1").arg(id).toStdString());
}

QVector<TrackAddress> DiskFormats::tracks(const DiskGeometry &geometry, const QString &trackSpec)
{
    QVector<int> cylinders, heads;
    for (int value = 0; value < geometry.cylinders; ++value) cylinders.append(value);
    for (int value = 0; value < geometry.heads; ++value) heads.append(value);
    const QString spec = trackSpec.trimmed();
    if (!spec.isEmpty()) {
        for (const QString &part : spec.split(':', Qt::SkipEmptyParts)) {
            if (part.startsWith(QStringLiteral("c="))) cylinders = parseSet(part.mid(2), geometry.cylinders);
            else if (part.startsWith(QStringLiteral("h="))) heads = parseSet(part.mid(2), geometry.heads);
            else throw std::runtime_error("Only c= and h= are supported in track ranges");
        }
    }
    QVector<TrackAddress> result;
    for (int cylinder : cylinders)
        for (int head : heads)
            result.append({cylinder, head});
    return result;
}

FluxTrack DiskFormats::cueAtIndex(FluxTrack flux, int revolutions)
{
    if (!flux.indexCued) {
        if (flux.indexTicks.size() < 2)
            throw std::runtime_error("Not enough index pulses to align flux capture");
        qint64 remaining = flux.indexTicks[0];
        int position = 0;
        for (; position < flux.fluxTicks.size(); ++position) {
            remaining -= flux.fluxTicks[position];
            if (remaining < 0)
                break;
        }
        QVector<quint32> aligned;
        if (remaining < 0)
            aligned.append(quint32(-remaining));
        for (int i = position + 1; i < flux.fluxTicks.size(); ++i)
            aligned.append(flux.fluxTicks[i]);
        flux.fluxTicks = aligned;
        flux.indexTicks.removeFirst();
        flux.indexCued = true;
    }
    if (revolutions > 0 && flux.indexTicks.size() > revolutions) {
        flux.indexTicks.resize(revolutions);
        quint64 duration = 0;
        for (quint32 ticks : flux.indexTicks) duration += ticks;
        quint64 elapsed = 0;
        int count = 0;
        while (count < flux.fluxTicks.size() && elapsed + flux.fluxTicks[count] <= duration)
            elapsed += flux.fluxTicks[count++];
        flux.fluxTicks.resize(count);
    }
    return flux;
}

QByteArray DiskFormats::encodeSectorTrack(const DiskGeometry &geometry, int cylinder,
                                          int head, const QByteArray &sectorData,
                                          quint32, quint32 driveTicksPerRev)
{
    if (sectorData.size() != geometry.trackBytes())
        throw std::runtime_error("Sector-image track has the wrong size");

    QByteArray raw;
    if (geometry.encoding == DiskGeometry::AmigaDos) {
        raw += QByteArray(128 * (geometry.sectors / 11) * 2, char(0));
        for (int sector = 0; sector < geometry.sectors; ++sector) {
            const QByteArray header = bytes({0xff, cylinder * 2 + head, sector,
                                             geometry.sectors - sector});
            const QByteArray label(16, char(0));
            const QByteArray data = sectorData.mid(sector * 512, 512);
            raw += QByteArray::fromHex("44894489");
            raw += amigaEncode(header);
            raw += amigaEncode(label);
            QByteArray sum; appendBe32(sum, amigaChecksum(header + label)); raw += amigaEncode(sum);
            sum.clear(); appendBe32(sum, amigaChecksum(data)); raw += amigaEncode(sum);
            raw += amigaEncode(data);
            raw += amigaEncode(QByteArray(2, char(0)));
        }
        const double clock = 14.0 / 7093790.0;
        const int rawBytes = int(std::ceil(geometry.timePerRevolution() / clock / 8.0));
        raw.resize(rawBytes, char(0));
        raw = mfmFillClocks(raw);
    } else {
        const int gap4a = 80, gap1 = 50, gap2 = 22, presync = 12;
        raw += oddBitEncode(QByteArray(gap4a, char(0x4e)));
        if (geometry.indexAddressMark) {
            raw += oddBitEncode(QByteArray(presync, char(0)));
            raw += QByteArray::fromHex("522452245224");
            raw += oddBitEncode(QByteArray(1, char(0xfc)));
            raw += oddBitEncode(QByteArray(gap1, char(0x4e)));
        }
        const QVector<int> order = sectorOrder(geometry.sectors, cylinder, head,
                                               geometry.cylinderSkew, geometry.headSkew);
        for (int logical : order) {
            raw += oddBitEncode(QByteArray(presync, char(0)));
            raw += QByteArray::fromHex("448944894489");
            QByteArray id = bytes({0xa1, 0xa1, 0xa1, 0xfe, cylinder, head, logical + 1, 2});
            const quint16 idCrc = crc16(id);
            QByteArray idBody = id.mid(3); appendBe16(idBody, idCrc);
            raw += oddBitEncode(idBody);
            raw += oddBitEncode(QByteArray(gap2, char(0x4e)));
            raw += oddBitEncode(QByteArray(presync, char(0)));
            raw += QByteArray::fromHex("448944894489");
            const QByteArray payload = sectorData.mid(logical * 512, 512);
            QByteArray block = bytes({0xa1, 0xa1, 0xa1, 0xfb});
            block += payload;
            const quint16 dataCrc = crc16(block);
            QByteArray body = bytes({0xfb}); body += payload; appendBe16(body, dataCrc);
            raw += oddBitEncode(body);
            raw += oddBitEncode(QByteArray(geometry.gap3, char(0x4e)));
        }
        const int targetBits = geometry.dataRateKbps * 400 * 300 / geometry.rpm;
        const int targetBytes = (targetBits + 7) / 8;
        if (raw.size() < targetBytes)
            raw += oddBitEncode(QByteArray((targetBytes - raw.size()) / 2, char(0x4e)));
        raw.resize(targetBytes, char(0));
        raw = mfmFillClocks(raw);
    }
    Q_UNUSED(driveTicksPerRev);
    return raw;
}

QVector<quint32> DiskFormats::bytesToFlux(const QByteArray &rawBits, quint32 ticksPerRevolution)
{
    QVector<quint32> flux;
    double elapsed = 0, remainder = 0;
    const double cellTicks = double(ticksPerRevolution) / (rawBits.size() * 8);
    for (quint8 byte : rawBits) {
        for (int bit = 7; bit >= 0; --bit) {
            elapsed += cellTicks;
            if ((byte >> bit) & 1) {
                const double value = elapsed + remainder;
                const quint32 rounded = quint32(std::max(1.0, std::round(value)));
                remainder = value - rounded;
                flux.append(rounded);
                elapsed = 0;
            }
        }
    }
    if (elapsed > 0)
        flux.append(quint32(std::max(1.0, std::round(elapsed + remainder))));
    return flux;
}

QByteArray DiskFormats::decodeSectorTrack(const DiskGeometry &geometry, int cylinder,
                                          int head, const FluxTrack &flux, QString *diagnostic)
{
    const double clock = geometry.encoding == DiskGeometry::AmigaDos
        ? 14.0 / 7093790.0
        : geometry.timePerRevolution() / (geometry.dataRateKbps * 400.0 * 300.0 / geometry.rpm);
    const QVector<quint8> bits = fluxToBits(flux, clock, geometry.timePerRevolution());
    QVector<QByteArray> sectors(geometry.sectors);
    int syncCount = 0;
    int validIdCount = 0;
    int dataMarkCount = 0;
    int validDataCount = 0;

    if (geometry.encoding == DiskGeometry::AmigaDos) {
        const QByteArray sync = QByteArray::fromHex("44894489");
        for (int offset = 0; offset + 544 * 16 <= bits.size(); ++offset) {
            if (!bitsMatch(bits, offset, sync)) continue;
            ++syncCount;
            const QByteArray raw = packBits(bits, offset, 544 * 16);
            const QByteArray header = amigaDecode(raw.mid(4, 8));
            if (header.size() != 4 || quint8(header[0]) != 0xff
                || quint8(header[1]) != cylinder * 2 + head) continue;
            const int sector = quint8(header[2]);
            const int toGo = quint8(header[3]);
            if (sector >= geometry.sectors || toGo < 1 || toGo > geometry.sectors) continue;
            const QByteArray label = amigaDecode(raw.mid(12, 32));
            const quint32 headerSum = readBe32(amigaDecode(raw.mid(44, 8)), 0);
            const QByteArray data = amigaDecode(raw.mid(60, 1024));
            const quint32 dataSum = readBe32(amigaDecode(raw.mid(52, 8)), 0);
            if (headerSum == amigaChecksum(header + label) && dataSum == amigaChecksum(data))
                sectors[sector] = data;
            offset += 31;
        }
    } else {
        const QByteArray sync = QByteArray::fromHex("448944894489");
        int pendingCylinder = -1, pendingHead = -1, pendingSector = -1, pendingSize = 0, pendingEnd = -1;
        for (int offset = 0; offset + 10 * 16 <= bits.size(); ++offset) {
            if (!bitsMatch(bits, offset, sync)) continue;
            ++syncCount;
            const quint8 mark = decodeOddBits(bits, offset + 3 * 16);
            if (mark == 0xfe) {
                QByteArray id = bytes({0xa1, 0xa1, 0xa1});
                for (int i = 0; i < 7; ++i) id.append(char(decodeOddBits(bits, offset + (3 + i) * 16)));
                if (crc16(id) == 0) {
                    ++validIdCount;
                    pendingCylinder = quint8(id[4]); pendingHead = quint8(id[5]);
                    pendingSector = quint8(id[6]); pendingSize = 128 << quint8(id[7]);
                    pendingEnd = offset + 10 * 16;
                }
            } else if ((mark == 0xfb || mark == 0xf8) && pendingSector > 0
                       && offset - pendingEnd < 1000 && pendingSize == geometry.bytesPerSector) {
                ++dataMarkCount;
                const int byteCount = 1 + pendingSize + 2;
                if (offset + byteCount * 16 > bits.size()) continue;
                QByteArray block = bytes({0xa1, 0xa1, 0xa1});
                for (int i = 0; i < byteCount; ++i)
                    block.append(char(decodeOddBits(bits, offset + (3 + i) * 16)));
                if (crc16(block) == 0) ++validDataCount;
                if (crc16(block) == 0 && pendingCylinder == cylinder && pendingHead == head
                    && pendingSector <= geometry.sectors)
                    sectors[pendingSector - 1] = block.mid(4, pendingSize);
                pendingSector = -1;
            }
            offset += 31;
        }
    }

    QByteArray result;
    int found = 0;
    for (const QByteArray &sector : sectors) {
        if (sector.size() == geometry.bytesPerSector) {
            result += sector;
            ++found;
        } else {
            result += QByteArray(geometry.bytesPerSector, char(0));
        }
    }
    if (diagnostic)
        *diagnostic = QStringLiteral("%1/%2 sectors recovered").arg(found).arg(geometry.sectors);
    if (found != geometry.sectors)
        throw std::runtime_error(QStringLiteral("Track %1.%2: only %3 of %4 sectors passed validation "
                                                "(%5 sync marks, %6 valid headers, %7 data marks, %8 valid data CRCs)")
                                     .arg(cylinder).arg(head).arg(found).arg(geometry.sectors)
                                     .arg(syncCount).arg(validIdCount).arg(dataMarkCount).arg(validDataCount).toStdString());
    return result;
}

void ScpImage::addTrack(int cylinder, int head, const FluxTrack &input, int revolutions)
{
    const FluxTrack flux = DiskFormats::cueAtIndex(input, revolutions);
    Track track;
    const double factor = 40000000.0 / flux.sampleFrequency;
    for (quint32 ticks : flux.indexTicks)
        track.index.append(quint32(std::llround(ticks * factor)));
    for (quint32 ticks : flux.fluxTicks)
        track.flux.append(quint32(std::llround(ticks * factor)));
    m_revolutions = m_revolutions == 0 ? track.index.size()
                                        : std::min(m_revolutions, int(track.index.size()));
    m_tracks[cylinder * 2 + head] = track;
}

bool ScpImage::hasTrack(int cylinder, int head) const { return m_tracks.contains(cylinder * 2 + head); }

FluxTrack ScpImage::track(int cylinder, int head) const
{
    if (!hasTrack(cylinder, head))
        throw std::runtime_error("The SCP image has no data for the selected track");
    const Track &source = m_tracks[cylinder * 2 + head];
    return {source.index, source.flux, 40000000, true};
}

QByteArray ScpImage::serialize() const
{
    const int trackCount = m_tracks.isEmpty() ? 0 : m_tracks.lastKey() + 1;
    QByteArray table(0x2a0, char(0)), tracks;
    const quint32 trackStart = 0x10 + 0x2a0;
    for (int number = 0; number < trackCount; ++number) {
        if (!m_tracks.contains(number)) continue;
        const Track &track = m_tracks[number];
        const int revolutions = std::min(m_revolutions, int(track.index.size()));
        const quint32 offset = trackStart + tracks.size();
        for (int byte = 0; byte < 4; ++byte) table[number * 4 + byte] = char(offset >> (byte * 8));
        tracks += QByteArray("TRK", 3); tracks.append(char(number));
        QByteArray fluxData;
        QVector<quint32> counts, starts;
        quint64 elapsed = 0, boundary = 0;
        int fluxIndex = 0;
        for (int rev = 0; rev < revolutions; ++rev) {
            boundary += track.index[rev];
            starts.append(4 + revolutions * 12 + fluxData.size());
            const int before = fluxData.size();
            while (fluxIndex < track.flux.size() && elapsed + track.flux[fluxIndex] <= boundary) {
                quint32 value = track.flux[fluxIndex++]; elapsed += value;
                while (value >= 65536) { fluxData.append(char(0)); fluxData.append(char(0)); value -= 65536; }
                if ((value & 0xffff) == 0) ++value;
                fluxData.append(char(value >> 8)); fluxData.append(char(value));
            }
            counts.append((fluxData.size() - before) / 2);
        }
        for (int rev = 0; rev < revolutions; ++rev) {
            appendLe32(tracks, track.index[rev]); appendLe32(tracks, counts[rev]); appendLe32(tracks, starts[rev]);
        }
        tracks += fluxData;
    }
    QByteArray footer;
    const quint32 footerOffset = trackStart + tracks.size();
    const QByteArray app("Greaseweazle Qt Native");
    footer.append(char(app.size())); footer.append(char(0)); footer += app; footer.append(char(0));
    for (int i = 0; i < 4; ++i) appendLe32(footer, 0);
    appendLe32(footer, footerOffset); appendLe32(footer, 0);
    appendLe64(footer, 0); appendLe64(footer, 0);
    footer += QByteArray(4, char(0)); footer += QByteArray("FPCS", 4);
    const QByteArray payload = table + tracks + footer;
    quint32 checksum = 0; for (quint8 byte : payload) checksum += byte;
    QByteArray header("SCP", 3);
    header += bytes({0, 0x80, m_revolutions, 0, std::max(0, trackCount - 1), 0xa3, 0, 0, 0});
    appendLe32(header, checksum);
    return header + payload;
}

ScpImage ScpImage::parse(const QByteArray &data)
{
    if (data.size() < 0x2b0 || data.left(3) != QByteArray("SCP", 3))
        throw std::runtime_error("Not a valid SCP image");
    const int revolutions = quint8(data[5]);
    if (revolutions < 1)
        throw std::runtime_error("SCP image has no revolutions");
    ScpImage image;
    image.m_revolutions = revolutions;
    for (int number = 0; number < 168; ++number) {
        const quint32 offset = readLe32(data, 16 + number * 4);
        if (offset == 0) continue;
        if (offset + 4 + revolutions * 12 > quint32(data.size())
            || data.mid(offset, 3) != QByteArray("TRK", 3))
            throw std::runtime_error("Invalid SCP track table");
        Track track;
        quint32 finalEnd = 0;
        for (int rev = 0; rev < revolutions; ++rev) {
            const int descriptor = offset + 4 + rev * 12;
            const quint32 ticks = readLe32(data, descriptor);
            const quint32 count = readLe32(data, descriptor + 4);
            const quint32 start = readLe32(data, descriptor + 8);
            track.index.append(ticks);
            finalEnd = std::max(finalEnd, start + count * 2);
        }
        const quint32 first = readLe32(data, offset + 12);
        if (offset + finalEnd > quint32(data.size()) || finalEnd < first)
            throw std::runtime_error("Truncated SCP track data");
        quint32 pending = 0;
        for (quint32 pos = offset + first; pos + 1 < offset + finalEnd; pos += 2) {
            const quint16 value = (quint16(quint8(data[pos])) << 8) | quint8(data[pos + 1]);
            if (value == 0) pending += 65536;
            else { track.flux.append(pending + value); pending = 0; }
        }
        image.m_tracks[number] = track;
    }
    return image;
}
