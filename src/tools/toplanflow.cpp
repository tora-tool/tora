// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toplanflow.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QShowEvent>
#include <QTreeView>
#include <QVBoxLayout>

namespace
{
QString operation(const QModelIndex &index, bool verbose = false)
{
    QString name = index.data().toString();
    // PostgreSQL sort keys and join predicates can be much wider than the
    // graph. Keep them in the tooltip and the underlying plan tree.
    for (int field : {1, 2})
    {
        const QString value = index.siblingAtColumn(field).data().toString().trimmed();
        if (!value.isEmpty() && (verbose || field == 2 || !value.contains(':')))
            name += " " + value;
    }
    return name.simplified();
}

QString details(const QModelIndex &index)
{
    const auto rows = index.siblingAtColumn(7).data().toString();
    const auto cost = index.siblingAtColumn(4).data().toString();
    QStringList text;
    if (!rows.isEmpty())
        text << toPlanFlow::tr("%1 rows").arg(rows);
    if (!cost.isEmpty())
        text << toPlanFlow::tr("cost %1").arg(cost);
    return text.join(" · ");
}

void ribbon(QPainter &p, QPointF a, QPointF b, QColor ink, qreal depth)
{
    const qreal span = b.x() - a.x();
    p.setBrush(Qt::NoBrush);
    for (int i = -4; i <= 4; ++i)
    {
        QPainterPath path(a);
        path.cubicTo(a + QPointF(span * .44, depth * (i - 2) / 4),
                     b - QPointF(span * .40, depth * (.64 * i - 2) / 4), b);
        ink.setAlpha(i == 0 ? 255 : 140);
        p.setPen(QPen(ink, i == 0 ? 2.3 : 1.5));
        p.drawPath(path);
    }
}
}

toPlanFlow::toPlanFlow(QWidget *parent) : QWidget(parent), steps(new QComboBox(this))
{
    setObjectName("worksheetPlanFlow");
    setAccessibleName(tr("Last execution plan"));
    auto *layout = new QVBoxLayout(this);
    auto *header = new QHBoxLayout;
    header->addWidget(new QLabel(tr("Last plan · Estimates"), this));
    steps->setObjectName("planOperation");
    steps->setAccessibleName(tr("Plan operation"));
    steps->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    steps->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    header->addWidget(steps, 1);
    layout->addLayout(header);
    layout->addStretch();
    connect(steps, &QComboBox::activated, this, [this](int i) {
        const auto index = steps->itemData(i).value<QPersistentModelIndex>();
        if (source && index.isValid() && index.model() == source->model())
            source->setCurrentIndex(index);
    });
    steps->hide();
}

void toPlanFlow::attach(QTreeView *tree)
{
    disconnect(selectionChanged);
    disconnect(modelGone);
    source = tree;
    steps->clear();
    steps->hide();
    setAccessibleDescription({});
    steps->setToolTip({});
    if (tree && tree->model())
    {
        selectionChanged = connect(tree->selectionModel(), &QItemSelectionModel::currentChanged,
                                   this, &toPlanFlow::select);
        modelGone = connect(tree->model(), &QObject::destroyed, this, [this] { attach(nullptr); });
        if (isVisible())
            populate();
    }
    update();
}

void toPlanFlow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!steps->count())
        populate();
}

void toPlanFlow::populate()
{
    if (!source || !source->model())
        return;
    const QAbstractItemModel *model = source->model();
    // The first row carries the SQL id. Only its descendants are operations.
    const QModelIndex root = model->index(0, 0);
    if (!root.isValid())
        return;
    QList<QModelIndex> todo{root};
    while (!todo.isEmpty())
    {
        const QModelIndex index = todo.takeLast();
        if (index != root)
            steps->addItem(tr("%1  %2").arg(steps->count() + 1).arg(operation(index)),
                           QVariant::fromValue(QPersistentModelIndex(index)));
        for (int i = model->rowCount(index); i > 0; --i)
            todo.append(model->index(i - 1, 0, index));
    }
    steps->setVisible(steps->count() > 0);
    select(source->currentIndex());
}

void toPlanFlow::select(const QModelIndex &index)
{
    if (!steps->count())
        return;
    const QPersistentModelIndex row(index.siblingAtColumn(0));
    const int position = steps->findData(QVariant::fromValue(row));
    steps->setCurrentIndex(qMax(0, position));
    const auto selected = steps->currentData().value<QPersistentModelIndex>();
    steps->setToolTip(operation(selected, true));
    setAccessibleDescription(operation(selected) + " · " + details(selected));
    update();
}

void toPlanFlow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor paper(dark ? 0x091523 : 0xffffff), text(dark ? 0xedf4ff : 0x132b43);
    const QColor mint(dark ? 0x58e6cc : 0x006f65), gold(dark ? 0xffbd59 : 0x945000);
    const QColor blue(dark ? 0x80aeff : 0x305fbb);
    p.fillRect(rect(), paper);
    p.setPen(text);
    const int line = fontMetrics().height();
    const QRect area = rect().adjusted(14, layout()->itemAt(0)->geometry().bottom() + 8, -14, -8);
    if (area.isEmpty())
        return;
    p.setClipRect(area);
    const QModelIndex node = steps->currentData().value<QPersistentModelIndex>();
    if (!node.isValid())
    {
        p.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, tr("Use Explain to load an execution plan."));
        return;
    }
    QFont strong = font();
    strong.setWeight(QFont::DemiBold);
    const auto label = [&](QRect box, const QString &name, const QString &value, int align) {
        p.setPen(text);
        p.setFont(strong);
        p.drawText(box, align | Qt::AlignTop, p.fontMetrics().elidedText(name, Qt::ElideMiddle, box.width()));
        p.setFont(font());
        p.setPen(dark ? QColor(0xb3c6da) : QColor(0x455e77));
        p.drawText(box.translated(0, line + 1), align | Qt::AlignTop,
                   fontMetrics().elidedText(value, Qt::ElideRight, box.width()));
    };
    const auto dot = [&](QPointF point, QColor color) {
        p.setPen(QPen(color, 2));
        p.setBrush(paper);
        p.drawEllipse(point, 5, 5);
    };
    const auto *model = node.model();
    const int count = model->rowCount(node);
    const bool parent = node.parent().parent().isValid();
    if ((!count && !parent) || area.width() < line * 18 || area.height() < line * 8)
    {
        label(area, operation(node), details(node), Qt::AlignHCenter);
        return;
    }
    const int w = area.width() * 38 / 100;
    const int x = area.left() + (count ? (parent ? area.width() / 2 : area.width() * 3 / 4) : area.width() / 4);
    const QPoint center(x, area.center().y());
    const int depth = qMin(area.height() / 5, 38);
    for (int i = 0; i < qMin(count, 2); ++i)
    {
        const auto child = model->index(i, 0, node);
        const bool bottom = i == 1;
        const int y = count == 1 ? center.y() : center.y() + (bottom ? 1 : -1) * area.height() / 6;
        const QPoint input(area.left() + 7, y);
        const QColor color = bottom ? blue : mint;
        ribbon(p, input, center, color, depth);
        dot(input, color);
        label(QRect(area.left(), y + (bottom ? 9 : -2 * line - 10), w, 2 * line + 4),
              operation(child), bottom && count > 2 ? tr("+%1 more inputs").arg(count - 2) : details(child), Qt::AlignLeft);
    }
    if (parent)
    {
        const QPoint output(area.right() - 7, center.y());
        ribbon(p, center, output, gold, depth);
        dot(output, gold);
        label(QRect(area.right() - w, center.y() + 10, w, 2 * line + 4),
              operation(node.parent()), details(node.parent()), Qt::AlignRight);
    }
    dot(center, gold);
    const int left = count ? area.left() + w + 4 : area.left();
    label(QRect(left, area.top(), area.right() - left, 2 * line + 4), operation(node), details(node),
          count ? Qt::AlignRight : Qt::AlignLeft);
}
