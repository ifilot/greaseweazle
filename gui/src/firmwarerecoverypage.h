// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "at32dfuflasher.h"

#include <QWidget>

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QUrl;

template<typename T> class QFutureWatcher;

class FirmwareRecoveryPage final : public QWidget
{
    Q_OBJECT

public:
    explicit FirmwareRecoveryPage(QWidget *parent = nullptr);
    ~FirmwareRecoveryPage() override;

    void setHostBusy(bool busy);

signals:
    void destructiveOperationChanged(bool active);
    void finished();

private:
    enum class DownloadStage { Metadata, Archive };

    void downloadLatestRelease();
    void beginRequest(const QUrl &url, DownloadStage stage);
    void requestFinished();
    void beginDeviceProbe(bool requestedByFlash = false);
    void deviceProbeFinished();
    void startFlashing();
    void confirmAndFlash();
    void flashFinished();
    void appendDetail(const QString &text);
    void setFirmwareFailure(const QString &message);
    void showPreparationStep();
    void showConnectionStep();
    void showProgrammingStep();
    void showCompletionStep();
    void updateControls();
    void setDestructiveOperation(bool active);

    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_reply = nullptr;
    QFutureWatcher<At32DfuFlasher::ProbeResult> *m_probeWatcher = nullptr;
    QFutureWatcher<QString> *m_flashWatcher = nullptr;
    DownloadStage m_downloadStage = DownloadStage::Metadata;
    QByteArray m_download;
    DfuSeImage m_image;
    QString m_releaseTag;
    QString m_archivePath;
    QString m_lastProbeDetails;
    bool m_firmwareReady = false;
    bool m_deviceReady = false;
    bool m_probeRequestedByFlash = false;
    bool m_flashing = false;
    bool m_hostBusy = false;
    bool m_completed = false;

    QStackedWidget *m_steps = nullptr;
    QWidget *m_preparationPage = nullptr;
    QWidget *m_connectionPage = nullptr;
    QWidget *m_programmingPage = nullptr;
    QWidget *m_completionPage = nullptr;
    QLabel *m_firmwareStatus = nullptr;
    QLabel *m_deviceStatus = nullptr;
    QLabel *m_deviceDetails = nullptr;
    QLabel *m_programmingSummary = nullptr;
    QLabel *m_operationStatus = nullptr;
    QProgressBar *m_progress = nullptr;
    QPlainTextEdit *m_details = nullptr;
    QPushButton *m_prepareNextButton = nullptr;
    QPushButton *m_detectButton = nullptr;
    QPushButton *m_downloadButton = nullptr;
    QPushButton *m_connectionBackButton = nullptr;
    QPushButton *m_programmingBackButton = nullptr;
    QPushButton *m_flashButton = nullptr;
    QPushButton *m_doneButton = nullptr;
};
