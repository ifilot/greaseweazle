// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QMainWindow>

#include "nativerunner.h"

class QCheckBox;
class QCloseEvent;
class QLineEdit;
class QListWidget;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class FirmwareRecoveryPage;
class DiskTrackMapWidget;
class SelectionMenuButton;
class TestingPage;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QWidget *createHomePage();
    QWidget *createReadPage();
    QWidget *createWritePage();
    QWidget *createToolsPage();
    QWidget *createTestingPage();
    QWidget *createFirmwareRecoveryPage();
    QWidget *createPage(const QString &title, const QString &subtitle, QWidget *content);
    QWidget *createFilePicker(QLineEdit *&field, QPushButton *&button);
    SelectionMenuButton *createFormatSelector();
    QToolButton *createBundledImageMenu();
    void addNavigationItem(const QString &label, const QString &iconResource);
    void chooseReadOutput();
    void chooseWriteInput();
    void startRead();
    void startWrite();
    void startErase();
    void refreshDevice();
    void setBusy(bool busy);
    void appendLog(const QString &text);
    void loadSettings();
    void saveSettings();
    void updateDriveSummary();
    void fitWindowToContents();
    void resetBundledImageSelection();
    void updateReadPreview();
    void updateWritePreview();
    QString selectedFormat(const SelectionMenuButton *selector) const;
    QString selectedDrive() const;
    QString deviceOverride() const;

    NativeRunner m_runner;
    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_deviceStatus = nullptr;
    QLabel *m_driveSummary = nullptr;
    QLabel *m_activityLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QPushButton *m_cancelButton = nullptr;
    FirmwareRecoveryPage *m_firmwareRecovery = nullptr;
    TestingPage *m_testingPage = nullptr;

    QLineEdit *m_readFile = nullptr;
    SelectionMenuButton *m_readFormat = nullptr;
    QLineEdit *m_readTracks = nullptr;
    QSpinBox *m_readRevolutions = nullptr;
    QSpinBox *m_readRetries = nullptr;
    QCheckBox *m_readNoClobber = nullptr;
    DiskTrackMapWidget *m_readPreview = nullptr;

    QLineEdit *m_writeFile = nullptr;
    QToolButton *m_bundledImages = nullptr;
    SelectionMenuButton *m_writeFormat = nullptr;
    QLineEdit *m_writeTracks = nullptr;
    QSpinBox *m_writeRetries = nullptr;
    QCheckBox *m_writePreErase = nullptr;
    QCheckBox *m_writeVerify = nullptr;
    DiskTrackMapWidget *m_writePreview = nullptr;

    SelectionMenuButton *m_drive = nullptr;
    QList<QWidget *> m_actionWidgets;
    bool m_recoveryBusy = false;
    bool m_testingBusy = false;
    enum class DiskOperation { None, Read, Write };
    DiskOperation m_diskOperation = DiskOperation::None;
};
