// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "tools/towaitflow.h"

#include <QFontInfo>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>

#include <algorithm>

namespace
{
QString joined(const QString &first, const QString &second)
{
    if (first.isEmpty())
        return second;
    return second.isEmpty() ? first : first + QStringLiteral(" · ") + second;
}

QString title(const toWaitFlow::Node &node)
{
    return joined(node.id, node.label.simplified());
}

// Five curves share their ends. Put most of the spread at the outer
// session, so the branches separate cleanly at the common node.
void ribbon(QPainter &p, QPointF from, QPointF to, QColor red, QColor gold,
            qreal spread, bool incoming, bool dark)
{
    const qreal dx = to.x() - from.x();
    const auto strand = [&](qreal offset)
    {
        QPainterPath path(from);
        path.cubicTo(from + QPointF(dx * .45, offset * (incoming ? 1.8 : 0)),
                     to + QPointF(-dx * .45, offset * (incoming ? 0 : 1.8)), to);
        return path;
    };
    QLinearGradient gradient(from, to);
    gradient.setColorAt(0, red);
    gradient.setColorAt(1, gold);
    QPainterPath core = strand(-spread);
    core.connectPath(strand(spread).toReversed());
    p.save();
    p.setOpacity(dark ? .30 : .15);
    p.fillPath(core, gradient);
    for (int i = -2; i <= 2; ++i)
    {
        const QPainterPath line = strand(i * spread / 2);
        p.setOpacity(dark ? .11 : .045);
        p.strokePath(line, QPen(gradient, 9, Qt::SolidLine, Qt::RoundCap));
        p.setOpacity(1);
        p.strokePath(line, QPen(gradient, dark ? 2.5 : 2., Qt::SolidLine, Qt::RoundCap));
    }
    p.restore();
}
}

toWaitFlow::toWaitFlow(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("waitFlow"));
    setAccessibleName(tr("Wait chain"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void toWaitFlow::setChain(const Node &center, const QList<Node> &blockers, const QList<Node> &waiters)
{
    m_center = center;
    m_blockers = blockers;
    m_waiters = waiters;
    const QString role = blockers.isEmpty() ? tr("Blocking")
                         : waiters.isEmpty() ? tr("Waiting") : tr("Waits and blocks");
    QStringList description{joined(role, joined(title(center), center.detail))};
    for (const Node &node : blockers)
        description << joined(tr("Blocking"), joined(title(node), node.detail));
    for (const Node &node : waiters)
        description << joined(tr("Waiting"), joined(title(node), node.detail));
    setAccessibleDescription(description.join('\n'));
    update();
}

void toWaitFlow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor base(dark ? "#081422" : "#f8fbff"), ink(dark ? "#f3f6fd" : "#122c42");
    const QColor red(dark ? "#ff6038" : "#bb3618"), gold(dark ? "#ffbf4a" : "#a85e00");
    p.fillRect(rect(), base);
    p.setPen(ink);
    const bool incoming = !m_blockers.isEmpty(), outgoing = !m_waiters.isEmpty();
    const bool both = incoming && outgoing;
    if (!incoming && !outgoing)
    {
        const QString message = title(m_center).isEmpty() ? tr("Select a session to see its wait chain.")
            : tr("No blockers or waiters shown for %1.").arg(title(m_center));
        p.drawText(rect().adjusted(8, 0, -8, 0), Qt::AlignCenter | Qt::TextWordWrap, message);
        return;
    }

    const qreal w = width(), h = height();
    const int em = fontMetrics().height();
    const QString blocking = tr("Blocking"), waiting = tr("Waiting");
    const QString role = both ? tr("Waits and blocks") : outgoing ? blocking : waiting;
    QFont bold = font();
    bold.setBold(true);
    const auto text = [&](QRectF box, const QString &value, const QFont &face, QColor color, Qt::Alignment alignment)
    {
        p.setFont(face);
        p.setPen(color);
        p.drawText(box, alignment | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(value, Qt::ElideRight, qMax(0, int(box.width()))));
    };

    // When the pane is narrow or short, keep the selected ID
    // and actual counts, instead of compressing the labels into the arcs.
    if (w < (both ? 34 : 22) * em || h < (both ? 8 : 6) * em)
    {
        const QString counts = joined(incoming ? tr("%1 blocking").arg(m_blockers.size()) : QString(),
                                      outgoing ? tr("%1 waiting").arg(m_waiters.size()) : QString());
        if (h < 2 * em)
        {
            text(rect(), joined(m_center.id, counts), bold, ink, Qt::AlignCenter);
            return;
        }
        const int rows = h >= 3 * em ? 3 : 2;
        qreal y = (h - rows * em) / 2;
        text({6, y, w - 12, qreal(em)}, title(m_center), bold, ink, Qt::AlignCenter);
        if (rows == 3)
        {
            y += em;
            text({6, y, w - 12, qreal(em)}, joined(role, m_center.detail), font(), outgoing ? red : gold, Qt::AlignCenter);
        }
        text({6, y + em, w - 12, qreal(em)}, counts, font(), ink, Qt::AlignCenter);
        return;
    }

    // Use the desktop font as a floor. Large, sparse views can afford
    // larger type, while denser chains retain an extra row when possible.
    const int pixels = QFontInfo(font()).pixelSize();
    const qsizetype largest = qMax(m_blockers.size(), m_waiters.size());
    bold.setPixelSize(qMax(pixels, qBound(14, int(w / (both ? 52 : 40)), largest > 2 ? 18 : 24)));
    QFont small = font();
    small.setPixelSize(qMax(pixels, qRound(.8 * bold.pixelSize())));
    small.setWeight(QFont::DemiBold);
    const QFontMetrics names(bold), details(small);
    const int block = names.height() + details.height() + 2;
    const int row = block + 9;
    qreal area = h;
    if (largest > qMin(4, int(h / row)))
        area -= em + 8;
    const int capacity = qBound(1, int(area / row), 4);
    const QString extra = joined(m_blockers.size() > capacity ? tr("+%1 more blocking").arg(m_blockers.size() - capacity) : QString(),
                                 m_waiters.size() > capacity ? tr("+%1 more waiting").arg(m_waiters.size() - capacity) : QString());
    if (!extra.isEmpty())
        text({6, area, w - 12, h - area}, extra, font(), ink, Qt::AlignCenter);

    const qreal left = w * (both ? .25 : .28), right = w * (both ? .75 : .70);
    const QPointF center(both ? w / 2 : outgoing ? left : right, area * (both ? .66 : .50));
    const qreal radius = qBound(6., w / 105., 12.);
    const qreal gap = radius + qBound(8., w / 68., 18.);
    const auto node = [&](const Node &item, QPointF at, bool blocks, bool selected)
    {
        const QColor color = blocks ? red : gold;
        const bool middle = both && selected;
        const qreal r = blocks ? radius : radius * .78;
        QRadialGradient halo(at, 2.8 * r);
        QColor glow = color;
        glow.setAlpha(dark ? 150 : 85);
        halo.setColorAt(0, glow);
        glow.setAlpha(0);
        halo.setColorAt(1, glow);
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(at, 2.8 * r, 2.8 * r);
        p.setPen(QPen(color, blocks ? r * .38 : 1.5));
        p.setBrush(blocks ? base : gold);
        p.drawEllipse(at, r, r);
        if (middle)
        {
            p.setBrush(gold);
            p.setPen(Qt::NoPen);
            p.drawEllipse(at, r * .45, r * .45);
        }

        const QString name = title(item);
        const QString detail = joined(selected ? role : blocks ? blocking : waiting, item.detail.simplified());
        const qreal limit = middle ? w * .19 : (blocks ? left : w - right) - gap - 10;
        const qreal span = qMin(limit, qreal(qMax(names.horizontalAdvance(name), details.horizontalAdvance(detail)) + 3));
        const qreal x = middle ? at.x() - span / 2 : blocks ? at.x() - gap - span : at.x() + gap;
        const qreal y = middle ? qMax(3., (at.y() - block - gap) / 2) : at.y() - block / 2.;
        const auto align = middle ? Qt::AlignHCenter : Qt::AlignLeft;
        text({x, y, span, qreal(names.height())}, name, bold, ink, align);
        text({x, y + names.height() + 2, span, qreal(details.height())}, detail, small, color, align);
    };

    const auto branch = [&](const QList<Node> &items, bool before)
    {
        const int count = int(qMin<qsizetype>(items.size(), capacity));
        if (!count)
            return;
        const qreal pitch = area / count;
        const qreal spread = std::min({pitch * .30, (right - left) * .10, 29.});
        for (int i = 0; i < count; ++i)
        {
            const QPointF end(before ? left : right, (i + .5) * pitch);
            ribbon(p, before ? end : center, before ? center : end, red, gold, spread, before, dark);
            node(items.at(i), end, before, false);
        }
    };
    branch(m_blockers, true);
    branch(m_waiters, false);
    node(m_center, center, outgoing, true);
}
