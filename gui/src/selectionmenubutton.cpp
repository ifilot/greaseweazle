// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "selectionmenubutton.h"

#include <QAction>
#include <QMenu>
#include <QPainter>
#include <QSizePolicy>
#include <QStyleOptionButton>

namespace {

constexpr int SelectorLeftInset = 13;
constexpr int SelectorRightInset = 12;
constexpr int SelectorIconSize = 18;
constexpr int SelectorIconGap = 9;
constexpr int SelectorArrowArea = 25;

} // namespace

SelectionMenuButton::SelectionMenuButton(QWidget *parent)
    : QPushButton(parent)
{
    setMenu(new QMenu(this));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setProperty("selectionMenu", true);
}

void SelectionMenuButton::addItem(const QIcon &icon, const QString &text,
                                  const QVariant &data)
{
    auto *action = menu()->addAction(icon, text);
    action->setData(data);
    const int index = m_items.size();
    m_items.append(action);
    m_icons.append(icon);
    connect(action, &QAction::triggered, this, [this, index] {
        setCurrentIndex(index);
    });
    if (m_currentIndex < 0)
        setCurrentIndex(0);
}

int SelectionMenuButton::count() const
{
    return m_items.size();
}

int SelectionMenuButton::currentIndex() const
{
    return m_currentIndex;
}

QString SelectionMenuButton::currentText() const
{
    return m_currentIndex >= 0 ? m_items[m_currentIndex]->text() : QString();
}

QVariant SelectionMenuButton::currentData() const
{
    return m_currentIndex >= 0 ? m_items[m_currentIndex]->data() : QVariant();
}

int SelectionMenuButton::findData(const QVariant &data) const
{
    for (int index = 0; index < m_items.size(); ++index) {
        if (m_items[index]->data() == data)
            return index;
    }
    return -1;
}

void SelectionMenuButton::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_items.size() || index == m_currentIndex)
        return;
    m_currentIndex = index;
    const QAction *action = m_items[index];
    setText(action->text());
    setIcon(m_icons[index]);
    emit currentIndexChanged(index);
}

void SelectionMenuButton::paintEvent(QPaintEvent *)
{
    QStyleOptionButton option;
    initStyleOption(&option);
    option.features &= ~QStyleOptionButton::HasMenu;

    // Let the active stylesheet paint only the button's frame and background.
    // Drawing the contents here avoids platform-style menu-button metrics (most
    // visibly the almost-zero left inset used by some Windows Vista styles).
    QPainter painter(this);
    style()->drawControl(QStyle::CE_PushButtonBevel, &option, &painter, this);

    const bool enabled = option.state.testFlag(QStyle::State_Enabled);
    const bool pressed = option.state.testFlag(QStyle::State_Sunken);
    const QColor foreground = enabled ? QColor(QStringLiteral("#24323d"))
                                      : QColor(QStringLiteral("#98a3aa"));

    int textLeft = rect().left() + SelectorLeftInset;
    if (!icon().isNull()) {
        const QRect iconRect(textLeft,
                             rect().center().y() - SelectorIconSize / 2,
                             SelectorIconSize, SelectorIconSize);
        const QIcon::Mode mode = enabled ? QIcon::Normal : QIcon::Disabled;
        icon().paint(&painter, iconRect.translated(0, pressed ? 1 : 0),
                     Qt::AlignCenter, mode);
        textLeft = iconRect.right() + 1 + SelectorIconGap;
    }

    const int arrowRight = rect().right() - SelectorRightInset;
    const int textRight = arrowRight - SelectorArrowArea;
    const QRect textRect(textLeft, rect().top() + (pressed ? 1 : 0),
                         qMax(0, textRight - textLeft), rect().height());
    painter.setPen(foreground);
    painter.setFont(font());
    const QString label = fontMetrics().elidedText(text(), Qt::ElideRight,
                                                   textRect.width());
    painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter
                     | Qt::TextSingleLine | Qt::TextHideMnemonic, label);

    const QPoint centre(arrowRight - 3, rect().center().y() + (pressed ? 1 : 0));
    QPolygon triangle;
    triangle << QPoint(centre.x() - 5, centre.y() - 2)
             << QPoint(centre.x() + 5, centre.y() - 2)
             << QPoint(centre.x(), centre.y() + 3);
    painter.setPen(Qt::NoPen);
    painter.setBrush(foreground);
    painter.drawPolygon(triangle);
}
