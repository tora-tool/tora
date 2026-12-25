// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowquerycards.h"

#include "flow/toflowicons.h"
#include "core/tolooktokens.h"

#include <QtGui/QFontDatabase>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

namespace
{
    const int Side = 17, Top = 16, Head = 34, Key = 27, Link = 38, Loose = 14;
}

toFlowQueryCards::toFlowQueryCards(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("flowQueryCards");
}

void toFlowQueryCards::show(const toQueryShape &shape)
{
    Cards.clear();
    // In the order of the statement; a table follows the one it is joined to
    // where the statement lets it, and says what joins the two
    QList<toQueryShape::Table> left = shape.tables;
    QStringList placed;
    while (!left.isEmpty())
    {
        int take = 0;
        QString by;
        for (int i = 0; i < left.size() && by.isEmpty() && !placed.isEmpty(); ++i)
            for (const toQueryShape::Join &join : shape.joins)
                if ((join.from == left.at(i).id && placed.contains(join.to)) || (join.to == left.at(i).id && placed.contains(join.from)))
                {
                    take = i;
                    by = join.left + QStringLiteral(" = ") + join.right;
                    break;
                }
        Card card;
        card.table = left.takeAt(take);
        card.joined = by;
        card.linked = !by.isEmpty();
        placed << card.table.id;
        Cards << card;
    }
    updateGeometry();
    update();
}

QSize toFlowQueryCards::sizeHint() const
{
    return QSize(260, place(nullptr));
}

int toFlowQueryCards::place(QPainter *p) const
{
    const toLookTokens &t = toLook::tokens();
    QFont strong = font();
    strong.setWeight(QFont::DemiBold);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(font().pointSizeF() * 0.95);
    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.9);
    const int wide = width() - 2 * Side;
    int y = Top;
    for (int i = 0; i < Cards.size(); ++i)
    {
        const Card &card = Cards.at(i);
        if (i > 0)
        {
            if (card.linked)
            {
                if (p)
                {
                    const int x = Side + 35;
                    p->setPen(QPen(t.mint, 2));
                    p->drawLine(x, y, x, y + Link);
                    p->setPen(Qt::NoPen);
                    p->setBrush(t.mint);
                    p->drawEllipse(QPoint(x, y), 4, 4);
                    p->drawEllipse(QPoint(x, y + Link), 4, 4);
                    p->setFont(small);
                    p->setPen(t.soft);
                    p->drawText(QRect(x + 13, y, wide - 50, Link), Qt::AlignVCenter | Qt::AlignLeft,
                                QFontMetrics(small).elidedText(card.joined, Qt::ElideRight, wide - 50));
                }
                y += Link;
            }
            else
                y += Loose;
        }
        const int rows = qMax(1, int(card.table.keys.size()));
        const int high = Head + (card.table.keys.isEmpty() ? 0 : rows * Key);
        if (p)
        {
            const QRectF box(Side + 0.5, y + 0.5, wide - 1, high - 1);
            p->setPen(QPen(t.line, 1));
            p->setBrush(t.paper);
            p->drawRoundedRect(box, 7, 7);
            p->drawPixmap(QRect(Side + 12, y + (Head - 17) / 2, 17, 17), toFlowIcons::shownPixmap("tables", t.mint, 17));
            p->setFont(strong);
            p->setPen(t.ink);
            const int aliasWide = card.table.alias.isEmpty() ? 0 : QFontMetrics(strong).horizontalAdvance(card.table.alias) + 14;
            p->drawText(QRect(Side + 38, y, wide - 50 - aliasWide, Head), Qt::AlignVCenter | Qt::AlignLeft,
                        QFontMetrics(strong).elidedText(card.table.name, Qt::ElideMiddle, wide - 50 - aliasWide));
            if (!card.table.alias.isEmpty())
            {
                p->setPen(t.soft);
                p->drawText(QRect(Side, y, wide - 12, Head), Qt::AlignVCenter | Qt::AlignRight, card.table.alias);
            }
            p->setFont(mono);
            for (int k = 0; k < card.table.keys.size(); ++k)
            {
                const int top = y + Head + k * Key;
                p->setPen(t.line);
                p->drawLine(Side + 1, top, Side + wide - 2, top);
                p->setPen(t.soft);
                p->drawText(QRect(Side + 12, top, wide - 24, Key), Qt::AlignVCenter | Qt::AlignLeft,
                            QFontMetrics(mono).elidedText(card.table.keys.at(k), Qt::ElideRight, wide - 24));
            }
        }
        y += high;
    }
    return y + Top;
}

void toFlowQueryCards::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), toLook::tokens().panel);
    place(&p);
}
