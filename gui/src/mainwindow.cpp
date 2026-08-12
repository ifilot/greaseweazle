// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mainwindow.h"

#include "aboutdialog.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QLabel *mutedLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    label->setProperty("muted", true);
    return label;
}

QIcon whiteButtonIcon(const QString &resource)
{
    // Keep a 4x raster in the QIcon so symbolic artwork remains sharp on
    // high-DPI displays after it is recolored for dark buttons.
    QPixmap pixmap = QIcon(resource).pixmap(72, 72);
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), Qt::white);
    return QIcon(pixmap);
}

void setButtonIcon(QAbstractButton *button, const QString &resource)
{
    button->setIcon(whiteButtonIcon(resource));
    button->setIconSize(QSize(18, 18));
    button->setProperty("iconButton", true);
    if (!button->text().isEmpty())
        button->setText(QStringLiteral("  ") + button->text());
}

QPushButton *primaryButton(const QString &text, const QString &icon = {})
{
    auto *button = new QPushButton(text);
    button->setProperty("primary", true);
    button->setMinimumHeight(42);
    if (!icon.isEmpty())
        setButtonIcon(button, icon);
    return button;
}

void addFormRow(QFormLayout *form, const QString &label, QWidget *field,
                const QString &hint = {})
{
    if (hint.isEmpty()) {
        form->addRow(label, field);
        return;
    }

    auto *container = new QWidget;
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(field);
    layout->addWidget(mutedLabel(hint));
    form->addRow(label, container);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("GreaseGUI — Greaseweazle Floppy Disk Toolbox"));
    resize(1100, 760);
    setMinimumSize(880, 640);

    QFile styleFile(QStringLiteral(":/style/application.qss"));
    if (styleFile.open(QIODevice::ReadOnly))
        qApp->setStyleSheet(QString::fromUtf8(styleFile.readAll()));

    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QFrame;
    header->setObjectName(QStringLiteral("appHeader"));
    auto *headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(22, 11, 22, 13);
    headerLayout->setSpacing(9);

    auto *interfaceHeader = new QHBoxLayout;
    interfaceHeader->setSpacing(9);
    auto *brandIcon = new QLabel;
    brandIcon->setPixmap(QIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg")).pixmap(28, 28));
    auto *brand = new QLabel(tr("Interface"));
    brand->setObjectName(QStringLiteral("brandLabel"));
    interfaceHeader->addWidget(brandIcon);
    interfaceHeader->addWidget(brand);
    interfaceHeader->addStretch();

    m_driveSummary = new QLabel;
    m_driveSummary->setObjectName(QStringLiteral("driveSummary"));
    interfaceHeader->addWidget(m_driveSummary);

    m_deviceStatus = new QLabel(tr("Checking device…"));
    m_deviceStatus->setObjectName(QStringLiteral("deviceStatus"));
    interfaceHeader->addWidget(m_deviceStatus);
    headerLayout->addLayout(interfaceHeader);

    auto *interfaceControls = new QHBoxLayout;
    interfaceControls->setContentsMargins(37, 0, 0, 0);
    interfaceControls->setSpacing(14);

    auto *deviceField = new QWidget;
    auto *deviceFieldLayout = new QVBoxLayout(deviceField);
    deviceFieldLayout->setContentsMargins(0, 0, 0, 0);
    deviceFieldLayout->setSpacing(3);
    auto *deviceLabel = new QLabel(tr("Greaseweazle connection"));
    deviceLabel->setProperty("headerFieldLabel", true);
    auto *connectionMethod = new QLabel(tr("USB — detected automatically"));
    connectionMethod->setObjectName(QStringLiteral("connectionMethod"));
    connectionMethod->setMinimumWidth(270);
    connectionMethod->setToolTip(tr("GreaseGUI automatically finds the connected Greaseweazle USB device."));
    deviceFieldLayout->addWidget(deviceLabel);
    deviceFieldLayout->addWidget(connectionMethod);

    auto *driveField = new QWidget;
    auto *driveFieldLayout = new QVBoxLayout(driveField);
    driveFieldLayout->setContentsMargins(0, 0, 0, 0);
    driveFieldLayout->setSpacing(3);
    auto *driveLabel = new QLabel(tr("Floppy drive hookup"));
    driveLabel->setProperty("headerFieldLabel", true);
    m_drive = new QComboBox;
    m_drive->setMinimumWidth(310);
    m_drive->setIconSize(QSize(20, 20));
    const QIcon floppyIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg"));
    const QIcon removableDriveIcon(QStringLiteral(":/icons/drive-removable-media-symbolic.svg"));
    m_drive->addItem(floppyIcon, tr("PC cable — Drive A (after the cable twist)"), QStringLiteral("A"));
    m_drive->addItem(floppyIcon, tr("PC cable — Drive B (before the cable twist)"), QStringLiteral("B"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 0"), QStringLiteral("0"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 1"), QStringLiteral("1"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 2"), QStringLiteral("2"));
    m_drive->setMaxVisibleItems(m_drive->count());
    m_drive->view()->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    driveFieldLayout->addWidget(driveLabel);
    driveFieldLayout->addWidget(m_drive);

    auto *connectButton = primaryButton(tr("Connect"), QStringLiteral(":/icons/view-refresh-symbolic.svg"));
    connectButton->setToolTip(tr("Find the connected Greaseweazle and read its information."));
    connect(connectButton, &QPushButton::clicked, this, &MainWindow::refreshDevice);
    connect(m_drive, &QComboBox::currentIndexChanged, this, [this](int) {
        updateDriveSummary();
        saveSettings();
    });
    m_actionWidgets << connectButton;

    interfaceControls->addWidget(deviceField);
    interfaceControls->addWidget(driveField);
    interfaceControls->addWidget(connectButton, 0, Qt::AlignBottom);
    interfaceControls->addStretch();
    headerLayout->addLayout(interfaceControls);
    root->addWidget(header);

    auto *mainArea = new QWidget;
    auto *mainLayout = new QHBoxLayout(mainArea);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    m_navigation = new QListWidget;
    m_navigation->setObjectName(QStringLiteral("navigation"));
    m_navigation->setFixedWidth(210);
    m_navigation->setIconSize(QSize(22, 22));
    m_navigation->setSpacing(2);
    addNavigationItem(tr("Home"), QStringLiteral(":/icons/dialog-information-symbolic.svg"));
    addNavigationItem(tr("Read a disk"), QStringLiteral(":/icons/document-save-symbolic.svg"));
    addNavigationItem(tr("Write a disk"), QStringLiteral(":/icons/document-open-symbolic.svg"));
    addNavigationItem(tr("Disk tools"), QStringLiteral(":/icons/media-floppy-symbolic.svg"));
    mainLayout->addWidget(m_navigation);

    m_pages = new QStackedWidget;
    m_pages->addWidget(createHomePage());
    m_pages->addWidget(createReadPage());
    m_pages->addWidget(createWritePage());
    m_pages->addWidget(createToolsPage());
    mainLayout->addWidget(m_pages, 1);
    root->addWidget(mainArea, 1);

    auto *activity = new QFrame;
    activity->setObjectName(QStringLiteral("activityPanel"));
    auto *activityLayout = new QVBoxLayout(activity);
    activityLayout->setContentsMargins(18, 8, 18, 10);
    activityLayout->setSpacing(5);
    auto *activityHeader = new QHBoxLayout;
    auto *activityTitle = new QLabel(tr("Activity"));
    activityTitle->setProperty("sectionTitle", true);
    m_activityLabel = mutedLabel(tr("Ready"));
    m_activityLabel->setWordWrap(false);
    m_activityLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
    m_progress = new QProgressBar;
    m_progress->setFixedWidth(190);
    m_progress->setTextVisible(false);
    m_progress->setRange(0, 1);
    m_progress->setValue(0);
    m_cancelButton = new QPushButton(tr("Cancel"));
    setButtonIcon(m_cancelButton, QStringLiteral(":/icons/process-stop-symbolic.svg"));
    m_cancelButton->setVisible(false);
    connect(m_cancelButton, &QPushButton::clicked, &m_runner, &NativeRunner::cancel);
    activityHeader->addWidget(activityTitle);
    activityHeader->addWidget(m_activityLabel);
    activityHeader->addStretch();
    activityHeader->addWidget(m_progress);
    activityHeader->addWidget(m_cancelButton);
    activityLayout->addLayout(activityHeader);

    m_log = new QPlainTextEdit;
    m_log->setObjectName(QStringLiteral("activityLog"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(3000);
    m_log->setFixedHeight(108);
    m_log->setPlaceholderText(tr("Commands and device messages will appear here."));
    activityLayout->addWidget(m_log);
    root->addWidget(activity);

    setCentralWidget(central);

    auto *fileMenu = menuBar()->addMenu(tr("&File"));
    auto *openAction = fileMenu->addAction(
        QIcon(QStringLiteral(":/icons/document-open-symbolic.svg")), tr("&Open…"));
    openAction->setShortcut(QKeySequence::Open);
    openAction->setStatusTip(tr("Open a disk image for writing"));
    connect(openAction, &QAction::triggered, this, &MainWindow::chooseWriteInput);
    fileMenu->addSeparator();
    auto *closeAction = fileMenu->addAction(
        QIcon(QStringLiteral(":/icons/application-exit-symbolic.svg")), tr("&Close"));
    closeAction->setShortcut(QKeySequence::Close);
    closeAction->setStatusTip(tr("Close GreaseGUI"));
    connect(closeAction, &QAction::triggered, this, &QWidget::close);

    auto *helpMenu = menuBar()->addMenu(tr("&Help"));
    auto *aboutAction = helpMenu->addAction(
        QIcon(QStringLiteral(":/icons/dialog-information-symbolic.svg")), tr("&About"));
    connect(aboutAction, &QAction::triggered, this, [this] {
        AboutDialog(this).exec();
    });

    connect(m_navigation, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_navigation->setCurrentRow(0);

    connect(&m_runner, &NativeRunner::started, this, [this](const QString &activity) {
        appendLog(activity);
        setBusy(true);
    });
    connect(&m_runner, &NativeRunner::outputReceived, this, &MainWindow::appendLog);
    connect(&m_runner, &NativeRunner::progressChanged, this, [this](int current, int total) {
        m_progress->setRange(0, total);
        m_progress->setValue(current);
    });
    connect(&m_runner, &NativeRunner::finished, this, [this](bool success, const QString &error) {
        setBusy(false);
        m_activityLabel->setText(success ? tr("Completed successfully")
                                         : tr("Operation stopped"));
        appendLog(success ? tr("Operation completed successfully.\n")
                          : tr("Operation failed: %1\n").arg(error));
        m_deviceStatus->setText(success ? tr("● Device ready") : tr("● Check device"));
        m_deviceStatus->setProperty("state", success ? QStringLiteral("ready") : QStringLiteral("error"));
        m_deviceStatus->style()->unpolish(m_deviceStatus);
        m_deviceStatus->style()->polish(m_deviceStatus);
    });

    loadSettings();
    updateDriveSummary();
    QTimer::singleShot(250, this, &MainWindow::refreshDevice);
}

void MainWindow::addNavigationItem(const QString &label, const QString &iconResource)
{
    auto *item = new QListWidgetItem(QIcon(iconResource), label);
    item->setSizeHint(QSize(180, 46));
    m_navigation->addItem(item);
}

QWidget *MainWindow::createPage(const QString &title, const QString &subtitle, QWidget *content)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(34, 26, 34, 24);
    layout->setSpacing(8);
    auto *titleLabel = new QLabel(title);
    titleLabel->setProperty("pageTitle", true);
    layout->addWidget(titleLabel);
    layout->addWidget(mutedLabel(subtitle));
    layout->addSpacing(12);
    layout->addWidget(content);
    layout->addStretch();
    return page;
}

QWidget *MainWindow::createHomePage()
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    auto *intro = new QWidget;
    auto *introLayout = new QHBoxLayout(intro);
    introLayout->setContentsMargins(0, 0, 0, 0);
    auto *introIcon = new QLabel;
    introIcon->setPixmap(QIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg")).pixmap(72, 72));
    auto *introText = new QWidget;
    auto *introTextLayout = new QVBoxLayout(introText);
    introTextLayout->setContentsMargins(14, 0, 0, 0);
    auto *headline = new QLabel(tr("Preserve and restore floppy disks"));
    headline->setProperty("heroTitle", true);
    introTextLayout->addWidget(headline);
    introTextLayout->addWidget(mutedLabel(tr("Choose a task below. The application will guide you and show exactly what the device is doing.")));
    introLayout->addWidget(introIcon);
    introLayout->addWidget(introText, 1);
    layout->addWidget(intro);

    auto *quick = new QWidget;
    auto *quickLayout = new QHBoxLayout(quick);
    quickLayout->setContentsMargins(0, 0, 0, 0);
    quickLayout->setSpacing(12);
    auto *read = primaryButton(tr("Read a disk to an image"), QStringLiteral(":/icons/document-save-symbolic.svg"));
    auto *write = primaryButton(tr("Write an image to a disk"), QStringLiteral(":/icons/document-open-symbolic.svg"));
    connect(read, &QPushButton::clicked, this, [this] { m_navigation->setCurrentRow(1); });
    connect(write, &QPushButton::clicked, this, [this] { m_navigation->setCurrentRow(2); });
    quickLayout->addWidget(read);
    quickLayout->addWidget(write);
    layout->addWidget(quick);

    auto *tips = new QWidget;
    auto *tipsLayout = new QVBoxLayout(tips);
    tipsLayout->setContentsMargins(0, 0, 0, 0);
    auto *tipsTitle = new QLabel(tr("Before you begin"));
    tipsTitle->setProperty("sectionTitle", true);
    tipsLayout->addWidget(tipsTitle);
    tipsLayout->addWidget(mutedLabel(tr("Connect the Greaseweazle over USB, connect and power the floppy drive, then insert a disk. Remove the write-enable jumper when handling valuable disks.")));
    layout->addSpacing(12);
    layout->addWidget(tips);

    return createPage(tr("Welcome"), tr("Native, direct Greaseweazle control—no command-line tools required."), content);
}

QWidget *MainWindow::createFilePicker(QLineEdit *&field, QPushButton *&button)
{
    auto *container = new QWidget;
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    field = new QLineEdit;
    field->setClearButtonEnabled(true);
    button = new QPushButton(tr("Browse…"));
    setButtonIcon(button, QStringLiteral(":/icons/document-open-symbolic.svg"));
    layout->addWidget(field, 1);
    layout->addWidget(button);
    return container;
}

QComboBox *MainWindow::createFormatCombo()
{
    auto *combo = new QComboBox;
    combo->setIconSize(QSize(20, 20));
    const QIcon automaticIcon(QStringLiteral(":/icons/preferences-system-symbolic.svg"));
    const QIcon diskIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg"));
    const QIcon fluxIcon(QStringLiteral(":/icons/applications-science-symbolic.svg"));
    combo->addItem(automaticIcon, tr("Automatic — infer from filename"), QString());
    combo->insertSeparator(combo->count());
    combo->addItem(diskIcon, tr("Amiga 3.5\" DD — 880 KB (.adf)"), QStringLiteral("amiga.amigados"));
    combo->addItem(diskIcon, tr("Atari ST 3.5\" DD — 720 KB"), QStringLiteral("atarist.720"));
    combo->addItem(diskIcon, tr("IBM PC 3.5\" HD — 1.44 MB"), QStringLiteral("ibm.1440"));
    combo->addItem(diskIcon, tr("IBM PC 3.5\" DD — 720 KB"), QStringLiteral("ibm.720"));
    combo->addItem(diskIcon, tr("IBM PC 5.25\" HD — 1.2 MB"), QStringLiteral("ibm.1200"));
    combo->addItem(diskIcon, tr("IBM PC 5.25\" DD — 360 KB"), QStringLiteral("ibm.360"));
    combo->insertSeparator(combo->count());
    combo->addItem(fluxIcon, tr("Raw flux — SuperCard Pro (.scp)"), QStringLiteral("__scp__"));
    combo->setMaxVisibleItems(combo->count());
    return combo;
}

QWidget *MainWindow::createReadPage()
{
    auto *formWidget = new QWidget;
    auto *form = new QFormLayout(formWidget);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setHorizontalSpacing(24);
    form->setVerticalSpacing(14);

    QPushButton *browse = nullptr;
    auto *picker = createFilePicker(m_readFile, browse);
    m_readFile->setPlaceholderText(tr("Choose where to save the disk image"));
    connect(browse, &QPushButton::clicked, this, &MainWindow::chooseReadOutput);
    addFormRow(form, tr("Save image as"), picker, tr("The filename extension helps Greaseweazle choose the image type."));

    m_readFormat = createFormatCombo();
    addFormRow(form, tr("Disk format"), m_readFormat, tr("Automatic is best when the image extension uniquely identifies the format."));

    m_readTracks = new QLineEdit;
    m_readTracks->setPlaceholderText(tr("All tracks (recommended)"));
    addFormRow(form, tr("Track range"), m_readTracks, tr("Advanced: for example c=0-79:h=0-1. Leave empty for the complete disk."));

    m_readRevolutions = new QSpinBox;
    m_readRevolutions->setRange(0, 20);
    m_readRevolutions->setSpecialValueText(tr("Automatic"));
    m_readRetries = new QSpinBox;
    m_readRetries->setRange(0, 20);
    m_readRetries->setValue(3);
    auto *readNumbers = new QWidget;
    auto *readNumbersLayout = new QHBoxLayout(readNumbers);
    readNumbersLayout->setContentsMargins(0, 0, 0, 0);
    readNumbersLayout->addWidget(new QLabel(tr("Revolutions")));
    readNumbersLayout->addWidget(m_readRevolutions);
    readNumbersLayout->addSpacing(18);
    readNumbersLayout->addWidget(new QLabel(tr("Retries")));
    readNumbersLayout->addWidget(m_readRetries);
    readNumbersLayout->addStretch();
    addFormRow(form, tr("Read quality"), readNumbers);

    m_readNoClobber = new QCheckBox(tr("Never overwrite an existing image"));
    m_readNoClobber->setChecked(true);
    addFormRow(form, QString(), m_readNoClobber);

    auto *start = primaryButton(tr("Start reading disk"), QStringLiteral(":/icons/media-playback-start-symbolic.svg"));
    connect(start, &QPushButton::clicked, this, &MainWindow::startRead);
    m_actionWidgets << start;
    form->addRow(QString(), start);
    return createPage(tr("Read a disk"), tr("Create an image file from the disk currently in the drive."), formWidget);
}

QWidget *MainWindow::createWritePage()
{
    auto *formWidget = new QWidget;
    auto *form = new QFormLayout(formWidget);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setHorizontalSpacing(24);
    form->setVerticalSpacing(14);

    auto *warning = new QLabel(tr("Writing changes the disk in the drive. Check the selected drive and image carefully."));
    warning->setWordWrap(true);
    warning->setProperty("warning", true);
    form->addRow(warning);

    QPushButton *browse = nullptr;
    auto *picker = createFilePicker(m_writeFile, browse);
    m_writeFile->setPlaceholderText(tr("Choose a disk image to write"));
    connect(browse, &QPushButton::clicked, this, &MainWindow::chooseWriteInput);
    addFormRow(form, tr("Image file"), picker);

    m_writeFormat = createFormatCombo();
    addFormRow(form, tr("Disk format"), m_writeFormat);

    m_writeTracks = new QLineEdit;
    m_writeTracks->setPlaceholderText(tr("All tracks (recommended)"));
    addFormRow(form, tr("Track range"), m_writeTracks, tr("Advanced: leave empty to write the entire image."));

    m_writeRetries = new QSpinBox;
    m_writeRetries->setRange(0, 20);
    m_writeRetries->setValue(3);
    addFormRow(form, tr("Retries"), m_writeRetries);

    auto *writeOptions = new QWidget;
    auto *writeOptionsLayout = new QVBoxLayout(writeOptions);
    writeOptionsLayout->setContentsMargins(0, 0, 0, 0);
    m_writeVerify = new QCheckBox(tr("Verify the disk after writing"));
    m_writeVerify->setChecked(true);
    m_writePreErase = new QCheckBox(tr("Erase each track immediately before writing"));
    writeOptionsLayout->addWidget(m_writeVerify);
    writeOptionsLayout->addWidget(m_writePreErase);
    addFormRow(form, tr("Safety"), writeOptions);

    auto *start = primaryButton(tr("Write image to disk"), QStringLiteral(":/icons/media-playback-start-symbolic.svg"));
    connect(start, &QPushButton::clicked, this, &MainWindow::startWrite);
    m_actionWidgets << start;
    form->addRow(QString(), start);
    return createPage(tr("Write a disk"), tr("Restore a disk image to physical media."), formWidget);
}

QWidget *MainWindow::createToolsPage()
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    auto *infoContent = new QWidget;
    auto *infoLayout = new QHBoxLayout(infoContent);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    auto *infoText = new QWidget;
    auto *infoTextLayout = new QVBoxLayout(infoText);
    infoTextLayout->setContentsMargins(0, 0, 0, 0);
    auto *infoTitle = new QLabel(tr("Device information"));
    infoTitle->setProperty("sectionTitle", true);
    infoTextLayout->addWidget(infoTitle);
    infoTextLayout->addWidget(mutedLabel(tr("Show the directly connected device's firmware, model, clock, and USB connection speed in the activity log.")));
    auto *infoButton = new QPushButton(tr("Refresh information"));
    setButtonIcon(infoButton, QStringLiteral(":/icons/view-refresh-symbolic.svg"));
    connect(infoButton, &QPushButton::clicked, this, &MainWindow::refreshDevice);
    m_actionWidgets << infoButton;
    infoLayout->addWidget(infoText, 1);
    infoLayout->addWidget(infoButton);
    layout->addWidget(infoContent);

    auto *separator = new QFrame;
    separator->setFrameShape(QFrame::HLine);
    separator->setObjectName(QStringLiteral("sectionSeparator"));
    layout->addWidget(separator);

    auto *eraseContent = new QWidget;
    auto *eraseLayout = new QHBoxLayout(eraseContent);
    eraseLayout->setContentsMargins(0, 0, 0, 0);
    auto *eraseText = new QWidget;
    auto *eraseTextLayout = new QVBoxLayout(eraseText);
    eraseTextLayout->setContentsMargins(0, 0, 0, 0);
    auto *eraseTitle = new QLabel(tr("Erase a disk"));
    eraseTitle->setProperty("sectionTitle", true);
    eraseTextLayout->addWidget(eraseTitle);
    eraseTextLayout->addWidget(mutedLabel(tr("Erase every track on the disk. This cannot be undone.")));
    auto *eraseButton = new QPushButton(tr("Erase disk…"));
    eraseButton->setProperty("destructive", true);
    setButtonIcon(eraseButton, QStringLiteral(":/icons/edit-clear-all-symbolic.svg"));
    connect(eraseButton, &QPushButton::clicked, this, &MainWindow::startErase);
    m_actionWidgets << eraseButton;
    eraseLayout->addWidget(eraseText, 1);
    eraseLayout->addWidget(eraseButton);
    layout->addWidget(eraseContent);

    return createPage(tr("Disk tools"), tr("Inspect the interface or perform maintenance operations."), content);
}

void MainWindow::chooseReadOutput()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save disk image"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        tr("Native disk images (*.adf *.img *.ima *.st *.scp);;All files (*)"));
    if (!path.isEmpty())
        m_readFile->setText(path);
}

void MainWindow::chooseWriteInput()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open disk image"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        tr("Native disk images (*.adf *.img *.ima *.st *.scp);;All files (*)"));
    if (!path.isEmpty()) {
        m_writeFile->setText(path);
        m_navigation->setCurrentRow(2);
    }
}

QString MainWindow::selectedFormat(const QComboBox *combo) const
{
    const QString value = combo->currentData().toString();
    return value == QStringLiteral("__scp__") ? QStringLiteral("scp") : value;
}

QString MainWindow::selectedDrive() const
{
    return m_drive ? m_drive->currentData().toString() : QStringLiteral("A");
}

QString MainWindow::deviceOverride() const
{
    return {};
}

void MainWindow::startRead()
{
    const QString output = m_readFile->text().trimmed();
    if (output.isEmpty()) {
        QMessageBox::information(this, tr("Choose an output file"), tr("Choose where the disk image should be saved."));
        return;
    }

    QString format = selectedFormat(m_readFormat);
    NativeReadOptions options;
    options.port = deviceOverride();
    options.drive = selectedDrive();
    options.outputFile = output;
    options.format = format;
    options.tracks = m_readTracks->text();
    options.revolutions = m_readRevolutions->value();
    options.retries = m_readRetries->value();
    options.noClobber = m_readNoClobber->isChecked();
    saveSettings();
    m_runner.readDisk(options);
}

void MainWindow::startWrite()
{
    const QString input = m_writeFile->text().trimmed();
    if (input.isEmpty() || !QFileInfo(input).isFile()) {
        QMessageBox::information(this, tr("Choose a disk image"), tr("Choose an existing disk image to write."));
        return;
    }

    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Warning);
    confirmation.setWindowTitle(tr("Write to the disk?"));
    confirmation.setText(tr("The disk currently in %1 will be overwritten.").arg(m_drive->currentText()));
    confirmation.setInformativeText(tr("Image: %1\n\nCheck the drive and image, then choose Write disk.")
                                        .arg(QDir::toNativeSeparators(input)));
    auto *writeButton = confirmation.addButton(tr("Write disk"), QMessageBox::AcceptRole);
    confirmation.addButton(QMessageBox::Cancel);
    confirmation.setDefaultButton(QMessageBox::Cancel);
    confirmation.exec();
    if (confirmation.clickedButton() != writeButton)
        return;

    QString format = selectedFormat(m_writeFormat);
    NativeWriteOptions options;
    options.port = deviceOverride();
    options.drive = selectedDrive();
    options.inputFile = input;
    options.format = format;
    options.tracks = m_writeTracks->text();
    options.retries = m_writeRetries->value();
    options.preErase = m_writePreErase->isChecked();
    options.verify = m_writeVerify->isChecked();
    saveSettings();
    m_runner.writeDisk(options);
}

void MainWindow::startErase()
{
    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Critical);
    confirmation.setWindowTitle(tr("Erase the entire disk?"));
    confirmation.setText(tr("All data on the disk in %1 will be permanently erased.")
                             .arg(m_drive->currentText()));
    confirmation.setInformativeText(tr("This cannot be undone."));
    auto *eraseButton = confirmation.addButton(tr("Erase disk"), QMessageBox::DestructiveRole);
    confirmation.addButton(QMessageBox::Cancel);
    confirmation.setDefaultButton(QMessageBox::Cancel);
    confirmation.exec();
    if (confirmation.clickedButton() != eraseButton)
        return;

    saveSettings();
    m_runner.eraseDisk(deviceOverride(), selectedDrive());
}

void MainWindow::refreshDevice()
{
    if (m_runner.isRunning())
        return;
    m_deviceStatus->setText(tr("Checking device…"));
    saveSettings();
    m_runner.deviceInfo(deviceOverride());
}

void MainWindow::setBusy(bool busy)
{
    for (QWidget *widget : m_actionWidgets)
        widget->setEnabled(!busy);
    m_progress->setRange(busy ? 0 : 0, busy ? 0 : 1);
    if (!busy)
        m_progress->setValue(0);
    m_cancelButton->setVisible(busy);
}

void MainWindow::appendLog(const QString &text)
{
    const QString clean = text.trimmed();
    if (clean.isEmpty())
        return;
    m_log->appendPlainText(QStringLiteral("[%1] %2")
                               .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), clean));
    auto cursor = m_log->textCursor();
    cursor.movePosition(QTextCursor::End);
    m_log->setTextCursor(cursor);
}

void MainWindow::loadSettings()
{
    QSettings settings;
    const QString drive = settings.value(QStringLiteral("drive"), QStringLiteral("A")).toString();
    const int index = m_drive->findData(drive);
    if (index >= 0)
        m_drive->setCurrentIndex(index);
}

void MainWindow::saveSettings()
{
    QSettings settings;
    settings.setValue(QStringLiteral("drive"), selectedDrive());
}

void MainWindow::updateDriveSummary()
{
    if (!m_driveSummary || !m_drive)
        return;
    m_driveSummary->setText(m_drive->currentText());
    m_driveSummary->setToolTip(tr("The selected floppy drive connection"));
}
