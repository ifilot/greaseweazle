// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutdialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

namespace {

QTextBrowser *richPage(const QString &html)
{
    auto *page = new QTextBrowser;
    page->setObjectName(QStringLiteral("aboutText"));
    page->setOpenExternalLinks(true);
    page->setFrameShape(QFrame::NoFrame);
    page->document()->setDefaultStyleSheet(QStringLiteral(
        "body { color: #24323d; font-size: 10pt; line-height: 1.35; }"
        "h2 { color: #17222b; font-size: 14pt; margin: 6px 0 7px; }"
        "h3 { color: #17222b; font-size: 11pt; margin: 14px 0 5px; }"
        "p { margin: 5px 0 9px; } li { margin-bottom: 6px; }"
        "a { color: #1663a6; text-decoration: none; }"
        ".notice { background: #edf4fa; border-left: 3px solid #1d6fb8;"
        " padding: 8px 10px; margin-top: 12px; }"));
    page->setHtml(html);
    return page;
}

} // namespace

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowTitle(tr("About GreaseGUI"));
    setWindowIcon(QIcon(QStringLiteral(":/app/greaseweazle.png")));
    setModal(true);
    resize(720, 590);
    setMinimumSize(640, 520);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 18);
    layout->setSpacing(16);

    auto *hero = new QHBoxLayout;
    hero->setSpacing(18);
    auto *icon = new QLabel;
    icon->setPixmap(QIcon(QStringLiteral(":/app/greaseweazle.png")).pixmap(104, 104));
    icon->setFixedSize(112, 112);
    icon->setAlignment(Qt::AlignCenter);

    auto *heading = new QWidget;
    auto *headingLayout = new QVBoxLayout(heading);
    headingLayout->setContentsMargins(0, 8, 0, 8);
    headingLayout->setSpacing(4);
    auto *title = new QLabel(tr("GreaseGUI"));
    title->setObjectName(QStringLiteral("aboutTitle"));
    auto *version = new QLabel(tr("Version %1").arg(QCoreApplication::applicationVersion()));
    version->setObjectName(QStringLiteral("aboutVersion"));
    auto *tagline = new QLabel(tr("A stand-alone Qt toolbox for Greaseweazle hardware"));
    tagline->setObjectName(QStringLiteral("aboutTagline"));
    tagline->setWordWrap(true);
    headingLayout->addWidget(title);
    headingLayout->addWidget(version);
    headingLayout->addWidget(tagline);
    headingLayout->addStretch();
    hero->addWidget(icon);
    hero->addWidget(heading, 1);
    layout->addLayout(hero);

    auto *tabs = new QTabWidget;
    tabs->setDocumentMode(true);

    tabs->addTab(richPage(tr(R"(
        <h2>What is GreaseGUI?</h2>
        <p><b>GreaseGUI</b> is a stand-alone Qt 6 desktop application for
        reading, writing, and preserving floppy disks with compatible
        Greaseweazle hardware. It communicates with the device firmware
        directly over USB serial: it does not run or package <code>gw.exe</code>,
        Python, or the official host tools.</p>
        <p>This repository brings together two related derivative works:</p>
        <ul>
          <li><b>Hardware:</b> a revised PCB/layout based on the published
          Greaseweazle schematics, adjusted for practical SMD hand assembly.</li>
          <li><b>Desktop software:</b> GreaseGUI, a native multi-platform Qt
          application with guided disk-imaging workflows.</li>
        </ul>
        <p class="notice"><b>Independent project:</b> This is an unofficial
        community derivative. It is not maintained, sponsored, or endorsed by
        Keir Fraser or the official Greaseweazle project.</p>
    )")), tr("Overview"));

    tabs->addTab(richPage(tr(R"(
        <h2>The original Greaseweazle project</h2>
        <p><b>Greaseweazle was created by Keir Fraser.</b> The original project
        provides the USB floppy controller concept, firmware, command-line host
        tools, protocol, documentation, and published hardware schematics on
        which this derivative work builds.</p>
        <p>The official hardware-design page also credits
        <b>George R. Mezzomo</b> for hardware layouts and collaboration on
        schematic design for multiple Greaseweazle board revisions.</p>
        <h3>Official resources</h3>
        <ul>
          <li><a href="https://github.com/keirf/greaseweazle">Greaseweazle host tools and main project</a></li>
          <li><a href="https://github.com/keirf/greaseweazle-firmware">Greaseweazle firmware</a></li>
          <li><a href="https://github.com/keirf/greaseweazle/wiki">Official Greaseweazle wiki</a></li>
          <li><a href="https://github.com/keirf/greaseweazle/wiki/Design-Files">Official schematics and design files</a></li>
          <li><a href="https://github.com/ifilot/greaseweazle">This derivative PCB and GreaseGUI repository</a></li>
        </ul>
    )")), tr("Project && credits"));

    tabs->addTab(richPage(tr(R"(
        <h2>GreaseGUI license</h2>
        <p>Copyright © 2025–2026 Ivo Filot and contributors.</p>
        <p>Except where otherwise noted, the original modifications and
        application code in this repository are free software under the
        <b>GNU General Public License, version 3 or (at your option) any later
        version</b> — SPDX: <code>GPL-3.0-or-later</code>.</p>
        <p>GreaseGUI comes with <b>absolutely no warranty</b>, to the extent
        permitted by law. The complete license is distributed as
        <code>LICENSE.txt</code> and is available from
        <a href="https://www.gnu.org/licenses/gpl-3.0.html">the GNU Project</a>.</p>

        <h3>Original Greaseweazle</h3>
        <p>Keir Fraser's official Greaseweazle host tools and firmware are
        released into the public domain under the <b>Unlicense</b>. Their
        original notice is included separately and remains applicable to those
        upstream works and referenced material.
        <a href="https://github.com/keirf/greaseweazle/blob/master/COPYING">Read the upstream notice</a>.</p>

        <h3>Other components</h3>
        <ul>
          <li><b>GNOME Adwaita icons:</b> GNU LGPL v3 or CC BY-SA 3.0.</li>
          <li><b>Qt runtime libraries:</b> distributed separately under their
          applicable open-source licenses, commonly GNU LGPL v3.</li>
        </ul>
        <p>See <code>THIRD_PARTY_LICENSES.md</code> in the distribution for
        detailed notices and source links.</p>
    )")), tr("Licenses"));

    layout->addWidget(tabs, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
