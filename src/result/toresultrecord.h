// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "widgets/toresultmodeledit.h"

#include <QtCore/QAbstractTableModel>
#include <QtCore/QList>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QPointer>
#include <QtWidgets/QTableView>

class toResultTableViewEdit;
class toRecordDelegate;

/** One row of the grid's model, a line per column. It holds no value: what
 * is read, asked and written is the grid's model's, for the row it stands on
 * (docs/RECORD-VIEW.md). */
class toRecordModel : public QAbstractTableModel
{
        Q_OBJECT;
    public:
        explicit toRecordModel(QObject *parent);

        /** The grid's model and those of its columns that are shown, in their order */
        void setSource(toResultModelEdit *source, const QList<int> &columns);
        toResultModelEdit *source() const
        {
            return Source;
        }

        const QList<int> &columns() const
        {
            return Columns;
        }

        /** The grid's row to stand on. It stays that row when others come or
         * go. Standing on none, the model has no lines. */
        void setRow(int row);
        /** Its number in the grid now, or -1 when there is none */
        int row() const;

        /** The grid's cell behind a line */
        QModelIndex toSource(const QModelIndex &index) const;
        /** The line of a column of the grid, or -1 */
        int lineOf(int column) const
        {
            return Columns.indexOf(column);
        }

        int rowCount(const QModelIndex &parent = QModelIndex()) const override;
        int columnCount(const QModelIndex &parent = QModelIndex()) const override;
        QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
        bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
        Qt::ItemFlags flags(const QModelIndex &index) const override;
        QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    signals:
        /** The row it stood on was taken out, or the rows are read again */
        void rowGone();
        /** Rows came or went: its row may have another number, and there are more or fewer */
        void moved();

    private:
        void all();

        QPointer<toResultModelEdit> Source;
        QList<int> Columns;
        QPersistentModelIndex Row;
        // on a row, until it is taken out
        bool Standing = false;
};

/** The single record view of the Data tab: the grid's current row on its
 * side, edited by the grid's rules. */
class toResultRecord : public QTableView
{
        Q_OBJECT;
    public:
        explicit toResultRecord(QWidget *parent);

        /** The grid whose row is shown: its rules are asked, its cursor follows */
        void attach(toResultTableViewEdit *grid);

        /** Shows a row of the grid's model, in the model's own columns; no
         * row and no line while the model is reading. A row that is being
         * typed into stays: false then, and who wants another row ends the
         * edit first. */
        bool show(toResultModelEdit *model, int row);
        /** Nothing to show: the rows are being read */
        void clear();
        /** What stands in the view while it shows no row; empty for nothing */
        void setNote(const QString &note);
        QString note() const
        {
            return Note;
        }

        /** The grid's row shown, or -1 */
        int row() const
        {
            return Lines->row();
        }
        /** The grid's column the cursor is on, or the first one shown */
        int column() const;

        toRecordModel *lines() const
        {
            return Lines;
        }

        /** What is being typed goes into the row, and its editor closes */
        void endEdit();
        /** Whether a line is being typed into */
        bool editing() const
        {
            return state() == QAbstractItemView::EditingState;
        }

    signals:
        /** The Delete key, as in the grid: the row shown, after a question */
        void deleteAsked();
        /** The row shown is gone, or its number changed */
        void rowGone();
        void moved();

    protected:
        void paintEvent(QPaintEvent *event) override;
        bool edit(const QModelIndex &index, EditTrigger trigger, QEvent *event) override;
        void keyPressEvent(QKeyEvent *event) override;
        void contextMenuEvent(QContextMenuEvent *event) override;
        void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;

    private:
        toRecordModel *Lines;
        toRecordDelegate *Delegate;
        QPointer<toResultTableViewEdit> Grid;
        // the name of the column the cursor stood on last
        QString StoodOn;
        QString Note;
};
