// SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Operates the windows of GreaseGUI and saves the screenshots of the manual:
//     schermen <output folder>
#include "appstyle.h"
#include "mainwindow.h"
#include "selectionmenubutton.h"

#include <QtWidgets>

static void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

template <typename T> static T *withText(QWidget *root, const QString &text)
{
    for (T *widget : root->findChildren<T *>())
        if (widget->text().contains(text))
            return widget;
    qFatal("No widget with the text %s", qPrintable(text));
}

static QLineEdit *field(QWidget *root, const QString &placeholder)
{
    for (auto *widget : root->findChildren<QLineEdit *>())
        if (widget->placeholderText().contains(placeholder))
            return widget;
    qFatal("No field %s", qPrintable(placeholder));
}

static QAction *entry(QMenu *menu, const QStringList &path)
{
    for (QAction *action : menu->actions())
        if (action->text().startsWith(path.first()))
            return path.size() == 1 ? action : entry(action->menu(), path.mid(1));
    qFatal("No menu entry %s", qPrintable(path.first()));
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("GreaseGUI-schermen"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.3.0"));
    QStandardPaths::setTestModeEnabled(true);
    app.setStyle(new AppStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
    app.setFont(QFont(QStringLiteral("Noto Sans"), 9));
    const QDir out(app.arguments().value(1));

    MainWindow window;
    window.resize(1200, 940);       // wide enough for Noto Sans, which is wider than Segoe UI
    window.show();
    wait(700);                       // the program connects by itself at the start
    auto *navigation = window.findChild<QListWidget *>(QStringLiteral("navigation"));
    auto save = [&](const QString &name) {
        wait(150);
        // twice the size, for print
        QPixmap picture(window.size() * 2);
        picture.setDevicePixelRatio(2);
        window.render(&picture);
        if (!picture.save(out.filePath(name + QStringLiteral(".png"))))
            qFatal("Cannot save %s", qPrintable(name));
    };

    navigation->setCurrentRow(1);
    field(&window, QStringLiteral("Choose where to save"))->setText(QStringLiteral("C:\\Disks\\dos.img"));
    for (auto *selector : window.findChildren<SelectionMenuButton *>()) {
        const int index = selector->findData(QStringLiteral("ibm.1440"));
        if (index >= 0 && selector->isVisible())
            selector->setCurrentIndex(index);
    }
    withText<QPushButton>(&window, QStringLiteral("Start reading disk"))->click();
    save(QStringLiteral("lezen"));

    navigation->setCurrentRow(2);
    auto *library = withText<QToolButton>(&window, QStringLiteral("Choose an included"));
    entry(library->menu(), {QStringLiteral("MS-DOS"), QStringLiteral("6.22"), QStringLiteral("Disk 1")})->trigger();
    field(&window, QStringLiteral("Choose a disk image"))->setText(
        QStringLiteral("C:\\Program Files\\GreaseGUI\\disk-images\\MS-DOS\\6.22\\disk-01.img"));
    save(QStringLiteral("schrijven"));

    navigation->setCurrentRow(4);
    QTimer::singleShot(300, [] {     // confirm the question of the test
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        withText<QPushButton>(box, QStringLiteral("Run complete test"))->click();
    });
    withText<QPushButton>(&window, QStringLiteral("Run complete test"))->click();
    wait(500);
    save(QStringLiteral("testen"));
    return 0;
}
