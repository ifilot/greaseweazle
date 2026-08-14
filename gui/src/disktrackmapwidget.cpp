// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "disktrackmapwidget.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QSizePolicy>

#include <cmath>
#include <stdexcept>

namespace {

constexpr qreal Pi = 3.14159265358979323846;

QString capacityText(const DiskGeometry &geometry)
{
    if (geometry.encoding == DiskGeometry::RawScp)
        return {};
    const int kibibytes = geometry.imageBytes() / 1024;
    return DiskTrackMapWidget::tr("%1 KiB").arg(kibibytes);
}

} // namespace

DiskTrackMapWidget::DiskTrackMapWidget(Phase phase, QWidget *parent)
    : QWidget(parent), m_phase(phase)
{
    setMinimumSize(300, 410);
    setMaximumWidth(370);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
}

QSize DiskTrackMapWidget::sizeHint() const
{
    return {340, 500};
}

void DiskTrackMapWidget::setGeometry(const DiskGeometry &geometry,
                                     const QString &displayName)
{
    m_geometry = geometry;
    m_displayName = displayName.isEmpty() ? defaultDisplayName(geometry) : displayName;
    m_message.clear();
    m_hasGeometry = true;
    rebuildTracks();
}

void DiskTrackMapWidget::setUnresolved(const QString &message)
{
    m_hasGeometry = false;
    m_displayName = tr("Disk layout preview");
    m_message = message;
    m_trackError.clear();
    m_tracks.clear();
    reset();
}

void DiskTrackMapWidget::setTrackSpec(const QString &trackSpec)
{
    if (m_trackSpec == trackSpec)
        return;
    m_trackSpec = trackSpec;
    if (m_hasGeometry)
        rebuildTracks();
}

void DiskTrackMapWidget::setPhase(Phase phase)
{
    if (m_phase == phase)
        return;
    m_phase = phase;
    reset();
}

bool DiskTrackMapWidget::isReady() const
{
    return m_hasGeometry && m_trackError.isEmpty() && !m_tracks.isEmpty();
}

void DiskTrackMapWidget::start()
{
    m_current = 0;
    m_running = true;
    m_failed = false;
    m_receivedProgress = false;
    update();
}

void DiskTrackMapWidget::setProgress(int current, int total)
{
    Q_UNUSED(total);
    m_current = qBound(0, current, m_tracks.size());
    m_receivedProgress = true;
    update();
}

void DiskTrackMapWidget::finish(bool success)
{
    if (success) {
        m_current = m_tracks.size();
        m_failed = false;
    } else {
        m_failed = true;
    }
    m_running = false;
    update();
}

void DiskTrackMapWidget::reset()
{
    m_current = 0;
    m_running = false;
    m_failed = false;
    m_receivedProgress = false;
    update();
}

void DiskTrackMapWidget::rebuildTracks()
{
    m_trackError.clear();
    try {
        m_tracks = DiskFormats::tracks(m_geometry, m_trackSpec);
    } catch (const std::exception &) {
        m_tracks.clear();
        m_trackError = tr("The track range is not valid.");
    }
    reset();
}

void DiskTrackMapWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QFont titleFont = painter.font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.02);
    painter.setFont(titleFont);
    painter.setPen(QColor(QStringLiteral("#263844")));
    painter.drawText(QRectF(8, 0, width() - 16, 20), Qt::AlignCenter,
                     m_displayName.isEmpty() ? tr("Disk layout preview") : m_displayName);

    QFont detailFont = painter.font();
    detailFont.setBold(false);
    detailFont.setPointSizeF(detailFont.pointSizeF() * 0.86);
    painter.setFont(detailFont);
    painter.setPen(QColor(QStringLiteral("#667681")));
    const QString details = m_hasGeometry ? geometryDetails() : m_message;
    painter.drawText(QRectF(6, 20, width() - 12, 34),
                     Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, details);

    const qreal top = 56.0;
    const qreal outerRadius = qMax<qreal>(62.0, qMin<qreal>(
        110.0, qMin((width() - 18.0) / 2.0, (height() - top - 92.0) / 4.0)));
    const qreal innerRatio = m_hasGeometry
        && (m_geometry.id == QStringLiteral("ibm.1200")
            || m_geometry.id == QStringLiteral("ibm.360")) ? 0.34 : 0.24;
    const qreal innerRadius = qMax<qreal>(18.0, outerRadius * innerRatio);
    const QPointF side0Centre(width() / 2.0, top + outerRadius + 4.0);
    const QPointF side1Centre(width() / 2.0, top + outerRadius * 3.0 + 30.0);
    drawSurface(painter, side0Centre, 0, outerRadius, innerRadius);
    drawSurface(painter, side1Centre, 1, outerRadius, innerRadius);

    painter.setPen(QColor(QStringLiteral("#465661")));
    QFont labelFont = painter.font();
    labelFont.setBold(true);
    labelFont.setPointSizeF(labelFont.pointSizeF() * 0.96);
    painter.setFont(labelFont);
    const int side0LabelY = int(side0Centre.y() + outerRadius + 3);
    const int side1LabelY = int(side1Centre.y() + outerRadius + 3);
    painter.drawText(QRectF(0, side0LabelY, width(), 18),
                     Qt::AlignCenter, tr("Side 0"));
    painter.drawText(QRectF(0, side1LabelY, width(), 18),
                     Qt::AlignCenter, tr("Side 1"));

    QFont statusFont = painter.font();
    statusFont.setBold(false);
    statusFont.setPointSizeF(statusFont.pointSizeF() * 0.92);
    painter.setFont(statusFont);
    painter.setPen((m_failed || !m_trackError.isEmpty())
                            ? QColor(QStringLiteral("#c6283e"))
                            : m_running ? QColor(QStringLiteral("#9a6100"))
                            : m_current > 0 ? completedColor()
                                            : QColor(QStringLiteral("#667681")));
    painter.drawText(QRectF(4, side1LabelY + 19, width() - 8, 19),
                     Qt::AlignCenter, statusText());
    if (m_hasGeometry && m_trackError.isEmpty())
        drawLegend(painter, side1LabelY + 39);
}

void DiskTrackMapWidget::drawSurface(QPainter &painter, const QPointF &centre,
                                     int side, qreal outerRadius,
                                     qreal innerRadius) const
{
    painter.setPen(QPen(QColor(QStringLiteral("#b8c2c9")), 1.0));
    painter.setBrush(QColor(QStringLiteral("#eef1f3")));
    painter.drawEllipse(centre, outerRadius + 4, outerRadius + 4);

    const int cylinders = m_hasGeometry ? qMax(1, m_geometry.cylinders) : 80;
    const qreal spacing = (outerRadius - innerRadius) / cylinders;

    int runStart = 0;
    TrackState runState = trackState(0, side);
    for (int cylinder = 1; cylinder <= cylinders; ++cylinder) {
        const TrackState nextState = cylinder < cylinders
            ? trackState(cylinder, side) : TrackState::Unselected;
        if (cylinder == cylinders || nextState != runState) {
            const qreal runOuter = outerRadius - runStart * spacing;
            const qreal runInner = outerRadius - cylinder * spacing;
            fillAnnulus(painter, centre, runOuter, qMax(innerRadius, runInner),
                        stateColor(runState));
            runStart = cylinder;
            runState = nextState;
        }
    }

    if (m_hasGeometry && m_geometry.encoding != DiskGeometry::RawScp) {
        painter.setPen(QPen(QColor(112, 128, 139, 42), 0.65));
        for (int sector = 0; sector < m_geometry.sectors; ++sector) {
            const qreal angle = sector * (2.0 * Pi / m_geometry.sectors);
            const QPointF inner(centre.x() + innerRadius * std::cos(angle),
                                centre.y() - innerRadius * std::sin(angle));
            const QPointF outer(centre.x() + outerRadius * std::cos(angle),
                                centre.y() - outerRadius * std::sin(angle));
            painter.drawLine(inner, outer);
        }
    }

    painter.setPen(QPen(QColor(92, 111, 124, 92), 0.75));
    painter.setBrush(Qt::NoBrush);
    const int guideInterval = cylinders <= 40 ? 5 : 10;
    for (int cylinder = guideInterval; cylinder < cylinders;
         cylinder += guideInterval) {
        const qreal radius = outerRadius - cylinder * spacing;
        painter.drawEllipse(centre, radius, radius);
    }

    painter.setPen(QPen(QColor(QStringLiteral("#8f9ca5")), 1.0));
    painter.setBrush(QColor(QStringLiteral("#f8fafb")));
    painter.drawEllipse(centre, innerRadius - 3, innerRadius - 3);
    painter.setBrush(QColor(QStringLiteral("#c7d0d6")));
    painter.drawEllipse(centre, 5, 5);
}

void DiskTrackMapWidget::fillAnnulus(QPainter &painter, const QPointF &centre,
                                     qreal outerRadius, qreal innerRadius,
                                     const QColor &color) const
{
    QPainterPath annulus;
    annulus.setFillRule(Qt::OddEvenFill);
    annulus.addEllipse(centre, outerRadius, outerRadius);
    annulus.addEllipse(centre, innerRadius, innerRadius);
    painter.fillPath(annulus, color);
}

void DiskTrackMapWidget::drawLegend(QPainter &painter, int y) const
{
    struct Item { QColor color; QString label; };
    const QList<Item> items{
        {stateColor(TrackState::Pending), tr("Pending")},
        {stateColor(TrackState::Active), tr("Active")},
        {completedColor(), completedLabel()},
        {stateColor(TrackState::Failed), tr("Failed")}
    };
    const QFontMetrics metrics(painter.font());
    int totalWidth = 0;
    for (const Item &item : items)
        totalWidth += 13 + metrics.horizontalAdvance(item.label) + 13;
    int x = qMax(0, (width() - totalWidth) / 2);
    for (const Item &item : items) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(item.color);
        painter.drawRoundedRect(QRectF(x, y + 4, 9, 9), 2, 2);
        x += 13;
        painter.setPen(QColor(QStringLiteral("#667681")));
        const int labelWidth = metrics.horizontalAdvance(item.label) + 2;
        painter.drawText(QRectF(x, y, labelWidth, 18),
                         Qt::AlignVCenter, item.label);
        x += labelWidth + 11;
    }
}

DiskTrackMapWidget::TrackState DiskTrackMapWidget::trackState(int cylinder,
                                                              int side) const
{
    if (!m_hasGeometry)
        return TrackState::Unselected;
    int selectedIndex = -1;
    for (int index = 0; index < m_tracks.size(); ++index) {
        if (m_tracks[index].cylinder == cylinder && m_tracks[index].head == side) {
            selectedIndex = index;
            break;
        }
    }
    if (selectedIndex < 0)
        return TrackState::Unselected;
    if (selectedIndex < m_current)
        return TrackState::Completed;
    if (selectedIndex == m_current && (m_running || m_failed))
        return m_failed ? TrackState::Failed : TrackState::Active;
    return TrackState::Pending;
}

QColor DiskTrackMapWidget::stateColor(TrackState state) const
{
    switch (state) {
    case TrackState::Unselected: return QColor(QStringLiteral("#e5e9ec"));
    case TrackState::Pending: return QColor(QStringLiteral("#cbd3d9"));
    case TrackState::Active: return QColor(QStringLiteral("#f0a000"));
    case TrackState::Completed: return completedColor();
    case TrackState::Failed: return QColor(QStringLiteral("#c6283e"));
    }
    return {};
}

QColor DiskTrackMapWidget::completedColor() const
{
    switch (m_phase) {
    case Phase::Erase: return QColor(QStringLiteral("#5f7482"));
    case Phase::Read: return QColor(QStringLiteral("#21834b"));
    case Phase::Write: return QColor(QStringLiteral("#1478c8"));
    case Phase::WriteVerify: return QColor(QStringLiteral("#198754"));
    case Phase::Verify: return QColor(QStringLiteral("#22874a"));
    }
    return {};
}

QString DiskTrackMapWidget::completedLabel() const
{
    if (m_hasGeometry && m_geometry.encoding == DiskGeometry::RawScp)
        return tr("Processed");
    switch (m_phase) {
    case Phase::Erase: return tr("Erased");
    case Phase::Read: return tr("Read");
    case Phase::Write: return tr("Written");
    case Phase::WriteVerify: return tr("Verified");
    case Phase::Verify: return tr("Verified");
    }
    return {};
}

QString DiskTrackMapWidget::statusText() const
{
    if (!m_trackError.isEmpty())
        return m_trackError;
    if (!m_hasGeometry)
        return tr("Geometry not resolved");
    const int total = m_tracks.size();
    if (m_failed && !m_receivedProgress)
        return tr("Operation failed before track processing began");
    if (m_failed && m_current < total) {
        const TrackAddress address = m_tracks[m_current];
        return tr("Stopped at track %1, side %2")
            .arg(address.cylinder).arg(address.head);
    }
    if (m_failed)
        return tr("Tracks completed; final step failed");
    if (!m_running && total > 0 && m_current >= total)
        return tr("%1 of %1 tracks complete").arg(total);
    if (m_running && m_current < total) {
        const TrackAddress address = m_tracks[m_current];
        return tr("Track %1, side %2  ·  %3 of %4 complete")
            .arg(address.cylinder).arg(address.head).arg(m_current).arg(total);
    }
    if (total != m_geometry.cylinders * m_geometry.heads)
        return tr("%1 selected tracks pending").arg(total);
    return tr("%1 tracks pending").arg(total);
}

QString DiskTrackMapWidget::geometryDetails() const
{
    if (m_geometry.encoding == DiskGeometry::RawScp)
        return tr("Up to %1 cylinders × %2 sides · raw flux; sectors are not fixed")
            .arg(m_geometry.cylinders).arg(m_geometry.heads);
    return tr("%1 cylinders × %2 sides · %3 sectors/track · %4")
        .arg(m_geometry.cylinders).arg(m_geometry.heads).arg(m_geometry.sectors)
        .arg(capacityText(m_geometry));
}

QString DiskTrackMapWidget::defaultDisplayName(const DiskGeometry &geometry)
{
    if (geometry.id == QStringLiteral("amiga.amigados"))
        return tr("Amiga 3.5-inch DD");
    if (geometry.id == QStringLiteral("atarist.720"))
        return tr("Atari ST 3.5-inch DD");
    if (geometry.id == QStringLiteral("ibm.1440"))
        return tr("IBM PC 3.5-inch HD");
    if (geometry.id == QStringLiteral("ibm.720"))
        return tr("IBM PC 3.5-inch DD");
    if (geometry.id == QStringLiteral("ibm.1200"))
        return tr("IBM PC 5.25-inch HD");
    if (geometry.id == QStringLiteral("ibm.360"))
        return tr("IBM PC 5.25-inch DD");
    if (geometry.encoding == DiskGeometry::RawScp)
        return tr("SuperCard Pro raw flux");
    return tr("Disk layout preview");
}
