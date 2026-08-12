// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mainwindow.h"
#include "appstyle.h"

#include <QApplication>
#include <QIcon>
#include <QStyleFactory>
#include <QStringList>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("retrohacks.nl"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("retrohacks.nl"));
    QCoreApplication::setApplicationName(QStringLiteral("GreaseGUI"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.0"));

    application.setStyle(new AppStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
    application.setWindowIcon(QIcon(QStringLiteral(":/app/greaseweazle.png")));

    // Packaging runs this after installation. Reaching this point proves that
    // Windows loaded the executable, Qt, and the matching compiler runtime.
    if (application.arguments().contains(QStringLiteral("--deployment-check"))) {
        return 0;
    }

    MainWindow window;
    window.show();
    return application.exec();
}
