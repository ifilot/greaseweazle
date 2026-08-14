// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "at32dfuflasher.h"
#include "at32dfudescriptor.h"

#ifdef Q_OS_WIN

#include <QRegularExpression>
#include <QSet>
#include <QThread>

#include <windows.h>
#include <setupapi.h>
#include <usbiodef.h>
#include <winusb.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

namespace {

constexpr quint16 At32VendorId = 0x2e3c;
constexpr quint16 DfuProductId = 0xdf11;
constexpr UCHAR DfuDownload = 1;
constexpr UCHAR DfuUpload = 2;
constexpr UCHAR DfuGetStatus = 3;
constexpr UCHAR DfuClearStatus = 4;
constexpr UCHAR DfuAbort = 6;
constexpr quint8 DfuStatusOkay = 0;
constexpr quint8 StateDfuIdle = 2;
constexpr quint8 StateDfuDownloadBusy = 4;
constexpr quint8 StateDfuDownloadIdle = 5;
constexpr quint8 StateDfuUploadIdle = 9;
constexpr quint8 StateDfuError = 10;

[[noreturn]] void fail(const QString &message)
{
    throw std::runtime_error(message.toStdString());
}

void require(bool condition, const QString &message)
{
    if (!condition)
        fail(message);
}

QString windowsError(DWORD code = GetLastError())
{
    wchar_t *buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
        | FORMAT_MESSAGE_IGNORE_INSERTS;
    FormatMessageW(flags, nullptr, code, 0, reinterpret_cast<wchar_t *>(&buffer), 0, nullptr);
    const QString message = buffer ? QString::fromWCharArray(buffer).trimmed()
                                   : QStringLiteral("Windows error %1").arg(code);
    if (buffer)
        LocalFree(buffer);
    return message;
}

bool isAt32HardwareId(const wchar_t *ids, DWORD bytes)
{
    if (!ids || bytes < sizeof(wchar_t))
        return false;
    const wchar_t *cursor = ids;
    const wchar_t *end = ids + bytes / sizeof(wchar_t);
    while (cursor < end && *cursor) {
        const QString id = QString::fromWCharArray(cursor).toUpper();
        if (id.contains(QStringLiteral("VID_2E3C&PID_DF11")))
            return true;
        cursor += wcslen(cursor) + 1;
    }
    return false;
}

bool matchesAt32(HDEVINFO devices, SP_DEVINFO_DATA &device)
{
    DWORD type = 0;
    DWORD size = 0;
    SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID,
                                      &type, nullptr, 0, &size);
    if (!size || (type != REG_SZ && type != REG_MULTI_SZ))
        return false;
    QByteArray storage(size, Qt::Uninitialized);
    if (!SetupDiGetDeviceRegistryPropertyW(
            devices, &device, SPDRP_HARDWAREID, &type,
            reinterpret_cast<PBYTE>(storage.data()), DWORD(storage.size()), nullptr))
        return false;
    return isAt32HardwareId(reinterpret_cast<const wchar_t *>(storage.constData()), size);
}

QVector<GUID> registeredInterfaceGuids(int *deviceCount)
{
    QVector<GUID> guids{GUID_DEVINTERFACE_USB_DEVICE};
    *deviceCount = 0;
    HDEVINFO devices = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE)
        return guids;
    for (DWORD index = 0;; ++index) {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInfo(devices, index, &info))
            break;
        if (!matchesAt32(devices, info))
            continue;
        ++*deviceCount;
        HKEY key = SetupDiOpenDevRegKey(devices, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE)
            continue;
        DWORD type = 0;
        DWORD size = 0;
        if (RegQueryValueExW(key, L"DeviceInterfaceGUIDs", nullptr, &type, nullptr, &size) == ERROR_SUCCESS
            && (type == REG_SZ || type == REG_MULTI_SZ) && size >= sizeof(wchar_t)) {
            QByteArray storage(size + sizeof(wchar_t), char(0));
            if (RegQueryValueExW(key, L"DeviceInterfaceGUIDs", nullptr, &type,
                                 reinterpret_cast<BYTE *>(storage.data()), &size) == ERROR_SUCCESS) {
                const wchar_t *cursor = reinterpret_cast<const wchar_t *>(storage.constData());
                while (*cursor) {
                    GUID guid{};
                    if (CLSIDFromString(cursor, &guid) == S_OK)
                        guids.append(guid);
                    cursor += wcslen(cursor) + 1;
                }
            }
        }
        RegCloseKey(key);
    }
    SetupDiDestroyDeviceInfoList(devices);
    return guids;
}

QStringList pathsForGuid(const GUID &guid)
{
    QStringList paths;
    HDEVINFO devices = SetupDiGetClassDevsW(&guid, nullptr, nullptr,
                                             DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE)
        return paths;
    for (DWORD index = 0;; ++index) {
        SP_DEVICE_INTERFACE_DATA interfaceData{};
        interfaceData.cbSize = sizeof(interfaceData);
        if (!SetupDiEnumDeviceInterfaces(devices, nullptr, &guid, index, &interfaceData))
            break;
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, nullptr, 0, &size, nullptr);
        if (!size)
            continue;
        QByteArray storage(size, Qt::Uninitialized);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        if (SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, detail, size, nullptr, &info)
            && matchesAt32(devices, info))
            paths.append(QString::fromWCharArray(detail->DevicePath));
    }
    SetupDiDestroyDeviceInfoList(devices);
    paths.removeDuplicates();
    return paths;
}

struct HandleCloser {
    void operator()(void *handle) const
    {
        if (handle && handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
};

struct WinUsbCloser {
    void operator()(void *handle) const
    {
        if (handle)
            WinUsb_Free(handle);
    }
};

using DeviceHandle = std::unique_ptr<void, HandleCloser>;
using UsbHandle = std::unique_ptr<void, WinUsbCloser>;

struct DfuStatus {
    quint8 status = 0xff;
    quint32 pollTimeoutMs = 0;
    quint8 state = 0xff;
};

struct MemorySegment {
    quint32 start = 0;
    quint32 end = 0;
    quint32 pageSize = 0;
    int attributes = 0;
};

struct DeviceDiscovery {
    int deviceCount = 0;
    QStringList paths;
};

DeviceDiscovery discoverDevices()
{
    DeviceDiscovery discovery;
    const QVector<GUID> guids = registeredInterfaceGuids(&discovery.deviceCount);
    for (const GUID &guid : guids)
        discovery.paths.append(pathsForGuid(guid));
    discovery.paths.removeDuplicates();
    return discovery;
}

class DfuDevice final
{
public:
    explicit DfuDevice(At32DfuFlasher::Log log)
        : DfuDevice(discoverDevices(), std::move(log), true, nullptr)
    {
    }

    DfuDevice(const DeviceDiscovery &discovery, At32DfuFlasher::Log log,
              bool synchronise, bool *opened)
        : m_log(std::move(log))
    {
        if (opened)
            *opened = false;
        require(discovery.deviceCount > 0, QStringLiteral(
            "No AT32 ROM DFU device was found. Disconnect USB, bridge only DFU to 3V3, then reconnect USB."));
        require(discovery.deviceCount == 1, QStringLiteral(
            "More than one AT32 ROM DFU device is connected. Disconnect every other AT32 DFU device and retry."));

        QString lastError;
        for (const QString &path : discovery.paths) {
            HANDLE raw = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                                     GENERIC_READ | GENERIC_WRITE,
                                     FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
            if (raw == INVALID_HANDLE_VALUE) {
                lastError = windowsError();
                continue;
            }
            DeviceHandle device(raw);
            WINUSB_INTERFACE_HANDLE usb = nullptr;
            if (!WinUsb_Initialize(raw, &usb)) {
                lastError = windowsError();
                continue;
            }
            m_device = std::move(device);
            m_usb.reset(usb);
            break;
        }
        require(bool(m_usb), QStringLiteral(
            "AT32 Bootloader DFU was detected, but Windows could not open it through WinUSB (%1). "
            "Configure this device to use a WinUSB-compatible driver, reconnect the board, and try again.")
                                .arg(lastError.isEmpty() ? QStringLiteral("no WinUSB device interface")
                                                        : lastError));
        if (opened)
            *opened = true;
        inspectDescriptors();
        if (synchronise)
            syncToIdle();
    }

    quint16 transferSize() const { return m_transferSize; }
    const QVector<MemorySegment> &memory() const { return m_memory; }
    bool canUpload() const { return (m_attributes & 0x02) != 0; }

    void erasePage(quint32 address)
    {
        QByteArray command(5, char(0));
        command[0] = char(0x41);
        putLe32(command, 1, address);
        specialCommand(command, QStringLiteral("erase page at 0x%1").arg(address, 8, 16, QLatin1Char('0')));
        abortToIdle();
    }

    void writeChunk(quint32 address, const QByteArray &data)
    {
        setAddress(address);
        abortToIdle();
        const QString operation = QStringLiteral("write at 0x%1")
                                      .arg(address, 8, 16, QLatin1Char('0'));
        download(2, data, operation);
        waitForDownloadIdle(operation);
        abortToIdle();
    }

    QByteArray readChunk(quint32 address, quint16 size)
    {
        setAddress(address);
        abortToIdle();
        QByteArray data(size, Qt::Uninitialized);
        WINUSB_SETUP_PACKET packet{};
        packet.RequestType = 0xa1;
        packet.Request = DfuUpload;
        packet.Value = 2;
        packet.Index = m_interfaceNumber;
        packet.Length = size;
        controlTransfer(packet, reinterpret_cast<PUCHAR>(data.data()), size,
                        QStringLiteral("read back %1 bytes at 0x%2")
                            .arg(size).arg(address, 8, 16, QLatin1Char('0')));
        abortToIdle();
        return data;
    }

    void verifyControlPath()
    {
        syncToIdle();
        const QByteArray sample = readChunk(0x08000000, 16);
        finishInDfuMode();
        if (m_log) {
            m_log(QStringLiteral(
                "Non-destructive DFU control-path check passed: status recovery, SET_ADDRESS, "
                "16-byte UPLOAD, and ABORT. Sample: %1")
                      .arg(QString::fromLatin1(sample.toHex(' '))));
        }
    }

    void finishInDfuMode() { abortToIdle(); }

private:
    static void putLe32(QByteArray &data, int offset, quint32 value)
    {
        for (int byte = 0; byte < 4; ++byte)
            data[offset + byte] = char((value >> (byte * 8)) & 0xff);
    }

    ULONG controlTransfer(const WINUSB_SETUP_PACKET &packet, PUCHAR buffer,
                          ULONG bufferLength, const QString &operation)
    {
        ULONG transferred = 0;
        SetLastError(ERROR_SUCCESS);
        const BOOL success = WinUsb_ControlTransfer(
            m_usb.get(), packet, buffer, bufferLength, &transferred, nullptr);
        const DWORD error = success ? ERROR_SUCCESS : GetLastError();
        if (!success) {
            fail(QStringLiteral(
                "%1 failed (bmRequestType=0x%2, bRequest=%3, wValue=%4, wIndex=%5, "
                "wLength=%6; Windows error %7: %8)")
                     .arg(operation)
                     .arg(packet.RequestType, 2, 16, QLatin1Char('0'))
                     .arg(packet.Request)
                     .arg(packet.Value)
                     .arg(packet.Index)
                     .arg(packet.Length)
                     .arg(error)
                     .arg(windowsError(error)));
        }
        if (transferred != bufferLength) {
            fail(QStringLiteral(
                "%1 completed but WinUSB reported %2 of %3 data bytes transferred "
                "(bmRequestType=0x%4, bRequest=%5, wValue=%6)")
                     .arg(operation).arg(transferred).arg(bufferLength)
                     .arg(packet.RequestType, 2, 16, QLatin1Char('0'))
                     .arg(packet.Request).arg(packet.Value));
        }
        return transferred;
    }

    void inspectDescriptors()
    {
        USB_CONFIGURATION_DESCRIPTOR header{};
        ULONG transferred = 0;
        require(WinUsb_GetDescriptor(m_usb.get(), USB_CONFIGURATION_DESCRIPTOR_TYPE, 0, 0,
                                     reinterpret_cast<PUCHAR>(&header), sizeof(header), &transferred)
                    && transferred == sizeof(header) && header.wTotalLength >= sizeof(header)
                    && header.wTotalLength <= 4096,
                QStringLiteral("Could not read AT32 USB configuration descriptor"));
        QByteArray configuration(header.wTotalLength, Qt::Uninitialized);
        require(WinUsb_GetDescriptor(m_usb.get(), USB_CONFIGURATION_DESCRIPTOR_TYPE, 0, 0,
                                     reinterpret_cast<PUCHAR>(configuration.data()),
                                     ULONG(configuration.size()), &transferred)
                    && transferred == ULONG(configuration.size()),
                QStringLiteral("Could not read complete AT32 USB descriptors"));

        const At32DfuDescriptorInfo descriptor = At32DfuDescriptorParser::parse(configuration);
        m_interfaceNumber = descriptor.interfaceNumber;
        m_attributes = descriptor.attributes;
        m_transferSize = descriptor.transferSize;
        SetLastError(ERROR_SUCCESS);
        const BOOL selected = WinUsb_SetCurrentAlternateSetting(m_usb.get(), 0);
        const DWORD selectError = selected ? ERROR_SUCCESS : GetLastError();
        require(selected, QStringLiteral("Could not select AT32 internal flash "
                                         "(Windows error %1: %2)")
                              .arg(selectError).arg(windowsError(selectError)));

        const QString layout = readStringDescriptor(descriptor.internalFlashString);
        m_memory = parseMemoryLayout(layout);
        require(!m_memory.isEmpty(),
                QStringLiteral("AT32 bootloader did not provide a usable internal-flash map: %1")
                    .arg(layout));
        require(layout.trimmed().startsWith(QStringLiteral("@Internal Flash"),
                                             Qt::CaseInsensitive),
                QStringLiteral("DFU alternate setting 0 is not internal flash: %1").arg(layout));
        if (m_log) {
            m_log(QStringLiteral("Detected AT32 ROM bootloader\n%1\nMemory: %2")
                      .arg(descriptor.diagnostic, layout));
        }
    }

    QString readStringDescriptor(int index)
    {
        require(index != 0, QStringLiteral("DFU internal-flash interface has no name"));
        QByteArray languages(255, Qt::Uninitialized);
        ULONG transferred = 0;
        USHORT language = 0x0409;
        if (WinUsb_GetDescriptor(m_usb.get(), USB_STRING_DESCRIPTOR_TYPE, 0, 0,
                                 reinterpret_cast<PUCHAR>(languages.data()),
                                 ULONG(languages.size()), &transferred)
            && transferred >= 4)
            language = quint16(quint8(languages[2])) | (quint16(quint8(languages[3])) << 8);
        QByteArray descriptor(255, Qt::Uninitialized);
        require(WinUsb_GetDescriptor(m_usb.get(), USB_STRING_DESCRIPTOR_TYPE, UCHAR(index), language,
                                     reinterpret_cast<PUCHAR>(descriptor.data()),
                                     ULONG(descriptor.size()), &transferred)
                    && transferred >= 2 && quint8(descriptor[1]) == USB_STRING_DESCRIPTOR_TYPE
                    && quint8(descriptor[0]) <= transferred && quint8(descriptor[0]) >= 2,
                QStringLiteral("Could not read DFU flash-memory map"));
        const int bytes = quint8(descriptor[0]) - 2;
        return QString::fromUtf16(reinterpret_cast<const char16_t *>(descriptor.constData() + 2), bytes / 2);
    }

    static QVector<MemorySegment> parseMemoryLayout(const QString &layout)
    {
        QVector<MemorySegment> segments;
        const QRegularExpression region(
            QStringLiteral("(?:^|/)0x([0-9a-fA-F]{8})/([^/]+)"));
        const QRegularExpression block(
            QStringLiteral("^(\\d+)\\*(\\d+)([BKM])([a-g])$"),
            QRegularExpression::CaseInsensitiveOption);
        auto regions = region.globalMatch(layout);
        while (regions.hasNext()) {
            const auto match = regions.next();
            bool ok = false;
            quint64 address = match.captured(1).toULongLong(&ok, 16);
            if (!ok)
                return {};
            const QStringList blocks = match.captured(2).trimmed().split(',', Qt::SkipEmptyParts);
            for (const QString &text : blocks) {
                const auto parsed = block.match(text.trimmed());
                if (!parsed.hasMatch())
                    return {};
                quint64 count = parsed.captured(1).toULongLong(&ok);
                if (!ok)
                    return {};
                quint64 size = parsed.captured(2).toULongLong(&ok);
                if (!ok)
                    return {};
                const QChar multiplier = parsed.captured(3).at(0).toUpper();
                if (multiplier == QLatin1Char('K')) size *= 1024;
                else if (multiplier == QLatin1Char('M')) size *= 1024 * 1024;
                const int attributes = parsed.captured(4).at(0).toLower().unicode() - 'a' + 1;
                const quint64 end = address + count * size;
                if (!count || !size || size > 1024 * 1024 || end > 0x100000000ull)
                    return {};
                segments.append({quint32(address), quint32(end - 1), quint32(size), attributes});
                address = end;
            }
        }
        return segments;
    }

    DfuStatus getStatus(const QString &context = {})
    {
        const QString operation = context.isEmpty()
            ? QStringLiteral("DFU_GETSTATUS")
            : QStringLiteral("DFU_GETSTATUS while %1").arg(context);
        for (int attempt = 1; attempt <= 3; ++attempt) {
            try {
                QByteArray data(6, Qt::Uninitialized);
                WINUSB_SETUP_PACKET packet{};
                packet.RequestType = 0xa1;
                packet.Request = DfuGetStatus;
                packet.Index = m_interfaceNumber;
                packet.Length = 6;
                controlTransfer(packet, reinterpret_cast<PUCHAR>(data.data()), 6, operation);
                if (attempt > 1 && m_log) {
                    m_log(QStringLiteral(
                        "DFU status response was delayed and recovered after %1 safe status %2 (%3).")
                              .arg(attempt - 1)
                              .arg(attempt == 2 ? QStringLiteral("retry")
                                                : QStringLiteral("retries"))
                              .arg(context));
                }
                return {quint8(data[0]),
                        quint32(quint8(data[1])) | (quint32(quint8(data[2])) << 8)
                            | (quint32(quint8(data[3])) << 16),
                        quint8(data[4])};
            } catch (const std::exception &) {
                if (attempt == 3)
                    throw;
                QThread::msleep(quint32(attempt * 25));
            }
        }
        fail(QStringLiteral("Unreachable DFU status-query state"));
    }

    void classOut(UCHAR request, USHORT value, const QByteArray &data,
                  const QString &operation)
    {
        WINUSB_SETUP_PACKET packet{};
        packet.RequestType = 0x21;
        packet.Request = request;
        packet.Value = value;
        packet.Index = m_interfaceNumber;
        packet.Length = USHORT(data.size());
        controlTransfer(
            packet,
            data.isEmpty() ? nullptr
                           : reinterpret_cast<PUCHAR>(const_cast<char *>(data.constData())),
            ULONG(data.size()), operation);
    }

    void download(USHORT transaction, const QByteArray &data, const QString &operation)
    {
        require(data.size() <= std::numeric_limits<USHORT>::max(),
                QStringLiteral("DFU transfer is too large"));
        classOut(DfuDownload, transaction, data,
                 QStringLiteral("DFU_DNLOAD block %1 (%2)").arg(transaction).arg(operation));
    }

    void waitForDownloadIdle(const QString &operation)
    {
        quint64 waited = 0;
        for (int polls = 0; polls < 1000; ++polls) {
            const DfuStatus status = getStatus(QStringLiteral("waiting for %1").arg(operation));
            require(status.status == DfuStatusOkay && status.state != StateDfuError,
                    QStringLiteral("DFU device rejected %1 (status %2, state %3)")
                        .arg(operation).arg(status.status).arg(status.state));
            if (status.state == StateDfuDownloadIdle)
                return;
            require(status.state == StateDfuDownloadBusy || status.state == 3,
                    QStringLiteral("Unexpected DFU state %1 during %2").arg(status.state).arg(operation));
            const quint32 delay = std::min<quint32>(status.pollTimeoutMs, 60000);
            waited += delay;
            require(waited <= 120000, QStringLiteral("DFU device timed out during %1").arg(operation));
            if (delay)
                QThread::msleep(delay);
        }
        fail(QStringLiteral("DFU device did not finish %1").arg(operation));
    }

    void specialCommand(const QByteArray &command, const QString &name)
    {
        download(0, command, name);
        waitForDownloadIdle(name);
    }

    void setAddress(quint32 address)
    {
        QByteArray command(5, char(0));
        command[0] = char(0x21);
        putLe32(command, 1, address);
        specialCommand(command, QStringLiteral("set address 0x%1").arg(address, 8, 16, QLatin1Char('0')));
    }

    void abortToIdle()
    {
        DfuStatus status = getStatus(QStringLiteral("synchronising to dfuIDLE"));
        if (status.state == StateDfuError) {
            const quint8 initialStatus = status.status;
            for (int attempt = 1; attempt <= 10 && status.state == StateDfuError; ++attempt) {
                classOut(DfuClearStatus, 0, {},
                         QStringLiteral("DFU_CLRSTATUS attempt %1").arg(attempt));
                QThread::msleep(10);
                status = getStatus(QStringLiteral("recovering from dfuERROR"));
                if (m_log) {
                    m_log(QStringLiteral("DFU error recovery attempt %1: status %2, state %3")
                              .arg(attempt).arg(status.status).arg(status.state));
                }
            }
            require(status.state != StateDfuError,
                    QStringLiteral("AT32 remained in dfuERROR after 10 DFU_CLRSTATUS requests "
                                   "(initial status %1, final status %2). Disconnect and reconnect USB with the "
                                   "DFU–3V3 jumper installed, then run Check connection again.")
                        .arg(initialStatus).arg(status.status));
        }
        if (status.state == 3 || status.state == StateDfuDownloadBusy) {
            if (status.pollTimeoutMs)
                QThread::msleep(std::min<quint32>(status.pollTimeoutMs, 60000));
            waitForDownloadIdle(QStringLiteral("previous incomplete transfer"));
            status = getStatus(QStringLiteral("finishing a previous transfer"));
        }
        if (status.state == StateDfuDownloadIdle || status.state == StateDfuUploadIdle) {
            classOut(DfuAbort, 0, {}, QStringLiteral("DFU_ABORT"));
            status = getStatus(QStringLiteral("confirming DFU_ABORT"));
        }
        require(status.status == DfuStatusOkay && status.state == StateDfuIdle,
                QStringLiteral("AT32 bootloader is not in DFU idle state (status %1, state %2)")
                    .arg(status.status).arg(status.state));
    }

    void syncToIdle() { abortToIdle(); }

    DeviceHandle m_device;
    UsbHandle m_usb;
    At32DfuFlasher::Log m_log;
    quint8 m_interfaceNumber = 0;
    quint8 m_attributes = 0;
    quint16 m_transferSize = 0;
    QVector<MemorySegment> m_memory;
};

const MemorySegment *segmentAt(const QVector<MemorySegment> &segments, quint32 address)
{
    for (const MemorySegment &segment : segments)
        if (address >= segment.start && address <= segment.end)
            return &segment;
    return nullptr;
}

} // namespace

bool At32DfuFlasher::supported() { return true; }

At32DfuFlasher::ProbeResult At32DfuFlasher::probe()
{
    const DeviceDiscovery discovery = discoverDevices();
    if (discovery.deviceCount == 0) {
        return {ProbeStatus::NotFound,
                QStringLiteral("No AT32 ROM DFU device detected."),
                QStringLiteral("Disconnect USB, bridge only DFU to 3V3, reconnect USB, and wait for Windows to enumerate 2e3c:df11.")};
    }
    if (discovery.deviceCount > 1) {
        return {ProbeStatus::MultipleDevices,
                QStringLiteral("More than one AT32 ROM DFU device is connected."),
                QStringLiteral("Disconnect every other AT32 DFU device before continuing.")};
    }
    if (discovery.paths.isEmpty()) {
        return {ProbeStatus::DriverUnavailable,
                QStringLiteral("AT32 Bootloader DFU is present, but no WinUSB interface is available."),
                QStringLiteral("Configure AT32 Bootloader DFU (2e3c:df11) to use a WinUSB-compatible driver, then reconnect it.")};
    }

    bool opened = false;
    QStringList details;
    try {
        DfuDevice device(discovery, [&details](const QString &message) {
            details.append(message);
        }, false, &opened);
        if (!device.canUpload()) {
            return {ProbeStatus::IncompatibleDevice,
                    QStringLiteral("The AT32 bootloader cannot provide read-back verification."),
                    QStringLiteral("Flashing is disabled because this device does not advertise DFU upload support.")};
        }
        device.verifyControlPath();
        return {ProbeStatus::Ready,
                QStringLiteral("AT32 ROM DFU passed the non-destructive control-path check."),
                details.join(QLatin1Char('\n'))};
    } catch (const std::exception &error) {
        return {opened ? ProbeStatus::IncompatibleDevice : ProbeStatus::DriverUnavailable,
                opened ? QStringLiteral("The connected AT32 DFU device is incompatible.")
                       : QStringLiteral("AT32 Bootloader DFU could not be opened through WinUSB."),
                QString::fromUtf8(error.what())};
    } catch (...) {
        return {opened ? ProbeStatus::IncompatibleDevice : ProbeStatus::DriverUnavailable,
                QStringLiteral("AT32 DFU preflight failed."),
                QStringLiteral("An unknown device-detection error occurred.")};
    }
}

void At32DfuFlasher::flashAndVerify(const DfuSeImage &image, Log log, Progress progress)
{
    require(image.vendorId == At32VendorId && image.productId == DfuProductId
                && image.dfuVersion == 0x011a && !image.elements.isEmpty(),
            QStringLiteral("Refusing to flash an unvalidated AT32 firmware image"));
    qsizetype actualPayloadBytes = 0;
    for (const DfuSeElement &element : image.elements)
        actualPayloadBytes += element.data.size();
    require(actualPayloadBytes == image.payloadBytes && actualPayloadBytes > 0
                && actualPayloadBytes <= 4 * 1024 * 1024,
            QStringLiteral("Firmware payload length is inconsistent"));
    DfuDevice device(log);
    require(device.canUpload(),
            QStringLiteral("AT32 bootloader does not support read-back; refusing an unverifiable flash"));

    QVector<QPair<quint32, quint32>> ranges;
    QSet<quint32> erasePages;
    for (const DfuSeElement &element : image.elements) {
        require(element.alternateSetting == 0 && !element.data.isEmpty(),
                QStringLiteral("Firmware targets an unsupported DFU alternate setting"));
        const quint64 end64 = quint64(element.address) + quint64(element.data.size()) - 1;
        require(end64 <= std::numeric_limits<quint32>::max(),
                QStringLiteral("Firmware address overflow"));
        const quint32 end = quint32(end64);
        ranges.append({element.address, end});
        quint32 address = element.address;
        while (address <= end) {
            const MemorySegment *segment = segmentAt(device.memory(), address);
            require(segment && (segment->attributes & 0x07) == 0x07,
                    QStringLiteral("Firmware address 0x%1 is not readable, erasable, and writable according to the device")
                        .arg(address, 8, 16, QLatin1Char('0')));
            const quint32 page = segment->start
                + ((address - segment->start) / segment->pageSize) * segment->pageSize;
            erasePages.insert(page);
            const quint64 next = quint64(page) + segment->pageSize;
            if (next > end)
                break;
            require(next > address, QStringLiteral("Invalid DFU flash page map"));
            address = quint32(next);
        }
        require(segmentAt(device.memory(), end),
                QStringLiteral("Firmware element crosses outside reported flash memory"));
    }
    std::sort(ranges.begin(), ranges.end());
    for (int index = 1; index < ranges.size(); ++index)
        require(ranges[index].first > ranges[index - 1].second,
                QStringLiteral("Firmware contains overlapping flash elements"));

    QList<quint32> pages = erasePages.values();
    std::sort(pages.begin(), pages.end());
    if (log)
        log(QStringLiteral("Validated %1 firmware bytes in %2 element(s); erasing %3 flash page(s)")
                .arg(image.payloadBytes).arg(image.elements.size()).arg(pages.size()));
    for (int index = 0; index < pages.size(); ++index) {
        const quint32 page = pages.at(index);
        if (log) {
            log(QStringLiteral("Erasing page %1/%2 at 0x%3")
                    .arg(index + 1).arg(pages.size()).arg(page, 8, 16, QLatin1Char('0')));
        }
        device.erasePage(page);
    }

    const qsizetype total = image.payloadBytes * 2;
    qsizetype completed = 0;
    if (progress)
        progress(completed, total);
    if (log)
        log(QStringLiteral("Programming internal flash…"));
    const int chunkSize = std::min<int>(device.transferSize(), 4096);
    for (const DfuSeElement &element : image.elements) {
        for (qsizetype offset = 0; offset < element.data.size(); offset += chunkSize) {
            const QByteArray chunk = element.data.mid(offset, chunkSize);
            device.writeChunk(element.address + quint32(offset), chunk);
            completed += chunk.size();
            if (progress)
                progress(completed, total);
        }
    }

    if (log)
        log(QStringLiteral("Programming complete; reading back every byte for verification…"));
    for (const DfuSeElement &element : image.elements) {
        for (qsizetype offset = 0; offset < element.data.size(); offset += chunkSize) {
            const QByteArray expected = element.data.mid(offset, chunkSize);
            const QByteArray actual = device.readChunk(element.address + quint32(offset),
                                                       quint16(expected.size()));
            require(actual == expected,
                    QStringLiteral("Read-back verification failed at address 0x%1")
                        .arg(element.address + quint32(offset), 8, 16, QLatin1Char('0')));
            completed += expected.size();
            if (progress)
                progress(completed, total);
        }
    }
    device.finishInDfuMode();
    if (log)
        log(QStringLiteral("All firmware bytes verified successfully. The device remains safely in ROM DFU mode."));
}

#else

#include <stdexcept>

bool At32DfuFlasher::supported() { return false; }

At32DfuFlasher::ProbeResult At32DfuFlasher::probe()
{
    return {ProbeStatus::Unsupported,
            QStringLiteral("AT32 fresh-chip flashing is available only on Windows."), {}};
}

void At32DfuFlasher::flashAndVerify(const DfuSeImage &, Log, Progress)
{
    throw std::runtime_error("Fresh-chip flashing is available only on Windows");
}

#endif
