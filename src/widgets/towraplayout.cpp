// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/towraplayout.h"

#include <QtWidgets/QWidget>

toWrapLayout::toWrapLayout(QWidget *parent, int across, int down)
    : QLayout(parent)
    , Across(across)
    , Down(down)
{
    setContentsMargins(0, 0, 0, 0);
}

toWrapLayout::~toWrapLayout()
{
    while (QLayoutItem *item = takeAt(0))
        delete item;
}

void toWrapLayout::addItem(QLayoutItem *item)
{
    Items.append(item);
}

int toWrapLayout::count() const
{
    return Items.size();
}

QLayoutItem *toWrapLayout::itemAt(int index) const
{
    return Items.value(index);
}

QLayoutItem *toWrapLayout::takeAt(int index)
{
    return index >= 0 && index < Items.size() ? Items.takeAt(index) : nullptr;
}

Qt::Orientations toWrapLayout::expandingDirections() const
{
    return {};
}

bool toWrapLayout::hasHeightForWidth() const
{
    return true;
}

int toWrapLayout::heightForWidth(int width) const
{
    return place(QRect(0, 0, width, 0), false);
}

void toWrapLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    place(rect, true);
}

QSize toWrapLayout::sizeHint() const
{
    // all in one line, where there is room for it
    const QMargins m = contentsMargins();
    int width = 0, height = 0;
    for (const QLayoutItem *item : Items)
    {
        if (item->isEmpty())
            continue;
        width += item->sizeHint().width() + (width ? Across : 0);
        height = qMax(height, item->sizeHint().height());
    }
    return QSize(width + m.left() + m.right(), height + m.top() + m.bottom());
}

QSize toWrapLayout::minimumSize() const
{
    // as narrow as its widest part
    const QMargins m = contentsMargins();
    QSize size;
    for (const QLayoutItem *item : Items)
        if (!item->isEmpty())
            size = size.expandedTo(item->minimumSize());
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int toWrapLayout::place(const QRect &rect, bool move) const
{
    const QMargins m = contentsMargins();
    const QRect inside = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    int x = inside.x(), y = inside.y(), line = 0;
    for (QLayoutItem *item : Items)
    {
        if (item->isEmpty())
            continue;
        const QSize want = item->sizeHint();
        if (x > inside.x() && x + want.width() > inside.right() + 1)
        {
            x = inside.x();
            y += line + Down;
            line = 0;
        }
        if (move)
            item->setGeometry(QRect(QPoint(x, y), QSize(qMin(want.width(), inside.width()), want.height())));
        x += want.width() + Across;
        line = qMax(line, want.height());
    }
    return y + line - rect.y() + m.bottom();
}
