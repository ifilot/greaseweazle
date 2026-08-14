// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskformats.h"

#include <QWidget>

class QPaintEvent;
class QPainter;

class DiskTrackMapWidget final : public QWidget
{
public:
    enum class Phase { Erase, Read, Write, WriteVerify, Verify };

    explicit DiskTrackMapWidget(Phase phase, QWidget *parent = nullptr);

    QSize sizeHint() const override;

    void setGeometry(const DiskGeometry &geometry, const QString &displayName = {});
    void setUnresolved(const QString &message);
    void setTrackSpec(const QString &trackSpec);
    void setPhase(Phase phase);
    bool isReady() const;

    void start();
    void setProgress(int current, int total);
    void finish(bool success);
    void reset();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    enum class TrackState { Unselected, Pending, Active, Completed, Failed };

    void rebuildTracks();
    void drawSurface(QPainter &painter, const QPointF &centre, int side,
                     qreal outerRadius, qreal innerRadius) const;
    void fillAnnulus(QPainter &painter, const QPointF &centre,
                     qreal outerRadius, qreal innerRadius,
                     const QColor &color) const;
    void drawLegend(QPainter &painter, int y) const;
    TrackState trackState(int cylinder, int side) const;
    QColor stateColor(TrackState state) const;
    QColor completedColor() const;
    QString completedLabel() const;
    QString statusText() const;
    QString geometryDetails() const;
    static QString defaultDisplayName(const DiskGeometry &geometry);

    Phase m_phase;
    DiskGeometry m_geometry;
    QVector<TrackAddress> m_tracks;
    QString m_displayName;
    QString m_message;
    QString m_trackSpec;
    QString m_trackError;
    int m_current = 0;
    bool m_hasGeometry = false;
    bool m_running = false;
    bool m_failed = false;
    bool m_receivedProgress = false;
};
