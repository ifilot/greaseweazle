// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPushButton>
#include <QVariant>

class QAction;
class QPaintEvent;

class SelectionMenuButton final : public QPushButton
{
    Q_OBJECT

public:
    explicit SelectionMenuButton(QWidget *parent = nullptr);

    void addItem(const QIcon &icon, const QString &text, const QVariant &data = {});
    int count() const;
    int currentIndex() const;
    QString currentText() const;
    QVariant currentData() const;
    int findData(const QVariant &data) const;

public slots:
    void setCurrentIndex(int index);

signals:
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QList<QAction *> m_items;
    QList<QIcon> m_icons;
    int m_currentIndex = -1;
};
