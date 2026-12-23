// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowgrids.h"

#include <QtGui/QFontMetrics>
#include <QtWidgets/QHeaderView>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QStyle>
#include <QtWidgets/QTableView>

namespace
{
    // the room around a cell's text that the sheet gives it (QTableView[flowGrid] in toLook)
    const int Around = 14;

    void repolish(QWidget *widget)
    {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }

    void take(QTableView *grid)
    {
        QHeaderView *rows = grid->verticalHeader();
        grid->setProperty("flowRowWas", rows->defaultSectionSize());
        grid->setProperty("flowLinesWas", grid->showGrid());
        grid->setProperty("flowHeadWas", int(grid->horizontalHeader()->defaultAlignment()));
        grid->setProperty("flowGrid", true);
        // a width the user drags is kept until other rows come
        if (!grid->horizontalHeader()->property("flowWatched").toBool())
        {
            QHeaderView *head = grid->horizontalHeader();
            head->setProperty("flowWatched", true);
            QObject::connect(head, &QHeaderView::sectionResized, head, [head]
            {
                if (QGuiApplication::mouseButtons() & Qt::LeftButton)
                    head->setProperty("widthsChosen", true);
            });
        }
        const int high = QFontMetrics(grid->font()).height() + Around;
        rows->setMaximumSectionSize(high);
        rows->setDefaultSectionSize(high);
        rows->setMinimumSectionSize(high);
        grid->setShowGrid(false);
        grid->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        repolish(grid);
        // the heading takes its rule by the grid's mark, and was dressed before the mark was there
        repolish(grid->horizontalHeader());
    }

    void follow(QTableView *grid)
    {
        if (!grid->isVisible() || !grid->model())
            return;
        QHeaderView *head = grid->horizontalHeader();
        // rows newly read: the columns as wide as what they hold, with the room around it
        const QString now = QStringLiteral("%1/%2/%3").arg(quintptr(grid->model())).arg(grid->model()->rowCount()).arg(grid->model()->columnCount());
        int last = -1;
        for (int v = head->count() - 1; v >= 0 && last < 0; --v)
            if (!head->isSectionHidden(head->logicalIndex(v)))
                last = head->logicalIndex(v);
        // The grid sizes its columns too, when its rows come: a fit made before
        // that was lost, and the same grid came out differently from one time to
        // the next. Widths that are neither this fit's nor dragged are fitted again.
        const auto widths = [&]
        {
            int sum = 0;
            for (int i = 0; i < head->count(); ++i)
                if (i != last && !head->isSectionHidden(i))
                    sum += head->sectionSize(i);
            return sum;
        };
        const bool fresh = grid->property("flowFitted").toString() != now;
        if (fresh)
            head->setProperty("widthsChosen", QVariant());
        if (grid->model()->rowCount() > 0
                && (fresh || (!head->property("widthsChosen").toBool() && head->property("flowWidths").toInt() != widths())))
        {
            grid->setProperty("flowFitted", now);
            for (int i = 0; i < head->count(); ++i)
                if (!head->isSectionHidden(i) && head->sectionResizeMode(i) == QHeaderView::Interactive)
                    head->resizeSection(i, qMin(420, qMax(head->sectionSizeHint(i), static_cast<QAbstractItemView*>(grid)->sizeHintForColumn(i)) + Around));
            head->setProperty("flowWidths", widths());
        }
        // the last column that shows takes the room that is left, so the lines run to the edge
        // not a column of numbers: stretched, they stand at the far edge, away from the rest of their row
        if (last >= 0 && head->sectionResizeMode(last) != QHeaderView::Stretch && grid->model()->rowCount() > 0
                && (grid->model()->index(0, last).data(Qt::TextAlignmentRole).toInt() & Qt::AlignRight))
            last = -1;
        // not where the columns are wider than the grid: there it would be cut to nothing
        if (last >= 0 && head->sectionResizeMode(last) != QHeaderView::Stretch
                && head->length() - head->sectionSize(last) + 60 > grid->viewport()->width())
            last = -1;
        for (int i = 0; i < head->count(); ++i)
        {
            const bool stretched = head->sectionResizeMode(i) == QHeaderView::Stretch;
            if (i == last && !stretched && head->sectionResizeMode(i) == QHeaderView::Interactive)
            {
                head->setProperty("flowStretched", i);
                head->setSectionResizeMode(i, QHeaderView::Stretch);
            }
            else if (i != last && stretched && head->property("flowStretched").toInt() == i && head->property("flowStretched").isValid())
            {
                head->setSectionResizeMode(i, QHeaderView::Interactive);
                head->setProperty("flowStretched", QVariant());
            }
        }
    }
}

void toFlowGrids::dress(QWidget *root)
{
    if (!root)
        return;
    for (QTableView *grid : root->findChildren<QTableView*>())
    {
        if (!grid->property("flowGrid").toBool())
            take(grid);
        follow(grid);
    }
}

void toFlowGrids::undress(QWidget *root)
{
    if (!root)
        return;
    for (QTableView *grid : root->findChildren<QTableView*>())
    {
        if (!grid->property("flowGrid").toBool())
            continue;
        QHeaderView *rows = grid->verticalHeader(), *head = grid->horizontalHeader();
        const int was = grid->property("flowRowWas").toInt();
        rows->setMinimumSectionSize(was);
        rows->setDefaultSectionSize(was);
        rows->setMaximumSectionSize(was);
        grid->setShowGrid(grid->property("flowLinesWas").toBool());
        head->setDefaultAlignment(Qt::Alignment(grid->property("flowHeadWas").toInt()));
        if (head->property("flowStretched").isValid())
        {
            const int i = head->property("flowStretched").toInt();
            if (i >= 0 && i < head->count())
                head->setSectionResizeMode(i, QHeaderView::Interactive);
            head->setProperty("flowStretched", QVariant());
        }
        grid->setProperty("flowGrid", QVariant());
        grid->setProperty("flowFitted", QVariant());
        repolish(grid);
        repolish(head);
    }
}
