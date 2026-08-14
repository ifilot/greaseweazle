// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "testingpage.h"

#include "diskformats.h"
#include "disktrackmapwidget.h"
#include "nativerunner.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRandomGenerator>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace {

QLabel *wrappedLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    return label;
}

QLabel *stepLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setProperty("muted", true);
    return label;
}

QLabel *titleLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setProperty("heroTitle", true);
    return label;
}

QHBoxLayout *buttonRow()
{
    auto *layout = new QHBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    return layout;
}

void addTestingHeader(QVBoxLayout *layout, const QString &title, const QString &subtitle)
{
    auto *pageTitle = new QLabel(title);
    pageTitle->setProperty("pageTitle", true);
    layout->addWidget(pageTitle);
    auto *pageSubtitle = wrappedLabel(subtitle);
    pageSubtitle->setProperty("muted", true);
    layout->addWidget(pageSubtitle);
    layout->addSpacing(12);
}

} // namespace

TestingPage::TestingPage(NativeRunner *runner, ValueProvider portProvider,
                         ValueProvider driveProvider, ValueProvider driveLabelProvider,
                         QWidget *parent)
    : QWidget(parent), m_runner(runner), m_portProvider(std::move(portProvider)),
      m_driveProvider(std::move(driveProvider)),
      m_driveLabelProvider(std::move(driveLabelProvider))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_steps = new QStackedWidget;
    m_steps->setObjectName(QStringLiteral("testingSteps"));

    m_erasePage = new QWidget;
    auto *eraseLayout = new QHBoxLayout(m_erasePage);
    eraseLayout->setContentsMargins(34, 26, 34, 24);
    eraseLayout->setSpacing(24);
    auto *eraseLeft = new QVBoxLayout;
    eraseLeft->setSpacing(12);
    addTestingHeader(
        eraseLeft, tr("Testing"),
        tr("Run a continuous Greaseweazle and 3.5-inch drive test by blanking, writing, and independently reading a known 1.44 MB disk."));
    eraseLeft->addWidget(stepLabel(tr("Step 1 of 3")));
    eraseLeft->addWidget(titleLabel(tr("Blank the test disk")));
    auto *danger = wrappedLabel(tr(
        "<b>Warning — this test permanently destroys all data on the inserted floppy.</b><br>"
        "Use only an expendable 3.5-inch HD disk. Confirm that the selected drive is correct and that "
        "the disk is not write-protected (the write-protect opening must be closed)."));
    danger->setProperty("danger", true);
    eraseLeft->addWidget(danger);
    eraseLeft->addWidget(wrappedLabel(tr(
        "Insert the test disk and leave it in the drive. After one confirmation, GreaseGUI will "
        "automatically erase all 160 tracks, write known test data, and read every sector back.")));
    m_eraseStatus = wrappedLabel(tr("Ready to run all three stages on the disk selected in the header."));
    m_eraseStatus->setObjectName(QStringLiteral("testEraseStatus"));
    m_eraseStatus->setProperty("muted", true);
    eraseLeft->addWidget(m_eraseStatus);
    eraseLeft->addStretch();
    m_eraseMap = new DiskTrackMapWidget(DiskTrackMapWidget::Phase::Erase);
    m_eraseMap->setGeometry(DiskFormats::geometry(QStringLiteral("ibm.1440"), {}));
    m_eraseMap->setObjectName(QStringLiteral("testEraseTrackMap"));
    auto *eraseButtons = buttonRow();
    eraseButtons->addStretch();
    m_eraseButton = new QPushButton(tr("Run complete test…"));
    m_eraseButton->setObjectName(QStringLiteral("testEraseButton"));
    m_eraseButton->setProperty("destructive", true);
    m_eraseButton->setMinimumHeight(38);
    eraseButtons->addWidget(m_eraseButton);
    eraseLeft->addLayout(eraseButtons);
    eraseLayout->addLayout(eraseLeft, 1);
    eraseLayout->addWidget(m_eraseMap);
    m_steps->addWidget(m_erasePage);

    m_writePage = new QWidget;
    auto *writeLayout = new QHBoxLayout(m_writePage);
    writeLayout->setContentsMargins(34, 26, 34, 24);
    writeLayout->setSpacing(24);
    auto *writeLeft = new QVBoxLayout;
    writeLeft->setSpacing(12);
    addTestingHeader(
        writeLeft, tr("Testing"),
        tr("The complete test is running automatically. Keep the disk inserted until the final result is shown."));
    writeLeft->addWidget(stepLabel(tr("Step 2 of 3")));
    writeLeft->addWidget(titleLabel(tr("Write known test data")));
    writeLeft->addWidget(wrappedLabel(tr(
        "GreaseGUI will write a newly generated 1,474,560-byte image using the IBM PC 1.44 MB geometry: "
        "80 cylinders, two heads, 18 sectors per track, and 512 bytes per sector.")));
    auto *writeNotice = wrappedLabel(tr(
        "Do not remove the disk, disconnect USB, or turn off the floppy drive while writing."));
    writeNotice->setProperty("warning", true);
    writeLeft->addWidget(writeNotice);
    m_writeTarget = wrappedLabel({});
    m_writeTarget->setProperty("muted", true);
    writeLeft->addWidget(m_writeTarget);
    m_writeStatus = wrappedLabel(tr("Ready to write the test image."));
    m_writeStatus->setObjectName(QStringLiteral("testWriteStatus"));
    m_writeStatus->setProperty("muted", true);
    writeLeft->addWidget(m_writeStatus);
    writeLeft->addStretch();
    m_writeMap = new DiskTrackMapWidget(DiskTrackMapWidget::Phase::Write);
    m_writeMap->setGeometry(DiskFormats::geometry(QStringLiteral("ibm.1440"), {}));
    m_writeMap->setObjectName(QStringLiteral("testWriteTrackMap"));
    auto *writeButtons = buttonRow();
    writeButtons->addStretch();
    m_writeResetButton = new QPushButton(tr("Start over"));
    m_writeResetButton->setObjectName(QStringLiteral("testWriteResetButton"));
    writeButtons->addWidget(m_writeResetButton);
    writeLeft->addLayout(writeButtons);
    writeLayout->addLayout(writeLeft, 1);
    writeLayout->addWidget(m_writeMap);
    m_steps->addWidget(m_writePage);

    m_verifyPage = new QWidget;
    auto *verifyLayout = new QHBoxLayout(m_verifyPage);
    verifyLayout->setContentsMargins(34, 26, 34, 24);
    verifyLayout->setSpacing(24);
    auto *verifyLeft = new QVBoxLayout;
    verifyLeft->setSpacing(12);
    addTestingHeader(
        verifyLeft, tr("Testing"),
        tr("The complete test is running automatically. Keep the disk inserted until the final result is shown."));
    verifyLeft->addWidget(stepLabel(tr("Step 3 of 3")));
    verifyLeft->addWidget(titleLabel(tr("Read and verify every sector")));
    verifyLeft->addWidget(wrappedLabel(tr(
        "GreaseGUI will independently read all 160 tracks and compare every byte with the known test "
        "image. A pass confirms that the interface, drive, write path, and read path completed this test successfully.")));
    m_verifyTarget = wrappedLabel({});
    m_verifyTarget->setProperty("muted", true);
    verifyLeft->addWidget(m_verifyTarget);
    m_verifyStatus = wrappedLabel(tr("Ready to read and compare the test disk."));
    m_verifyStatus->setObjectName(QStringLiteral("testVerifyStatus"));
    m_verifyStatus->setProperty("muted", true);
    verifyLeft->addWidget(m_verifyStatus);
    verifyLeft->addStretch();
    m_verifyMap = new DiskTrackMapWidget(DiskTrackMapWidget::Phase::Verify);
    m_verifyMap->setGeometry(DiskFormats::geometry(QStringLiteral("ibm.1440"), {}));
    m_verifyMap->setObjectName(QStringLiteral("testVerifyTrackMap"));
    auto *verifyButtons = buttonRow();
    verifyButtons->addStretch();
    m_resetButton = new QPushButton(tr("Start another test"));
    m_resetButton->setObjectName(QStringLiteral("testResetButton"));
    verifyButtons->addWidget(m_resetButton);
    verifyLeft->addLayout(verifyButtons);
    verifyLayout->addLayout(verifyLeft, 1);
    verifyLayout->addWidget(m_verifyMap);
    m_steps->addWidget(m_verifyPage);

    layout->addWidget(m_steps);

    connect(m_eraseButton, &QPushButton::clicked, this, &TestingPage::startErase);
    connect(m_writeResetButton, &QPushButton::clicked,
            this, &TestingPage::resetWorkflow);
    connect(m_resetButton, &QPushButton::clicked, this, &TestingPage::resetWorkflow);
    connect(m_runner, &NativeRunner::progressChanged, this, [this](int current, int total) {
        switch (m_operation) {
        case Operation::Erase: m_eraseMap->setProgress(current, total); break;
        case Operation::Write: m_writeMap->setProgress(current, total); break;
        case Operation::Verify: m_verifyMap->setProgress(current, total); break;
        case Operation::None: break;
        }
    });
    connect(m_runner, &NativeRunner::finished, this, &TestingPage::runnerFinished);

    updateControls();
}

void TestingPage::startErase()
{
    if (m_operation != Operation::None || m_hostBusy || m_runner->isRunning())
        return;

    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Critical);
    confirmation.setWindowTitle(tr("Run the complete destructive test?"));
    confirmation.setText(tr("All data on the disk in %1 will be permanently erased.")
                             .arg(m_driveLabelProvider()));
    confirmation.setInformativeText(tr(
        "Use only an expendable 3.5-inch HD disk. GreaseGUI will automatically erase, write, and "
        "read the disk. Keep it inserted until the final result is shown."));
    auto *erase = confirmation.addButton(tr("Run complete test"), QMessageBox::DestructiveRole);
    confirmation.addButton(QMessageBox::Cancel);
    confirmation.setDefaultButton(QMessageBox::Cancel);
    confirmation.exec();
    if (confirmation.clickedButton() != erase)
        return;

    m_targetDrive = m_driveProvider();
    m_targetDriveLabel = m_driveLabelProvider();
    m_erased = false;
    m_written = false;
    m_verified = false;
    quint64 nextPatternSeed = 0;
    do {
        nextPatternSeed = QRandomGenerator::system()->generate64();
    } while (nextPatternSeed == 0 || nextPatternSeed == m_patternSeed);
    m_patternSeed = nextPatternSeed;
    m_workflowActive = true;
    m_eraseMap->start();
    m_writeMap->reset();
    m_verifyMap->reset();
    setStatus(m_eraseStatus, tr("Erasing all 160 test tracks. Do not remove the disk."), "warning");
    setOperation(Operation::Erase);
    m_runner->eraseTestDisk(m_portProvider(), m_targetDrive);
}

void TestingPage::startWrite()
{
    if (!m_workflowActive || !m_erased || m_operation != Operation::None
        || m_hostBusy || m_runner->isRunning())
        return;
    if (!ensureSameDrive()) {
        m_workflowActive = false;
        setStatus(m_writeStatus,
                  tr("The automatic test stopped because the selected drive changed."),
                  "danger");
        emit operationActiveChanged(false);
        updateControls();
        return;
    }
    m_written = false;
    m_verified = false;
    m_writeMap->start();
    m_verifyMap->reset();
    setStatus(m_writeStatus, tr("Writing the newly generated 1.44 MB test image. Do not remove the disk."), "warning");
    setOperation(Operation::Write);
    m_runner->writeTestDisk(m_portProvider(), m_targetDrive, m_patternSeed);
}

void TestingPage::startVerify()
{
    if (!m_workflowActive || !m_written || m_operation != Operation::None
        || m_hostBusy || m_runner->isRunning())
        return;
    if (!ensureSameDrive()) {
        m_workflowActive = false;
        setStatus(m_verifyStatus,
                  tr("The automatic test stopped because the selected drive changed."),
                  "danger");
        emit operationActiveChanged(false);
        updateControls();
        return;
    }
    m_verified = false;
    m_verifyMap->start();
    setStatus(m_verifyStatus, tr("Reading and comparing every sector…"), "warning");
    setOperation(Operation::Verify);
    m_runner->verifyTestDisk(m_portProvider(), m_targetDrive, m_patternSeed);
}

void TestingPage::runnerFinished(bool success, const QString &error)
{
    if (m_operation == Operation::None)
        return;

    const Operation completedOperation = m_operation;
    m_operation = Operation::None;

    if (completedOperation == Operation::Erase) {
        m_eraseMap->finish(success);
        m_erased = success;
        m_written = false;
        m_verified = false;
        setStatus(m_eraseStatus,
                  success ? tr("Step 1 passed: all 160 tracks were erased. Continuing automatically…")
                          : tr("Blanking failed: %1").arg(error),
                  success ? "success" : "danger");
        if (success) {
            m_writeTarget->setText(tr("Test target: %1\nPattern ID: %2")
                .arg(m_targetDriveLabel)
                .arg(m_patternSeed, 16, 16, QLatin1Char('0')));
            setStatus(m_writeStatus, tr("Preparing to write this run's new test pattern…"), "warning");
            m_steps->setCurrentWidget(m_writePage);
            QTimer::singleShot(0, this, &TestingPage::startWrite);
        }
    } else if (completedOperation == Operation::Write) {
        m_writeMap->finish(success);
        m_written = success;
        m_verified = false;
        setStatus(m_writeStatus,
                  success ? tr("Step 2 passed: the complete test image was written. Continuing automatically…")
                          : tr("Writing failed: %1").arg(error),
                  success ? "success" : "danger");
        if (success) {
            m_verifyTarget->setText(tr("Test target: %1\nPattern ID: %2")
                .arg(m_targetDriveLabel)
                .arg(m_patternSeed, 16, 16, QLatin1Char('0')));
            setStatus(m_verifyStatus, tr("Preparing to read and compare every sector…"), "warning");
            m_steps->setCurrentWidget(m_verifyPage);
            QTimer::singleShot(0, this, &TestingPage::startVerify);
        }
    } else {
        m_verifyMap->finish(success);
        m_verified = success;
        setStatus(m_verifyStatus,
                  success
                      ? tr("TEST PASSED — all 1,474,560 bytes matched the expected test data.")
                      : tr("TEST FAILED — the disk could not be read back exactly: %1").arg(error),
                  success ? "success" : "danger");
    }

    if (!success || completedOperation == Operation::Verify) {
        m_workflowActive = false;
        emit operationActiveChanged(false);
    }
    updateControls();
}

void TestingPage::resetWorkflow()
{
    if (m_operation != Operation::None || m_hostBusy)
        return;
    m_targetDrive.clear();
    m_targetDriveLabel.clear();
    m_erased = false;
    m_written = false;
    m_verified = false;
    m_workflowActive = false;
    m_eraseMap->reset();
    m_writeMap->reset();
    m_verifyMap->reset();
    setStatus(m_eraseStatus, tr("Ready to run all three stages on the disk selected in the header."));
    setStatus(m_writeStatus, tr("Ready to write the test image."));
    setStatus(m_verifyStatus, tr("Ready to read and compare the test disk."));
    m_steps->setCurrentWidget(m_erasePage);
    updateControls();
}

bool TestingPage::ensureSameDrive()
{
    if (m_driveProvider() == m_targetDrive)
        return true;
    QMessageBox::warning(
        this, tr("Selected drive changed"),
        tr("This test began on %1. Select that same drive in the header before continuing, or start another test.")
            .arg(m_targetDriveLabel));
    return false;
}

void TestingPage::setOperation(Operation operation)
{
    m_operation = operation;
    updateControls();
    if (operation != Operation::None)
        emit operationActiveChanged(true);
}

void TestingPage::setStatus(QLabel *label, const QString &text, const char *state)
{
    label->setText(text);
    label->setProperty("muted", state == nullptr);
    label->setProperty("warning", state && qstrcmp(state, "warning") == 0);
    label->setProperty("success", state && qstrcmp(state, "success") == 0);
    label->setProperty("danger", state && qstrcmp(state, "danger") == 0);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

void TestingPage::setHostBusy(bool busy)
{
    m_hostBusy = busy;
    updateControls();
}

void TestingPage::updateControls()
{
    const bool idle = m_operation == Operation::None && !m_hostBusy && !m_runner->isRunning();
    m_eraseButton->setEnabled(idle && !m_workflowActive);
    const bool writeFailed = idle && !m_workflowActive
        && !m_targetDrive.isEmpty() && !m_written;
    m_writeResetButton->setVisible(writeFailed);
    m_writeResetButton->setEnabled(writeFailed);
    const bool verifyFinished = idle && !m_workflowActive
        && !m_targetDrive.isEmpty();
    m_resetButton->setVisible(verifyFinished);
    m_resetButton->setEnabled(verifyFinished);
}
