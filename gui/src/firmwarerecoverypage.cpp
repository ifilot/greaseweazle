// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "firmwarerecoverypage.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <stdexcept>

namespace {

constexpr qsizetype MaximumMetadataBytes = 1024 * 1024;
constexpr qsizetype MaximumArchiveBytes = 32 * 1024 * 1024;

QString rangeSummary(const DfuSeImage &image)
{
    QStringList ranges;
    for (const DfuSeElement &element : image.elements) {
        const quint32 end = element.address + quint32(element.data.size()) - 1;
        ranges.append(QStringLiteral("0x%1–0x%2")
                          .arg(element.address, 8, 16, QLatin1Char('0'))
                          .arg(end, 8, 16, QLatin1Char('0')));
    }
    return ranges.join(QStringLiteral(", "));
}

QLabel *wrappedLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    return label;
}

} // namespace

FirmwareRecoveryPage::FirmwareRecoveryPage(QWidget *parent)
    : QWidget(parent), m_network(new QNetworkAccessManager(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_steps = new QStackedWidget;
    m_steps->setObjectName(QStringLiteral("flashSteps"));

    m_preparationPage = new QWidget;
    auto *preparationLayout = new QVBoxLayout(m_preparationPage);
    preparationLayout->setContentsMargins(2, 2, 2, 2);
    preparationLayout->setSpacing(12);
    auto *preparationStep = new QLabel(tr("Step 1 of 4"));
    preparationStep->setProperty("muted", true);
    preparationLayout->addWidget(preparationStep);
    auto *preparationTitle = new QLabel(tr("Prepare the controller"));
    preparationTitle->setProperty("heroTitle", true);
    preparationLayout->addWidget(preparationTitle);
    auto *danger = wrappedLabel(tr(
        "<b>Warning — firmware flashing is an advanced maintenance operation.</b><br>"
        "You do not need this workflow for normal Greaseweazle use. Continue only when you intentionally "
        "want to install, update, or recover the controller firmware.<br><br>"
        "Flashing erases the installed firmware pages. Disconnecting USB during programming can leave the "
        "controller without bootable firmware until recovery is completed. Bridging the wrong pins—especially "
        "3V3 to GND or 5V—can electrically damage the board."));
    danger->setProperty("danger", true);
    preparationLayout->addWidget(danger);
    preparationLayout->addWidget(wrappedLabel(tr(
        "With USB disconnected, disconnect the floppy drive and its external power. "
        "Bridge <b>DFU and 3V3</b> with one jumper, then reconnect only the Greaseweazle USB cable. "
        "Never bridge 3V3 to GND and never use the 5V pin. Wait a few seconds for Windows, then choose Next.")));

    auto *firmwareTitle = new QLabel(tr("Official firmware"));
    firmwareTitle->setProperty("sectionTitle", true);
    preparationLayout->addWidget(firmwareTitle);
    auto *firmwareRow = new QHBoxLayout;
    m_firmwareStatus = wrappedLabel(tr("Contacting GitHub for the latest stable release…"));
    m_firmwareStatus->setObjectName(QStringLiteral("firmwareStatus"));
    firmwareRow->addWidget(m_firmwareStatus, 1);
    m_downloadButton = new QPushButton(tr("Retry download"));
    m_downloadButton->setObjectName(QStringLiteral("downloadButton"));
    m_downloadButton->setEnabled(false);
    m_downloadButton->setVisible(false);
    firmwareRow->addWidget(m_downloadButton);
    preparationLayout->addLayout(firmwareRow);
    preparationLayout->addStretch();
    auto *preparationButtons = new QHBoxLayout;
    preparationButtons->addStretch();
    m_prepareNextButton = new QPushButton(tr("Next"));
    m_prepareNextButton->setProperty("primary", true);
    m_prepareNextButton->setMinimumHeight(38);
    preparationButtons->addWidget(m_prepareNextButton);
    preparationLayout->addLayout(preparationButtons);
    m_steps->addWidget(m_preparationPage);

    m_connectionPage = new QWidget;
    auto *deviceLayout = new QVBoxLayout(m_connectionPage);
    deviceLayout->setContentsMargins(2, 2, 2, 2);
    deviceLayout->setSpacing(12);
    auto *connectionStep = new QLabel(tr("Step 2 of 4"));
    connectionStep->setProperty("muted", true);
    deviceLayout->addWidget(connectionStep);
    auto *connectionTitle = new QLabel(tr("Establish ROM bootloader contact"));
    connectionTitle->setProperty("heroTitle", true);
    deviceLayout->addWidget(connectionTitle);
    deviceLayout->addWidget(wrappedLabel(tr(
        "GreaseGUI will now look for <b>AT32 Bootloader DFU (2e3c:df11)</b> through WinUSB and perform "
        "a read-only control-path check. No flash memory is changed during this step.")));

    auto *controllerTitle = new QLabel(tr("ROM bootloader connection"));
    controllerTitle->setProperty("sectionTitle", true);
    deviceLayout->addWidget(controllerTitle);
    m_deviceStatus = wrappedLabel(tr("Connection has not been checked yet."));
    m_deviceStatus->setObjectName(QStringLiteral("deviceStatus"));
    deviceLayout->addWidget(m_deviceStatus);
    m_deviceDetails = wrappedLabel(tr(
        "Choose Next to check the connected controller."));
    m_deviceDetails->setProperty("muted", true);
    deviceLayout->addWidget(m_deviceDetails);
    deviceLayout->addStretch();

    auto *connectionButtons = new QHBoxLayout;
    m_connectionBackButton = new QPushButton(tr("Back"));
    m_connectionBackButton->setMinimumHeight(38);
    connectionButtons->addWidget(m_connectionBackButton);
    connectionButtons->addStretch();
    m_detectButton = new QPushButton(tr("Next: check connection"));
    m_detectButton->setObjectName(QStringLiteral("detectButton"));
    m_detectButton->setProperty("primary", true);
    m_detectButton->setMinimumHeight(38);
    connectionButtons->addWidget(m_detectButton);
    deviceLayout->addLayout(connectionButtons);
    m_steps->addWidget(m_connectionPage);

    m_programmingPage = new QWidget;
    auto *programmingLayout = new QVBoxLayout(m_programmingPage);
    programmingLayout->setContentsMargins(2, 2, 2, 2);
    programmingLayout->setSpacing(12);
    auto *programmingStep = new QLabel(tr("Step 3 of 4"));
    programmingStep->setProperty("muted", true);
    programmingLayout->addWidget(programmingStep);
    auto *programmingTitle = new QLabel(tr("Program and verify firmware"));
    programmingTitle->setProperty("heroTitle", true);
    programmingLayout->addWidget(programmingTitle);
    m_programmingSummary = wrappedLabel(QString());
    programmingLayout->addWidget(m_programmingSummary);
    auto *warning = wrappedLabel(tr(
        "Flashing erases the firmware pages listed below. A final read-only preflight and confirmation "
        "will occur before erasing begins. Keep USB connected until verification finishes."));
    warning->setProperty("warning", true);
    programmingLayout->addWidget(warning);

    m_operationStatus = wrappedLabel(tr("Waiting for the firmware and device checks."));
    m_operationStatus->setObjectName(QStringLiteral("operationStatus"));
    m_operationStatus->setProperty("sectionTitle", true);
    programmingLayout->addWidget(m_operationStatus);

    m_progress = new QProgressBar;
    m_progress->setObjectName(QStringLiteral("flashProgress"));
    m_progress->setRange(0, 1);
    m_progress->setValue(0);
    m_progress->setTextVisible(true);
    m_progress->setVisible(false);
    programmingLayout->addWidget(m_progress);

    m_details = new QPlainTextEdit;
    m_details->setObjectName(QStringLiteral("recoveryDetails"));
    m_details->setReadOnly(true);
    m_details->setMaximumBlockCount(500);
    m_details->setMinimumHeight(140);
    m_details->setMaximumHeight(210);
    m_details->setPlaceholderText(tr("Firmware validation, device detection, and programming details appear here."));
    programmingLayout->addWidget(m_details, 1);

    auto *programmingButtons = new QHBoxLayout;
    m_programmingBackButton = new QPushButton(tr("Back"));
    m_programmingBackButton->setMinimumHeight(38);
    programmingButtons->addWidget(m_programmingBackButton);
    programmingButtons->addStretch();
    m_flashButton = new QPushButton(tr("Next: flash and verify"));
    m_flashButton->setObjectName(QStringLiteral("flashButton"));
    m_flashButton->setProperty("primary", true);
    m_flashButton->setMinimumHeight(38);
    programmingButtons->addWidget(m_flashButton);
    programmingLayout->addLayout(programmingButtons);
    m_steps->addWidget(m_programmingPage);

    m_completionPage = new QWidget;
    auto *completionLayout = new QVBoxLayout(m_completionPage);
    completionLayout->setContentsMargins(2, 2, 2, 2);
    completionLayout->setSpacing(14);
    auto *completionStep = new QLabel(tr("Step 4 of 4"));
    completionStep->setProperty("muted", true);
    completionLayout->addWidget(completionStep);
    auto *completionTitle = new QLabel(tr("Programming complete"));
    completionTitle->setProperty("heroTitle", true);
    completionLayout->addWidget(completionTitle);
    auto *completionStatus = wrappedLabel(tr(
        "Every firmware byte matched during read-back verification. The controller remains safely "
        "in ROM DFU mode until it is power-cycled."));
    completionStatus->setProperty("success", true);
    completionLayout->addWidget(completionStatus);
    auto *completionInstructions = wrappedLabel(tr(
        "<b>Finish the installation:</b><br><br>"
        "1. Disconnect the USB cable.<br>"
        "2. Remove the DFU–3V3 jumper.<br>"
        "3. Reconnect USB.<br><br>"
        "The Greaseweazle should then start normally. Never move the jumper while USB is powered."));
    completionLayout->addWidget(completionInstructions);
    completionLayout->addStretch();
    auto *completionButtons = new QHBoxLayout;
    completionButtons->addStretch();
    m_doneButton = new QPushButton(tr("Done"));
    m_doneButton->setProperty("primary", true);
    m_doneButton->setMinimumHeight(38);
    completionButtons->addWidget(m_doneButton);
    completionLayout->addLayout(completionButtons);
    m_steps->addWidget(m_completionPage);

    layout->addWidget(m_steps, 1);

    connect(m_prepareNextButton, &QPushButton::clicked,
            this, &FirmwareRecoveryPage::showConnectionStep);
    connect(m_detectButton, &QPushButton::clicked, this, [this] {
        if (m_deviceReady && m_firmwareReady)
            showProgrammingStep();
        else
            beginDeviceProbe();
    });
    connect(m_downloadButton, &QPushButton::clicked, this, &FirmwareRecoveryPage::downloadLatestRelease);
    connect(m_connectionBackButton, &QPushButton::clicked,
            this, &FirmwareRecoveryPage::showPreparationStep);
    connect(m_programmingBackButton, &QPushButton::clicked,
            this, &FirmwareRecoveryPage::showConnectionStep);
    connect(m_flashButton, &QPushButton::clicked, this, &FirmwareRecoveryPage::startFlashing);
    connect(m_doneButton, &QPushButton::clicked, this, &FirmwareRecoveryPage::finished);

    showPreparationStep();
    QTimer::singleShot(0, this, &FirmwareRecoveryPage::downloadLatestRelease);
    updateControls();
}

FirmwareRecoveryPage::~FirmwareRecoveryPage()
{
    if (m_reply)
        m_reply->abort();
    if (m_probeWatcher)
        m_probeWatcher->waitForFinished();
    if (m_flashWatcher)
        m_flashWatcher->waitForFinished();
}

void FirmwareRecoveryPage::downloadLatestRelease()
{
    if (m_reply || m_flashing)
        return;
    if (!At32DfuFlasher::supported()) {
        setFirmwareFailure(tr("Fresh-chip flashing is available only in the Windows build."));
        return;
    }
    m_firmwareReady = false;
    m_downloadButton->setVisible(false);
    m_firmwareStatus->setText(tr("Contacting GitHub for the latest stable release…"));
    m_progress->setVisible(false);
    updateControls();
    beginRequest(QUrl(QStringLiteral(
                     "https://api.github.com/repos/keirf/greaseweazle-firmware/releases/latest")),
                 DownloadStage::Metadata);
}

void FirmwareRecoveryPage::beginRequest(const QUrl &url, DownloadStage stage)
{
    if (url.scheme() != QStringLiteral("https")) {
        setFirmwareFailure(tr("Refusing a non-HTTPS firmware URL."));
        return;
    }
    m_downloadStage = stage;
    m_download.clear();
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("GreaseGUI/%1 firmware-recovery")
                          .arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", stage == DownloadStage::Metadata
                                      ? QByteArrayLiteral("application/vnd.github+json")
                                      : QByteArrayLiteral("application/octet-stream"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        m_download += m_reply->readAll();
        const qsizetype limit = m_downloadStage == DownloadStage::Metadata
            ? MaximumMetadataBytes : MaximumArchiveBytes;
        if (m_download.size() > limit)
            m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::finished, this, &FirmwareRecoveryPage::requestFinished);
}

void FirmwareRecoveryPage::requestFinished()
{
    QNetworkReply *reply = m_reply;
    if (!reply)
        return;
    m_reply = nullptr;
    m_download += reply->readAll();
    const qsizetype limit = m_downloadStage == DownloadStage::Metadata
        ? MaximumMetadataBytes : MaximumArchiveBytes;
    if (m_download.size() > limit) {
        reply->deleteLater();
        setFirmwareFailure(tr("The GitHub response exceeded the safe download limit."));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        const QString error = reply->errorString();
        reply->deleteLater();
        setFirmwareFailure(tr("Could not download official firmware: %1").arg(error));
        return;
    }
    reply->deleteLater();

    try {
        if (m_downloadStage == DownloadStage::Metadata) {
            QJsonParseError jsonError{};
            const QJsonDocument document = QJsonDocument::fromJson(m_download, &jsonError);
            if (jsonError.error != QJsonParseError::NoError || !document.isObject())
                throw std::runtime_error("GitHub returned invalid release metadata");
            const QJsonObject release = document.object();
            m_releaseTag = release.value(QStringLiteral("tag_name")).toString();
            const QRegularExpression version(QStringLiteral("^v[0-9]+(?:\\.[0-9]+){1,2}$"));
            if (!version.match(m_releaseTag).hasMatch()
                || release.value(QStringLiteral("draft")).toBool()
                || release.value(QStringLiteral("prerelease")).toBool())
                throw std::runtime_error("GitHub latest release is not a stable version");
            QUrl assetUrl;
            const QString releaseVersion = m_releaseTag.mid(1);
            const QRegularExpression assetName(
                QStringLiteral("^greaseweazle-firmware-v?%1\\.zip$")
                    .arg(QRegularExpression::escape(releaseVersion)),
                QRegularExpression::CaseInsensitiveOption);
            for (const QJsonValue &value : release.value(QStringLiteral("assets")).toArray()) {
                const QJsonObject asset = value.toObject();
                if (assetName.match(asset.value(QStringLiteral("name")).toString()).hasMatch()) {
                    if (assetUrl.isValid())
                        throw std::runtime_error("GitHub release contains multiple firmware archives");
                    assetUrl = QUrl(asset.value(QStringLiteral("browser_download_url")).toString());
                    const qint64 advertisedSize = qint64(asset.value(QStringLiteral("size")).toDouble());
                    if (advertisedSize <= 0 || advertisedSize > MaximumArchiveBytes)
                        throw std::runtime_error("GitHub firmware archive has an invalid size");
                }
            }
            if (!assetUrl.isValid() || assetUrl.scheme() != QStringLiteral("https")
                || assetUrl.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) != 0)
                throw std::runtime_error("GitHub release has no trusted firmware ZIP asset");
            appendDetail(tr("Latest stable release: %1").arg(m_releaseTag));
            m_firmwareStatus->setText(tr("Downloading %1 from the official GitHub release…").arg(m_releaseTag));
            beginRequest(assetUrl, DownloadStage::Archive);
            return;
        }

        const QByteArray dfu = DfuSeImageParser::extractAt32Image(m_download, &m_archivePath);
        const QString releaseVersion = QRegularExpression::escape(m_releaseTag.mid(1));
        const QRegularExpression expectedPath(
            QStringLiteral("^greaseweazle-firmware-%1/(?:dfu|hex)/"
                           "greaseweazle-(?:firmware-)?at32f4-%1\\.(?:dfu|hex)$")
                .arg(releaseVersion),
            QRegularExpression::CaseInsensitiveOption);
        if (!expectedPath.match(m_archivePath).hasMatch())
            throw std::runtime_error("Firmware inside the ZIP does not match the GitHub release version");
        m_image = m_archivePath.endsWith(QStringLiteral(".hex"), Qt::CaseInsensitive)
            ? DfuSeImageParser::parseIntelHex(dfu) : DfuSeImageParser::parse(dfu);
        m_download.clear();
        m_firmwareReady = true;
        m_firmwareStatus->setText(tr("Ready: official firmware %1 is downloaded and validated.").arg(m_releaseTag));
        appendDetail(tr("Validated: %1\nPayload: %2 bytes\nFlash ranges: %3\nTarget USB ID: 2e3c:df11")
                         .arg(m_archivePath).arg(m_image.payloadBytes).arg(rangeSummary(m_image)));
        m_operationStatus->setText(m_deviceReady
            ? tr("Step 1 is complete. Continue to Step 2 when you are ready.")
            : tr("Firmware is ready. Complete Step 1 to establish contact with the controller."));
        updateControls();
        if (m_deviceReady && m_steps->currentWidget() == m_connectionPage)
            showProgrammingStep();
    } catch (const std::exception &error) {
        setFirmwareFailure(QString::fromUtf8(error.what()));
    }
}

void FirmwareRecoveryPage::beginDeviceProbe(bool requestedByFlash)
{
    if (m_flashing)
        return;
    if (m_probeWatcher) {
        m_probeRequestedByFlash = m_probeRequestedByFlash || requestedByFlash;
        return;
    }
    if (requestedByFlash && (!m_firmwareReady || !m_deviceReady))
        return;

    m_probeRequestedByFlash = requestedByFlash;
    m_deviceReady = false;
    m_deviceStatus->setText(tr("Checking Windows for AT32 Bootloader DFU (2e3c:df11)…"));
    if (!requestedByFlash) {
        m_deviceDetails->setText(
            tr("Running a read-only ROM status, address, upload, and abort check. Flash memory is not being changed."));
    }
    m_operationStatus->setText(requestedByFlash
        ? tr("Running the final read-only device preflight before confirmation…")
        : tr("Device detection is read-only; no flash memory is being changed."));
    appendDetail(requestedByFlash ? tr("Rechecking the device immediately before flashing.")
                                  : tr("Checking for an AT32 ROM DFU device."));
    updateControls();

    auto *watcher = new QFutureWatcher<At32DfuFlasher::ProbeResult>(this);
    m_probeWatcher = watcher;
    connect(watcher, &QFutureWatcher<At32DfuFlasher::ProbeResult>::finished,
            this, &FirmwareRecoveryPage::deviceProbeFinished);
    watcher->setFuture(QtConcurrent::run([] { return At32DfuFlasher::probe(); }));
}

void FirmwareRecoveryPage::deviceProbeFinished()
{
    QFutureWatcher<At32DfuFlasher::ProbeResult> *watcher = m_probeWatcher;
    if (!watcher)
        return;
    const At32DfuFlasher::ProbeResult result = watcher->result();
    m_probeWatcher = nullptr;
    watcher->deleteLater();

    const bool requestedByFlash = m_probeRequestedByFlash;
    m_probeRequestedByFlash = false;
    m_deviceReady = result.ready();
    if (result.ready()) {
        m_deviceStatus->setText(tr("Ready: %1").arg(result.message));
        m_deviceDetails->setText(result.details);
        m_operationStatus->setText(m_firmwareReady
            ? tr("Step 1 is complete. Continue to Step 2 when you are ready.")
            : tr("Contact is established. Waiting for official firmware validation."));
    } else {
        m_deviceStatus->setText(tr("Not ready: %1").arg(result.message));
        m_deviceDetails->setText(result.details);
        m_operationStatus->setText(result.details);
    }

    const QString details = result.message + QLatin1Char('\n') + result.details;
    if (details != m_lastProbeDetails) {
        appendDetail((result.ready() ? tr("DEVICE READY: ") : tr("DEVICE NOT READY: ")) + details);
        m_lastProbeDetails = details;
    }
    updateControls();

    if (requestedByFlash) {
        if (result.ready()) {
            confirmAndFlash();
        } else {
            QMessageBox::warning(
                this, tr("Device preflight failed"),
                tr("Flashing has not started and no flash memory was changed.\n\n%1\n\n%2")
                    .arg(result.message, result.details));
        }
    } else if (result.ready() && m_firmwareReady) {
        showProgrammingStep();
    }
}

void FirmwareRecoveryPage::startFlashing()
{
    if (!m_firmwareReady || !m_deviceReady || m_flashing
        || m_probeWatcher || m_hostBusy || m_completed)
        return;
    beginDeviceProbe(true);
}

void FirmwareRecoveryPage::confirmAndFlash()
{
    const auto answer = QMessageBox::warning(
        this, tr("Flash fresh AT32 controller"),
        tr("The firmware and device preflight checks passed. GreaseGUI will erase only the flash pages "
           "used by official firmware %1, program them, and read back every byte.\n\n"
           "Do not unplug USB or close GreaseGUI until verification finishes.\n\n"
           "Target: AT32 ROM DFU 2e3c:df11\nAddresses: %2\n\nContinue?")
            .arg(m_releaseTag, rangeSummary(m_image)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        m_operationStatus->setText(tr("Programming cancelled before any flash memory was changed."));
        updateControls();
        return;
    }

    setDestructiveOperation(true);
    m_deviceReady = false;
    m_operationStatus->setText(tr("Programming is active. Do not disconnect USB or close this window."));
    m_deviceStatus->setText(tr("In use: AT32 ROM DFU passed final preflight."));
    m_progress->setRange(0, 0);
    m_progress->setVisible(true);
    appendDetail(tr("Starting guarded erase, program, and byte-for-byte read-back verification."));

    const DfuSeImage image = m_image;
    auto *watcher = new QFutureWatcher<QString>(this);
    m_flashWatcher = watcher;
    connect(watcher, &QFutureWatcher<QString>::finished,
            this, &FirmwareRecoveryPage::flashFinished);
    watcher->setFuture(QtConcurrent::run([this, image] {
        try {
            At32DfuFlasher::flashAndVerify(
                image,
                [this](const QString &message) {
                    QMetaObject::invokeMethod(this, [this, message] {
                        appendDetail(message);
                        m_operationStatus->setText(message.section('\n', 0, 0));
                    }, Qt::QueuedConnection);
                },
                [this](qsizetype current, qsizetype total) {
                    QMetaObject::invokeMethod(this, [this, current, total] {
                        m_progress->setRange(0, int(total));
                        m_progress->setValue(int(current));
                    }, Qt::QueuedConnection);
                });
            return QString();
        } catch (const std::exception &error) {
            return QString::fromUtf8(error.what());
        } catch (...) {
            return tr("Unknown flashing error");
        }
    }));
}

void FirmwareRecoveryPage::flashFinished()
{
    QFutureWatcher<QString> *watcher = m_flashWatcher;
    if (!watcher)
        return;
    const QString error = watcher->result();
    m_flashWatcher = nullptr;
    watcher->deleteLater();
    m_completed = error.isEmpty();
    setDestructiveOperation(false);

    if (error.isEmpty()) {
        m_operationStatus->setText(tr("Firmware programmed and read back successfully."));
        m_deviceStatus->setText(tr("Verified. Disconnect USB before removing the DFU–3V3 jumper."));
        m_progress->setRange(0, 1);
        m_progress->setValue(1);
        appendDetail(tr("SUCCESS: Every programmed byte matched during read-back verification."));
        showCompletionStep();
    } else {
        m_operationStatus->setText(tr("Programming did not complete: %1").arg(error));
        m_deviceStatus->setText(tr("Connection must be checked again before retrying."));
        appendDetail(tr("FAILED: %1\nKeep the DFU–3V3 jumper installed and retry. The ROM bootloader was not modified.")
                         .arg(error));
        QMessageBox::critical(
            this, tr("Programming failed"),
            tr("This page will remain available and flashing can be retried after Step 2 passes again.\n\n"
               "%1\n\nKeep the board in DFU mode. Do not attempt to boot until programming and verification succeed.")
                .arg(error));
    }
    updateControls();
}

void FirmwareRecoveryPage::appendDetail(const QString &text)
{
    m_details->appendPlainText(text.trimmed());
}

void FirmwareRecoveryPage::setFirmwareFailure(const QString &message)
{
    m_firmwareReady = false;
    m_firmwareStatus->setText(tr("Not ready: %1").arg(message));
    m_operationStatus->setText(tr("Firmware validation failed. Correct the network problem and retry."));
    m_progress->setVisible(false);
    m_downloadButton->setVisible(true);
    appendDetail(tr("FIRMWARE ERROR: %1").arg(message));
    showPreparationStep();
    updateControls();
}

void FirmwareRecoveryPage::showPreparationStep()
{
    if (m_flashing)
        return;
    m_steps->setCurrentWidget(m_preparationPage);
    updateControls();
}

void FirmwareRecoveryPage::showConnectionStep()
{
    if (m_flashing)
        return;
    m_steps->setCurrentWidget(m_connectionPage);
    updateControls();
}

void FirmwareRecoveryPage::showProgrammingStep()
{
    if (!m_firmwareReady || !m_deviceReady || m_flashing || m_completed)
        return;
    m_programmingSummary->setText(tr(
        "Ready to install official firmware <b>%1</b> (%2 bytes) on AT32 ROM DFU 2e3c:df11.<br>"
        "Flash ranges: %3")
        .arg(m_releaseTag).arg(m_image.payloadBytes).arg(rangeSummary(m_image)));
    m_operationStatus->setText(tr("Ready for final preflight and confirmation."));
    m_steps->setCurrentWidget(m_programmingPage);
    updateControls();
}

void FirmwareRecoveryPage::showCompletionStep()
{
    m_steps->setCurrentWidget(m_completionPage);
    updateControls();
}

void FirmwareRecoveryPage::updateControls()
{
    const bool probing = m_probeWatcher != nullptr;
    const bool canFlash = m_firmwareReady && m_deviceReady
        && !probing && !m_flashing && !m_hostBusy && !m_completed
        && m_steps->currentWidget() == m_programmingPage;
    const bool canAdvanceFromConnection = m_deviceReady && m_firmwareReady
        && !probing && !m_hostBusy && !m_completed;
    const bool firmwareCanContinue = m_firmwareReady || m_reply != nullptr;
    m_prepareNextButton->setEnabled(firmwareCanContinue && !probing && !m_flashing
                                    && !m_hostBusy && !m_completed
                                    && m_steps->currentWidget() == m_preparationPage);
    m_flashButton->setEnabled(canFlash);
    m_flashButton->setDefault(canFlash);
    m_connectionBackButton->setEnabled(!probing && !m_flashing && !m_hostBusy && !m_completed);
    m_programmingBackButton->setEnabled(!probing && !m_flashing && !m_hostBusy && !m_completed);
    m_detectButton->setEnabled((!m_deviceReady || canAdvanceFromConnection)
                               && !probing && !m_flashing && !m_hostBusy && !m_completed
                               && m_steps->currentWidget() == m_connectionPage);
    m_detectButton->setText(probing ? tr("Checking contact…")
                                    : canAdvanceFromConnection ? tr("Next")
                                    : m_deviceReady ? tr("Waiting for firmware…")
                                                    : tr("Next: check connection"));
    m_downloadButton->setEnabled(!m_reply && !m_flashing && !m_hostBusy
                                 && !m_completed && m_steps->currentWidget() == m_preparationPage);
    m_doneButton->setEnabled(m_completed && !m_hostBusy);
}

void FirmwareRecoveryPage::setDestructiveOperation(bool active)
{
    m_flashing = active;
    updateControls();
    emit destructiveOperationChanged(active);
}

void FirmwareRecoveryPage::setHostBusy(bool busy)
{
    m_hostBusy = busy;
    updateControls();
}
