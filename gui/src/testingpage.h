// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class DiskTrackMapWidget;
class NativeRunner;
class QPushButton;
class QStackedWidget;

class TestingPage final : public QWidget
{
    Q_OBJECT

public:
    using ValueProvider = std::function<QString()>;

    TestingPage(NativeRunner *runner, ValueProvider portProvider,
                ValueProvider driveProvider, ValueProvider driveLabelProvider,
                QWidget *parent = nullptr);

    void setHostBusy(bool busy);

signals:
    void operationActiveChanged(bool active);

private slots:
    void startErase();
    void startWrite();
    void startVerify();
    void runnerFinished(bool success, const QString &error);
    void resetWorkflow();

private:
    enum class Operation { None, Erase, Write, Verify };

    bool ensureSameDrive();
    void setOperation(Operation operation);
    void setStatus(QLabel *label, const QString &text, const char *state = nullptr);
    void updateControls();

    NativeRunner *m_runner = nullptr;
    ValueProvider m_portProvider;
    ValueProvider m_driveProvider;
    ValueProvider m_driveLabelProvider;
    QStackedWidget *m_steps = nullptr;
    QWidget *m_erasePage = nullptr;
    QWidget *m_writePage = nullptr;
    QWidget *m_verifyPage = nullptr;
    QLabel *m_eraseStatus = nullptr;
    QLabel *m_writeStatus = nullptr;
    QLabel *m_verifyStatus = nullptr;
    QLabel *m_writeTarget = nullptr;
    QLabel *m_verifyTarget = nullptr;
    DiskTrackMapWidget *m_eraseMap = nullptr;
    DiskTrackMapWidget *m_writeMap = nullptr;
    DiskTrackMapWidget *m_verifyMap = nullptr;
    QPushButton *m_eraseButton = nullptr;
    QPushButton *m_writeResetButton = nullptr;
    QPushButton *m_resetButton = nullptr;
    Operation m_operation = Operation::None;
    QString m_targetDrive;
    QString m_targetDriveLabel;
    bool m_erased = false;
    bool m_written = false;
    bool m_verified = false;
    bool m_hostBusy = false;
    bool m_workflowActive = false;
    quint64 m_patternSeed = 0;
};
