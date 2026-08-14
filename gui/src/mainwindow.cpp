// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mainwindow.h"

#include "aboutdialog.h"
#include "diskformats.h"
#include "disktrackmapwidget.h"
#include "firmwarerecoverypage.h"
#include "selectionmenubutton.h"
#include "testingpage.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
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
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {

constexpr int ControlHeight = 38;

void useStandardControlHeight(QWidget *widget)
{
    widget->setFixedHeight(ControlHeight);
}

struct DiskImageInfo {
    QString format;
    QString media;
    QString iconResource;
};

quint16 littleEndian16(const QByteArray &data, int offset)
{
    if (offset + 1 >= data.size())
        return 0;
    return quint16(quint8(data[offset]))
        | (quint16(quint8(data[offset + 1])) << 8);
}

DiskImageInfo identifyDiskImage(const QFileInfo &fileInfo)
{
    const QString extension = fileInfo.suffix().toLower();
    if (extension == QStringLiteral("adf"))
        return {QStringLiteral("amiga.amigados"),
                QObject::tr("3.5-inch DD, 880 KB"),
                QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg")};
    if (extension == QStringLiteral("scp"))
        return {QStringLiteral("__scp__"), QObject::tr("Raw flux image"),
                QStringLiteral(":/icons/applications-science-symbolic.svg")};

    QFile image(fileInfo.absoluteFilePath());
    QByteArray bootSector;
    if (image.open(QIODevice::ReadOnly))
        bootSector = image.read(64);
    const int bytesPerSector = littleEndian16(bootSector, 11);
    const int totalSectors = littleEndian16(bootSector, 19);
    const int sectorsPerTrack = littleEndian16(bootSector, 24);
    const qint64 imageBytes = fileInfo.size();

    if ((bytesPerSector == 512 && totalSectors == 720 && sectorsPerTrack == 9)
        || imageBytes == 368640) {
        return {QStringLiteral("ibm.360"), QObject::tr("5.25-inch DD, 360 KB"),
                QStringLiteral(":/icons/media-floppy-5-25-symbolic.svg")};
    }
    if ((bytesPerSector == 512 && totalSectors == 2400 && sectorsPerTrack == 15)
        || imageBytes == 1228800) {
        return {QStringLiteral("ibm.1200"), QObject::tr("5.25-inch HD, 1.2 MB"),
                QStringLiteral(":/icons/media-floppy-5-25-symbolic.svg")};
    }
    if ((bytesPerSector == 512 && totalSectors == 1440 && sectorsPerTrack == 9)
        || imageBytes == 737280) {
        return {QStringLiteral("ibm.720"), QObject::tr("3.5-inch DD, 720 KB"),
                QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg")};
    }
    if ((bytesPerSector == 512 && totalSectors == 2880 && sectorsPerTrack == 18)
        || imageBytes == 1474560) {
        return {QStringLiteral("ibm.1440"), QObject::tr("3.5-inch HD, 1.44 MB"),
                QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg")};
    }
    return {{}, QObject::tr("Unrecognized disk geometry"),
            QStringLiteral(":/icons/media-floppy-symbolic.svg")};
}

QString diskImageLabel(const QFileInfo &fileInfo)
{
    const QRegularExpression diskNumber(QStringLiteral("^disk[-_ ]*0*(\\d+)$"),
                                        QRegularExpression::CaseInsensitiveOption);
    const auto match = diskNumber.match(fileInfo.completeBaseName());
    return match.hasMatch() ? QObject::tr("Disk %1").arg(match.captured(1).toInt())
                            : fileInfo.completeBaseName();
}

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
    useStandardControlHeight(button);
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
    resize(1000, 1000);
    setMinimumWidth(880);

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
    m_drive = new SelectionMenuButton;
    useStandardControlHeight(m_drive);
    m_drive->setMinimumWidth(310);
    m_drive->setIconSize(QSize(20, 20));
    const QIcon floppyIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg"));
    const QIcon removableDriveIcon(QStringLiteral(":/icons/drive-removable-media-symbolic.svg"));
    m_drive->addItem(floppyIcon, tr("PC cable — Drive A (after the cable twist)"), QStringLiteral("A"));
    m_drive->addItem(floppyIcon, tr("PC cable — Drive B (before the cable twist)"), QStringLiteral("B"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 0"), QStringLiteral("0"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 1"), QStringLiteral("1"));
    m_drive->addItem(removableDriveIcon, tr("Shugart bus — drive 2"), QStringLiteral("2"));
    driveFieldLayout->addWidget(driveLabel);
    driveFieldLayout->addWidget(m_drive);

    auto *connectButton = primaryButton(tr("Connect"), QStringLiteral(":/icons/view-refresh-symbolic.svg"));
    connectButton->setToolTip(tr("Find the connected Greaseweazle and read its information."));
    connect(connectButton, &QPushButton::clicked, this, &MainWindow::refreshDevice);
    connect(m_drive, &SelectionMenuButton::currentIndexChanged, this, [this](int) {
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
    addNavigationItem(tr("Testing"), QStringLiteral(":/icons/applications-science-symbolic.svg"));
#ifdef Q_OS_WIN
    addNavigationItem(tr("Flash"),
                      QStringLiteral(":/icons/application-x-firmware-symbolic.svg"));
#endif
    mainLayout->addWidget(m_navigation);

    m_pages = new QStackedWidget;
    m_pages->addWidget(createHomePage());
    m_pages->addWidget(createReadPage());
    m_pages->addWidget(createWritePage());
    m_pages->addWidget(createToolsPage());
    m_pages->addWidget(createTestingPage());
#ifdef Q_OS_WIN
    m_pages->addWidget(createFirmwareRecoveryPage());
#endif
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
    useStandardControlHeight(m_cancelButton);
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
        if (m_diskOperation == DiskOperation::Read && m_readPreview)
            m_readPreview->setProgress(current, total);
        else if (m_diskOperation == DiskOperation::Write && m_writePreview)
            m_writePreview->setProgress(current, total);
    });
    connect(&m_runner, &NativeRunner::finished, this, [this](bool success, const QString &error) {
        if (m_diskOperation == DiskOperation::Read && m_readPreview)
            m_readPreview->finish(success);
        else if (m_diskOperation == DiskOperation::Write && m_writePreview)
            m_writePreview->finish(success);
        m_diskOperation = DiskOperation::None;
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
    QTimer::singleShot(0, this, &MainWindow::fitWindowToContents);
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
    introTextLayout->addWidget(mutedLabel(tr("Greaseweazle connects a computer to a floppy drive, capturing disks as image files and writing those images back to physical media.")));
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

    return createPage(tr("Welcome"), tr("Read, preserve, and restore floppy disks with a Greaseweazle USB interface."), content);
}

QWidget *MainWindow::createFilePicker(QLineEdit *&field, QPushButton *&button)
{
    auto *container = new QWidget;
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    field = new QLineEdit;
    useStandardControlHeight(field);
    field->setClearButtonEnabled(true);
    button = new QPushButton(tr("Browse…"));
    useStandardControlHeight(button);
    setButtonIcon(button, QStringLiteral(":/icons/document-open-symbolic.svg"));
    layout->addWidget(field, 1);
    layout->addWidget(button);
    return container;
}

SelectionMenuButton *MainWindow::createFormatSelector()
{
    auto *selector = new SelectionMenuButton;
    useStandardControlHeight(selector);
    selector->setIconSize(QSize(20, 20));
    const QIcon automaticIcon(QStringLiteral(":/icons/preferences-system-symbolic.svg"));
    const QIcon disk35Icon(QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg"));
    const QIcon disk525Icon(QStringLiteral(":/icons/media-floppy-5-25-symbolic.svg"));
    const QIcon fluxIcon(QStringLiteral(":/icons/applications-science-symbolic.svg"));
    selector->addItem(automaticIcon, tr("Automatic — infer from filename"), QString());
    selector->addItem(disk35Icon, tr("Amiga 3.5\" DD — 880 KB (.adf)"), QStringLiteral("amiga.amigados"));
    selector->addItem(disk35Icon, tr("Atari ST 3.5\" DD — 720 KB"), QStringLiteral("atarist.720"));
    selector->addItem(disk35Icon, tr("IBM PC 3.5\" HD — 1.44 MB"), QStringLiteral("ibm.1440"));
    selector->addItem(disk35Icon, tr("IBM PC 3.5\" DD — 720 KB"), QStringLiteral("ibm.720"));
    selector->addItem(disk525Icon, tr("IBM PC 5.25\" HD — 1.2 MB"), QStringLiteral("ibm.1200"));
    selector->addItem(disk525Icon, tr("IBM PC 5.25\" DD — 360 KB"), QStringLiteral("ibm.360"));
    selector->addItem(fluxIcon, tr("Raw flux — SuperCard Pro (.scp)"), QStringLiteral("__scp__"));
    return selector;
}

QToolButton *MainWindow::createBundledImageMenu()
{
    auto *button = new QToolButton;
    useStandardControlHeight(button);
    button->setProperty("iconButton", true);
    button->setProperty("imageLibrary", true);
    button->setIcon(whiteButtonIcon(QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg")));
    button->setIconSize(QSize(18, 18));
    button->setText(tr("  Choose an included disk image…"));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *rootMenu = new QMenu(button);
    button->setMenu(rootMenu);

    const QDir imageDirectory(QCoreApplication::applicationDirPath()
                              + QStringLiteral("/disk-images"));
    const QStringList supportedExtensions = {
        QStringLiteral("adf"), QStringLiteral("img"), QStringLiteral("ima"),
        QStringLiteral("st"), QStringLiteral("scp")
    };
    int imageCount = 0;
    const QIcon folderIcon(QStringLiteral(":/icons/document-open-symbolic.svg"));
    std::function<void(QMenu *, const QDir &, const QStringList &)> addDirectory;
    addDirectory = [&](QMenu *parentMenu, const QDir &directory,
                       const QStringList &breadcrumb) {
        const QFileInfoList directories = directory.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
        QFileInfoList orderedDirectories = directories;
        if (breadcrumb.isEmpty()) {
            std::stable_sort(orderedDirectories.begin(), orderedDirectories.end(),
                             [](const QFileInfo &left, const QFileInfo &right) {
                return left.fileName() == QStringLiteral("MS-DOS")
                    && right.fileName() != QStringLiteral("MS-DOS");
            });
        }
        for (const QFileInfo &subdirectory : orderedDirectories) {
            auto *submenu = parentMenu->addMenu(folderIcon, subdirectory.fileName());
            addDirectory(submenu, QDir(subdirectory.absoluteFilePath()),
                         breadcrumb + QStringList{subdirectory.fileName()});
            if (submenu->isEmpty())
                parentMenu->removeAction(submenu->menuAction());
        }

        const QFileInfoList files = directory.entryInfoList(
            QDir::Files, QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &fileInfo : files) {
            if (!supportedExtensions.contains(fileInfo.suffix().toLower()))
                continue;
            const DiskImageInfo imageInfo = identifyDiskImage(fileInfo);
            const QString diskLabel = diskImageLabel(fileInfo);
            const QString actionLabel = tr("%1 — %2").arg(diskLabel, imageInfo.media);
            auto *action = parentMenu->addAction(QIcon(imageInfo.iconResource), actionLabel);
            action->setToolTip(fileInfo.absoluteFilePath());
            action->setEnabled(!imageInfo.format.isEmpty());
            connect(action, &QAction::triggered, this,
                    [this, button, fileInfo, imageInfo, breadcrumb, diskLabel] {
                m_writeFile->setText(QDir::toNativeSeparators(fileInfo.absoluteFilePath()));
                const int formatIndex = m_writeFormat->findData(imageInfo.format);
                if (formatIndex >= 0)
                    m_writeFormat->setCurrentIndex(formatIndex);
                button->setIcon(whiteButtonIcon(imageInfo.iconResource));
                button->setText(QStringLiteral("  ")
                                + (breadcrumb + QStringList{diskLabel}).join(
                                      QStringLiteral("  ›  ")));
                button->setToolTip(tr("%1\n%2").arg(
                    imageInfo.media, QDir::toNativeSeparators(fileInfo.absoluteFilePath())));
            });
            ++imageCount;
        }
    };

    addDirectory(rootMenu, imageDirectory, {});
    if (imageCount == 0) {
        auto *emptyAction = rootMenu->addAction(
            QIcon(QStringLiteral(":/icons/media-floppy-symbolic.svg")),
            tr("No included disk images installed"));
        emptyAction->setEnabled(false);
        button->setEnabled(false);
    }
    return button;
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

    m_readFormat = createFormatSelector();
    addFormRow(form, tr("Disk format"), m_readFormat, tr("Automatic is best when the image extension uniquely identifies the format."));

    m_readTracks = new QLineEdit;
    useStandardControlHeight(m_readTracks);
    m_readTracks->setPlaceholderText(tr("All tracks (recommended)"));
    addFormRow(form, tr("Track range"), m_readTracks, tr("Advanced: for example c=0-79:h=0-1. Leave empty for the complete disk."));

    m_readRevolutions = new QSpinBox;
    useStandardControlHeight(m_readRevolutions);
    m_readRevolutions->setRange(0, 20);
    m_readRevolutions->setSpecialValueText(tr("Automatic"));
    m_readRetries = new QSpinBox;
    useStandardControlHeight(m_readRetries);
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

    m_readPreview = new DiskTrackMapWidget(DiskTrackMapWidget::Phase::Read);
    m_readPreview->setObjectName(QStringLiteral("readDiskTrackMap"));
    connect(m_readFormat, &SelectionMenuButton::currentIndexChanged,
            this, [this](int) { updateReadPreview(); });
    connect(m_readFile, &QLineEdit::textChanged,
            this, [this] { updateReadPreview(); });
    connect(m_readTracks, &QLineEdit::textChanged,
            m_readPreview, &DiskTrackMapWidget::setTrackSpec);

    auto *page = new QWidget;
    auto *pageLayout = new QHBoxLayout(page);
    pageLayout->setContentsMargins(34, 26, 34, 24);
    pageLayout->setSpacing(24);
    auto *left = new QVBoxLayout;
    left->setSpacing(8);
    auto *title = new QLabel(tr("Read a disk"));
    title->setProperty("pageTitle", true);
    left->addWidget(title);
    left->addWidget(mutedLabel(
        tr("Create an image file from the disk currently in the drive.")));
    left->addSpacing(12);
    left->addWidget(formWidget);
    left->addStretch();
    pageLayout->addLayout(left, 1);
    pageLayout->addWidget(m_readPreview);
    updateReadPreview();
    return page;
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
    connect(m_writeFile, &QLineEdit::textEdited, this, [this] {
        if (m_bundledImages)
            resetBundledImageSelection();
    });

    m_bundledImages = createBundledImageMenu();
    addFormRow(form, tr("Image library"), m_bundledImages,
               tr("Choose by product, version, and disk number; the media type is detected automatically."));
    addFormRow(form, tr("Image file"), picker);

    m_writeFormat = createFormatSelector();
    addFormRow(form, tr("Disk format"), m_writeFormat);

    m_writeTracks = new QLineEdit;
    useStandardControlHeight(m_writeTracks);
    m_writeTracks->setPlaceholderText(tr("All tracks (recommended)"));
    addFormRow(form, tr("Track range"), m_writeTracks, tr("Advanced: leave empty to write the entire image."));

    m_writeRetries = new QSpinBox;
    useStandardControlHeight(m_writeRetries);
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

    m_writePreview = new DiskTrackMapWidget(
        m_writeVerify->isChecked() ? DiskTrackMapWidget::Phase::WriteVerify
                                   : DiskTrackMapWidget::Phase::Write);
    m_writePreview->setObjectName(QStringLiteral("writeDiskTrackMap"));
    connect(m_writeFormat, &SelectionMenuButton::currentIndexChanged,
            this, [this](int) { updateWritePreview(); });
    connect(m_writeFile, &QLineEdit::textChanged,
            this, [this] { updateWritePreview(); });
    connect(m_writeTracks, &QLineEdit::textChanged,
            m_writePreview, &DiskTrackMapWidget::setTrackSpec);
    connect(m_writeVerify, &QCheckBox::toggled, this, [this](bool enabled) {
        m_writePreview->setPhase(enabled ? DiskTrackMapWidget::Phase::WriteVerify
                                         : DiskTrackMapWidget::Phase::Write);
    });

    auto *page = new QWidget;
    auto *pageLayout = new QHBoxLayout(page);
    pageLayout->setContentsMargins(34, 26, 34, 24);
    pageLayout->setSpacing(24);
    auto *left = new QVBoxLayout;
    left->setSpacing(8);
    auto *title = new QLabel(tr("Write a disk"));
    title->setProperty("pageTitle", true);
    left->addWidget(title);
    left->addWidget(mutedLabel(tr("Restore a disk image to physical media.")));
    left->addSpacing(12);
    left->addWidget(formWidget);
    left->addStretch();
    pageLayout->addLayout(left, 1);
    pageLayout->addWidget(m_writePreview);
    updateWritePreview();
    return page;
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
    useStandardControlHeight(infoButton);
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
    useStandardControlHeight(eraseButton);
    eraseButton->setProperty("destructive", true);
    setButtonIcon(eraseButton, QStringLiteral(":/icons/edit-clear-all-symbolic.svg"));
    connect(eraseButton, &QPushButton::clicked, this, &MainWindow::startErase);
    m_actionWidgets << eraseButton;
    eraseLayout->addWidget(eraseText, 1);
    eraseLayout->addWidget(eraseButton);
    layout->addWidget(eraseContent);

    return createPage(tr("Disk tools"), tr("Inspect the interface or perform maintenance operations."), content);
}

QWidget *MainWindow::createFirmwareRecoveryPage()
{
    m_firmwareRecovery = new FirmwareRecoveryPage;
    connect(m_firmwareRecovery, &FirmwareRecoveryPage::destructiveOperationChanged,
            this, [this](bool active) {
        m_recoveryBusy = active;
        m_navigation->setEnabled(!active && !m_testingBusy);
        menuBar()->setEnabled(!active && !m_testingBusy);
        m_drive->setEnabled(!active && !m_testingBusy);
        for (QWidget *widget : m_actionWidgets)
            widget->setEnabled(!active && !m_testingBusy && !m_runner.isRunning());
        if (active) {
            m_activityLabel->setText(tr("Controller programming is active"));
        } else if (!m_runner.isRunning()) {
            m_activityLabel->setText(tr("Ready"));
        }
    });
    connect(m_firmwareRecovery, &FirmwareRecoveryPage::finished,
            this, [this] { m_navigation->setCurrentRow(0); });
    return createPage(
        tr("Program a fresh controller"),
        tr("Install official Greaseweazle firmware on a blank AT32F403 through a guided Windows workflow."),
        m_firmwareRecovery);
}

QWidget *MainWindow::createTestingPage()
{
    m_testingPage = new TestingPage(
        &m_runner,
        [this] { return deviceOverride(); },
        [this] { return selectedDrive(); },
        [this] { return m_drive ? m_drive->currentText() : tr("the selected drive"); });
    connect(m_testingPage, &TestingPage::operationActiveChanged,
            this, [this](bool active) {
        m_testingBusy = active;
        m_navigation->setEnabled(!active && !m_recoveryBusy);
        menuBar()->setEnabled(!active && !m_recoveryBusy);
        m_drive->setEnabled(!active && !m_recoveryBusy);
        for (QWidget *widget : m_actionWidgets)
            widget->setEnabled(!active && !m_recoveryBusy && !m_runner.isRunning());
        if (active)
            m_activityLabel->setText(tr("Floppy drive test is active"));
        else if (!m_runner.isRunning())
            m_activityLabel->setText(tr("Ready"));
    });
    return m_testingPage;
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
        if (m_bundledImages)
            resetBundledImageSelection();
        m_writeFile->setText(path);
        m_navigation->setCurrentRow(2);
    }
}

QString MainWindow::selectedFormat(const SelectionMenuButton *selector) const
{
    const QString value = selector->currentData().toString();
    return value == QStringLiteral("__scp__") ? QStringLiteral("scp") : value;
}

void MainWindow::updateReadPreview()
{
    if (!m_readPreview || m_diskOperation == DiskOperation::Read)
        return;
    const QString format = selectedFormat(m_readFormat);
    const QString output = m_readFile->text().trimmed();
    if (format.isEmpty() && output.isEmpty()) {
        m_readPreview->setUnresolved(tr(
            "Select a format, or choose a distinctive .adf, .st, or .scp filename."));
        return;
    }
    try {
        m_readPreview->setGeometry(DiskFormats::geometry(format, output));
        m_readPreview->setTrackSpec(m_readTracks->text());
    } catch (const std::exception &) {
        m_readPreview->setUnresolved(tr(
            "Automatic cannot determine this disk layout before reading. Select the disk format."));
    }
}

void MainWindow::updateWritePreview()
{
    if (!m_writePreview || m_diskOperation == DiskOperation::Write)
        return;
    const QString format = selectedFormat(m_writeFormat);
    const QString input = m_writeFile->text().trimmed();
    const QFileInfo fileInfo(input);
    if (format.isEmpty() && input.isEmpty()) {
        m_writePreview->setUnresolved(tr(
            "Choose an image to detect its layout, or select the disk format."));
        return;
    }
    try {
        const qsizetype fileSize = fileInfo.isFile() ? fileInfo.size() : -1;
        m_writePreview->setGeometry(DiskFormats::geometry(format, input, fileSize));
        m_writePreview->setTrackSpec(m_writeTracks->text());
    } catch (const std::exception &) {
        m_writePreview->setUnresolved(tr(
            "Automatic cannot determine this image layout. Select the disk format."));
    }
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

    updateReadPreview();
    if (!m_readPreview->isReady()) {
        QMessageBox::information(
            this, tr("Select a valid disk layout"),
            tr("Select the disk format and check the track range before reading."));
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
    m_diskOperation = DiskOperation::Read;
    m_readPreview->start();
    m_runner.readDisk(options);
}

void MainWindow::startWrite()
{
    const QString input = m_writeFile->text().trimmed();
    if (input.isEmpty() || !QFileInfo(input).isFile()) {
        QMessageBox::information(this, tr("Choose a disk image"), tr("Choose an existing disk image to write."));
        return;
    }

    updateWritePreview();
    if (!m_writePreview->isReady()) {
        QMessageBox::information(
            this, tr("Select a valid disk layout"),
            tr("Select the disk format and check the track range before writing."));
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
    m_diskOperation = DiskOperation::Write;
    m_writePreview->start();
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
    m_navigation->setEnabled(!busy && !m_recoveryBusy && !m_testingBusy);
    for (QWidget *widget : m_actionWidgets)
        widget->setEnabled(!busy && !m_recoveryBusy && !m_testingBusy);
    if (m_firmwareRecovery)
        m_firmwareRecovery->setHostBusy(busy);
    if (m_testingPage)
        m_testingPage->setHostBusy(busy);
    m_progress->setRange(busy ? 0 : 0, busy ? 0 : 1);
    if (!busy)
        m_progress->setValue(0);
    m_cancelButton->setVisible(busy);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_recoveryBusy || m_testingBusy) {
        QApplication::beep();
        m_activityLabel->setText(m_recoveryBusy
            ? tr("Controller programming is active — keep USB connected and wait for verification")
            : tr("Floppy drive testing is active — cancel the operation before closing"));
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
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

void MainWindow::fitWindowToContents()
{
    if (!centralWidget() || !centralWidget()->layout())
        return;

    // QStackedWidget otherwise permits a page to become shorter than its form,
    // which can clip input borders and spin-box controls on Windows.
    m_pages->setMinimumHeight(m_pages->minimumSizeHint().height());
    centralWidget()->layout()->activate();

    const int requiredHeight = menuBar()->sizeHint().height()
        + centralWidget()->minimumSizeHint().height();
    setMinimumHeight(requiredHeight);
    if (height() < requiredHeight)
        resize(width(), requiredHeight);
}

void MainWindow::resetBundledImageSelection()
{
    if (!m_bundledImages)
        return;
    m_bundledImages->setIcon(
        whiteButtonIcon(QStringLiteral(":/icons/media-floppy-3-5-symbolic.svg")));
    m_bundledImages->setText(tr("  Choose an included disk image…"));
    m_bundledImages->setToolTip({});
}
