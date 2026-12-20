// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "docklets/toastwalk.h"

#include <QtWidgets/QWidget>

/** The tables of the query at the cursor as cards, each with the columns it
 * is joined by, and between them what joins them: the Query Model as the
 * Flow workspace draws it. It shows what the Query Model panel found and
 * nothing of its own; a query with subqueries stays with the panel's graph. */
class toFlowQueryCards : public QWidget
{
        Q_OBJECT;
    public:
        explicit toFlowQueryCards(QWidget *parent);

        void show(const toQueryShape &shape);
        QSize sizeHint() const override;

    protected:
        void paintEvent(QPaintEvent *event) override;

    private:
        struct Card { toQueryShape::Table table; QString joined; bool linked = false; };
        int place(QPainter *painter) const;

        QList<Card> Cards;
};
