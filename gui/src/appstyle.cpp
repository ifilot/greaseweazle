// SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appstyle.h"

#include <QApplication>
#include <QPainter>
#include <QStyleOptionMenuItem>

namespace {

constexpr int MenuLeftInset = 6;
constexpr int MenuIconSize = 16;
constexpr int MenuIconGap = 8;
constexpr int MenuRightInset = 8;
constexpr int MenuArrowWidth = 13;
constexpr int MenuRowHeight = 24;

const QColor MenuBackground(QStringLiteral("#f2f2f2"));
const QColor MenuBorder(QStringLiteral("#9b9b9b"));
const QColor MenuSelection(QStringLiteral("#d9eaf7"));
const QColor MenuSelectionBorder(QStringLiteral("#9dbbd3"));
const QColor MenuText(QStringLiteral("#111111"));
const QColor MenuDisabledText(QStringLiteral("#808080"));
const QColor MenuSeparator(QStringLiteral("#c5c5c5"));

} // namespace

AppStyle::AppStyle(QStyle *baseStyle)
    : QProxyStyle(baseStyle)
{
}

void AppStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                             QPainter *painter, const QWidget *widget) const
{
    if (element != PE_PanelMenu) {
        QProxyStyle::drawPrimitive(element, option, painter, widget);
        return;
    }

    // Paint the complete menu panel ourselves. Mixing a custom item renderer
    // with the platform menu frame leaves fragments of Vista's native gutter
    // and border visible on some Windows configurations.
    painter->save();
    painter->fillRect(option->rect, MenuBackground);
    painter->setPen(MenuBorder);
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
    painter->restore();
}

void AppStyle::drawControl(ControlElement element, const QStyleOption *option,
                           QPainter *painter, const QWidget *widget) const
{
    if (element != CE_MenuItem) {
        QProxyStyle::drawControl(element, option, painter, widget);
        return;
    }

    const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!item)
        return;

    painter->save();
    if (item->menuItemType == QStyleOptionMenuItem::Separator) {
        const int y = item->rect.center().y();
        painter->fillRect(item->rect, MenuBackground);
        painter->setPen(MenuSeparator);
        painter->drawLine(item->rect.left() + MenuLeftInset + MenuIconSize
                              + MenuIconGap,
                          y, item->rect.right() - MenuRightInset, y);
        painter->restore();
        return;
    }

    const bool enabled = item->state.testFlag(State_Enabled);
    const bool selected = enabled && item->state.testFlag(State_Selected);
    painter->fillRect(item->rect, MenuBackground);
    if (selected) {
        const QRect selection = item->rect.adjusted(1, 1, -1, -1);
        painter->fillRect(selection, MenuSelection);
        painter->setPen(MenuSelectionBorder);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(selection.adjusted(0, 0, -1, -1));
    }

    const QRect iconRect(item->rect.left() + MenuLeftInset,
                         item->rect.center().y() - MenuIconSize / 2,
                         MenuIconSize, MenuIconSize);
    if (!item->icon.isNull()) {
        const QIcon::Mode mode = enabled ? QIcon::Normal : QIcon::Disabled;
        item->icon.paint(painter, iconRect, Qt::AlignCenter, mode,
                         item->checked ? QIcon::On : QIcon::Off);
    } else if (item->checked) {
        painter->setPen(QPen(enabled ? MenuText : MenuDisabledText, 2));
        painter->drawLine(iconRect.left() + 3, iconRect.center().y(),
                          iconRect.left() + 7, iconRect.bottom() - 3);
        painter->drawLine(iconRect.left() + 7, iconRect.bottom() - 3,
                          iconRect.right() - 2, iconRect.top() + 3);
    }

    const QColor foreground = enabled ? MenuText : MenuDisabledText;
    painter->setPen(foreground);
    painter->setFont(item->font);

    const int textLeft = iconRect.right() + 1 + MenuIconGap;
    const int textRight = item->rect.right() - MenuRightInset
        - (item->menuItemType == QStyleOptionMenuItem::SubMenu ? MenuArrowWidth : 0);
    QString label = item->text;
    QString shortcut;
    const int tab = label.indexOf(QLatin1Char('\t'));
    if (tab >= 0) {
        shortcut = label.mid(tab + 1);
        label.truncate(tab);
    }

    const int shortcutWidth = shortcut.isEmpty()
        ? 0 : item->fontMetrics.horizontalAdvance(shortcut);
    const int shortcutGap = shortcut.isEmpty() ? 0 : 24;
    const QRect labelRect(textLeft, item->rect.top(),
                          qMax(0, textRight - textLeft - shortcutWidth - shortcutGap),
                          item->rect.height());
    const QRect shortcutRect(textRight - shortcutWidth, item->rect.top(),
                             shortcutWidth, item->rect.height());

    int textFlags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextShowMnemonic;
    if (!styleHint(SH_UnderlineShortcut, item, widget))
        textFlags |= Qt::TextHideMnemonic;
    painter->drawText(labelRect, textFlags | Qt::AlignLeft, label);
    if (!shortcut.isEmpty())
        painter->drawText(shortcutRect, textFlags | Qt::AlignRight, shortcut);

    if (item->menuItemType == QStyleOptionMenuItem::SubMenu) {
        const QPoint centre(item->rect.right() - MenuRightInset - 3,
                            item->rect.center().y());
        QPolygon triangle;
        triangle << QPoint(centre.x() - 3, centre.y() - 5)
                 << QPoint(centre.x() + 2, centre.y())
                 << QPoint(centre.x() - 3, centre.y() + 5);
        painter->setPen(Qt::NoPen);
        painter->setBrush(foreground);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawPolygon(triangle);
    }

    painter->restore();
}

int AppStyle::pixelMetric(PixelMetric metric, const QStyleOption *option,
                          const QWidget *widget) const
{
    switch (metric) {
    case PM_MenuPanelWidth:
        return 1;
    case PM_MenuHMargin:
    case PM_MenuVMargin:
        return 2;
    default:
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

QSize AppStyle::sizeFromContents(ContentsType type, const QStyleOption *option,
                                 const QSize &contentsSize, const QWidget *widget) const
{
    if (type != CT_MenuItem)
        return QProxyStyle::sizeFromContents(type, option, contentsSize, widget);

    const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!item)
        return contentsSize;
    if (item->menuItemType == QStyleOptionMenuItem::Separator)
        return QSize(contentsSize.width(), 7);

    QString label = item->text;
    QString shortcut;
    const int tab = label.indexOf(QLatin1Char('\t'));
    if (tab >= 0) {
        shortcut = label.mid(tab + 1);
        label.truncate(tab);
    }
    int width = MenuLeftInset + MenuIconSize + MenuIconGap
        + item->fontMetrics.horizontalAdvance(label) + MenuRightInset;
    if (!shortcut.isEmpty())
        width += 24 + item->fontMetrics.horizontalAdvance(shortcut);
    if (item->menuItemType == QStyleOptionMenuItem::SubMenu)
        width += MenuArrowWidth;
    return QSize(qMax(width, 100), MenuRowHeight);
}
