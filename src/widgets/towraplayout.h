// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtWidgets/QLayout>

/** A row of widgets that goes on in a next line where the width ends, as
 * words in a paragraph do: a window with such a row can be made narrow. */
class toWrapLayout : public QLayout
{
    public:
        explicit toWrapLayout(QWidget *parent = nullptr, int across = 10, int down = 6);
        ~toWrapLayout() override;

        void addItem(QLayoutItem *item) override;
        int count() const override;
        QLayoutItem *itemAt(int index) const override;
        QLayoutItem *takeAt(int index) override;
        Qt::Orientations expandingDirections() const override;
        bool hasHeightForWidth() const override;
        int heightForWidth(int width) const override;
        void setGeometry(const QRect &rect) override;
        QSize sizeHint() const override;
        QSize minimumSize() const override;

    private:
        int place(const QRect &rect, bool move) const;

        QList<QLayoutItem*> Items;
        int Across, Down;
};
