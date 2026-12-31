
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#ifndef TORESULTTABLEVIEWEDIT_H
#define TORESULTTABLEVIEWEDIT_H


#include "core/toqvalue.h"
#include "core/tosql.h"
#include "core/toresult.h"
#include "core/toconnection.h"

#include <QtCore/QObject>
#include <QtCore/QAbstractTableModel>
#include <QTableView>
#include <QtCore/QModelIndex>
#include <QtCore/QList>
#include <QtCore/QPointer>
#include <QHeaderView>
#include <QMenu>
#include "tools/toresulttableview.h"

class toResultModel;
class toResultModelEdit;

/*! \brief Displays query result as a table and provides functionality to edit it.
  Used in Schema browser tool.
*/
class toResultTableViewEdit : public toResultTableView
{
        Q_OBJECT;
    public:
        /**
         * Creates a new tableview for editing data
         *
         * @param readable use readable headers
         * @param numberColumn display vertical header
         * @param parent qobject parent
         * @param name sets objectName property
         */
        toResultTableViewEdit(QWidget *parent,
                              const char *name = 0);
        virtual ~toResultTableViewEdit(void);


        /**
         * Reimplemented to create query and new model.
         */
        virtual void query(const QString &sql, toQueryParams const& param);

        /** The same in a session that is given: the one that holds changes
         * posted and not committed, so that the grid shows them. */
        void queryIn(QSharedPointer<toConnectionSubLoan> &session, const QString &sql, toQueryParams const& param);

        /** The key columns that the statement given next has first in its
         * list: the rows are found by them. */
        void setPriKeys(const QList<QString> &keys)
        {
            PriKeys = keys;
        }

        toResultModelEdit* editModel();

        /** Whether the grid's query was run in the session it was handed,
         *  the one the tab posts in. */
        bool readsInSession() const
        {
            return InSession;
        }
        /** The database's mark of a moment just before the rows in the grid
         *  were read (toConnectionTraits::markNow). Empty: the database has
         *  none, or gave none. */
        QString readMark() const
        {
            return ReadMark;
        }

        /** What is being typed into a cell goes into the row, and the cell's
         * editor closes. The single record view asks the same of itself. */
        void endEdit();
        /** Whether a cell is being typed into */
        bool editing() const
        {
            return state() == QAbstractItemView::EditingState;
        }

        /** A double click or the edit key on a value that is not typed in
         * its cell opens it in a window of its own: bytes (to look at), a
         * LOB, a text of several lines or one longer than there is room
         * for. @param width the room the cell has; @param over the view the
         * window belongs to. @return whether it was opened */
        static bool largeEditorFor(QAbstractItemModel *model, const QModelIndex &index, EditTrigger trigger, int width, QWidget *over);

        void exportObject(QString &owner, QString &name) const override
        {
            owner = Owner;
            name = Table;
        }
    protected slots:
        // reimplemented
        virtual void slotHandleDoubleClick(const QModelIndex &);

        // reimplemented
        // Hide all "additional" PriKey columns (staring from 1st column)
        virtual void slotApplyColumnRules(void);

    public:
        /** Whether Duplicate has a row to copy: the row of the cursor, marked */
        bool rowToCopy() const;

        /** The row that was left takes the cursor and the mark back (the
         *  database refused it). What the view still does with the key or
         *  the press that left the row comes after this call: the mark is
         *  put right again when that returns. */
        void sendBack(const QModelIndex &cell);

    public slots:

        /**
         * Calls Model to add new record.
         */
        void addRecord(void);

        /**
         * Calls Model to add new record.
         */
        void duplicateRecord(void);

        /**
         * Calls Model to delete current record
         */
        void deleteRecord(void);

        /**
         * Asks whether the rows selected are to be deleted, and deletes them
         * (the Delete key)
         */
        void deleteAsked(void);

        /**
         * Clears Changes
         */
        void revertChanges(void);

        /**
         * Handle signal from model when rows are added
         */
        void handleNewRows(const QModelIndex &parent, int start, int end);

    protected:
        /** The rows the user marked, the last one first. What Delete and
         *  Duplicate act on: the current cell alone is no choice. */
        QList<int> markedRows() const;

        /** Puts the cursor into the row just added */
        void moveToNew(int row);

        /**
         * Reimplemented to handle delete key
         */
        virtual void keyPressEvent(QKeyEvent * event);

        /** A press or a drag that the cursor was sent back from marks the
         *  cursor's cell and ends there. */
        void mousePressEvent(QMouseEvent *event) override;
        void mouseMoveEvent(QMouseEvent *event) override;
        void mouseReleaseEvent(QMouseEvent *event) override;

        /** A double click on a long value opens it in a window of its own;
         *  a short one is typed in its cell. */
        bool edit(const QModelIndex &index, EditTrigger trigger, QEvent *event) override;

        /*
         * Helper function - allocate new instance of model
         * toResultTableView uses toResultModel
         * while
         * toResultTableViewEdit uses toResultModelEdit
         */
        virtual toResultModel* allocModel(toEventQuery *query);

        QString Owner, Table;
        QList<QString> PriKeys;
        // the database's mark of a moment just before the rows in the grid were read; empty: none was given
        QString ReadMark;
        QPointer<toEventQuery> MarkOf;
        // the rows are read in the session the tab posts in, not in one of the grid's own
        bool InSession = false;
        // the cursor was sent back while the view handled a key or the mouse; the rest of that press is not handled
        bool SentBack = false, PressSentBack = false;
        /** Calls the view's own handling; where the cursor was sent back
         *  during it, the cursor's cell is marked alone. @return whether it was */
        bool markAfter(const std::function<void()> &handled);
};


#endif
