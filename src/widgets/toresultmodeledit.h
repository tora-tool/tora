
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

#ifndef TORESULTMODEL_EDIT_H
#define TORESULTMODEL_EDIT_H

#include "widgets/toresultmodel.h"

#include <QtCore/QObject>
#include <QtCore/QAbstractTableModel>
#include <QtCore/QModelIndex>
#include <QtCore/QList>
#include <QtCore/QMap>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("core/toeventquery.h")


class toEventQuery;

class toResultModelEdit : public toResultModel
{
        Q_OBJECT;
        friend class toResultTableViewEdit;
        friend class toResultTableData;
    public:
        enum ChangeKind
        {
            Add,
            Delete,
            Update
        };

        struct ChangeSet
        {
            ChangeKind         kind;         /* sql change mode */
            QString            columnName;   /* column name */
            int                column = 0;   /* the real column number
                                          * after adjusting for
                                          * numbercolumn */
            toQValue           newValue;     /* data after the change */
            toQueryAbstr::Row       row;          /* data before the change */
            QSet<int>          given;        /* a new row: the columns somebody
                                          * gave a value, NULL included */
            bool               duplicated = false; /* a new row copied from another */
        };

        toResultModelEdit(toEventQuery *query,
                          QList<QString> priKeys,
                          QObject *parent = 0,
                          bool read = false);

        ~toResultModelEdit();

        /**
         * Returns the item flags for the given index.
         */
        virtual Qt::ItemFlags flags(const QModelIndex &index) const;

        /**
         * Adds a row internally. Emits rowAdded on success.
         *
         * This isn't part of any parent api. Qt provides insertRow which
         * needs a row number and index. This is provided to simply append
         * a new row.
         *
         * @param ind index of a selected cell when this action was called
         * @param duplicate - should the value of current row be copied/duplicated
         * @return added row
         */
        int addRow(QModelIndex ind = QModelIndex(), bool duplicate = false);

        /**
         * Mark to delete a row internally. Emits rowDeleted on success.
         *
         * This is not an overridden method.
         * @return false when the row is not there or was deleted before
         */
        bool deleteRow(QModelIndex);

        /**
         * A model reads, and then it is ready: its columns are known and its
         * first rows are in. It stays ready; rows read again are another
         * model, and a reading that fails is never ready. While it reads, a
         * row has no shape: addRow, deleteRow and setData refuse, and there
         * is nothing of it to show or to post. What offers these to the user
         * goes by this.
         */
        enum State
        {
            Reading,
            Ready
        };
        State state() const
        {
            return HeadersRead && !First ? Ready : Reading;
        }

        /**
         * Whether a column is a copy of the key: the row is found again by
         * it, and it is never shown or changed.
         */
        bool keyColumn(int column) const
        {
            return column >= 1 && column <= PriKeys.size();
        }

        /**
         * The copies of the key of a row: what it is found by when the rows
         * are read again. Empty when it has none, which is a row added that
         * the rows were not read again for, or a table read without a key.
         */
        QList<toQValue> rowKey(int row) const;

        /**
         * The row with this key among the rows read; -1 when there is none,
         * or more than one.
         */
        int rowOfKey(const QList<toQValue> &key) const;

        /**
         * The table's own columns in their order, behind the row number and
         * the copies of the key. None while the model reads.
         */
        QList<int> ownColumns() const;

        /**
         * Clear the status of records.
         */
        void clearStatus();

        /**
         * True if data has been modified. (moved from toResultTableViewEdit)
         */
        bool changed(void);

        /** True if the row (of this model) was edited or added and not posted */
        bool rowChanged(int row) const;
        /** True if the row (of this model) was added and not posted */
        bool rowAdded(int row) const;
        /** The row that carries this number of the model's own (a row's
         * place changes, its number does not); -1 when there is none. */
        int rowOfNumber(int number) const;
        /** True while a row that was only added is taken out of the grid. */
        bool removing() const { return Removing; }

        /**
         * Sets the role data for the item at index to value. Returns true
         * if successful; otherwise returns false.
         *
         * The dataChanged() signal should be emitted if the data was
         * successfully set.
         *
         * The base class implementation returns false. This function and
         * data() must be reimplemented for editable models. Note that the
         * dataChanged() signal must be emitted explicitly when
         * reimplementing this function.
         *
         */
        virtual bool setData(const QModelIndex &,
                             const QVariant &,
                             int role = Qt::EditRole);

        /**
         * Handles the data supplied by a drag and drop operation that
         * ended with the given action. Returns true if the data and
         * action can be handled by the model; otherwise returns false.
         *
         * Although the specified row, column and parent indicate the
         * location of an item in the model where the operation ended, it
         * is the responsibility of the view to provide a suitable
         * location for where the data should be inserted.
         *
         * For instance, a drop action on an item in a QTreeView can
         * result in new items either being inserted as children of the
         * item specified by row, column, and parent, or as siblings of
         * the item.
         *
         * When row and column are -1 it means that it is up to the model
         * to decide where to place the data. This can occur in a tree
         * when data is dropped on a parent. Models will usually append
         * the data to the parent in this case.
         *
         * Returns true if the dropping was successful otherwise false.
         */
        virtual bool dropMimeData(const QMimeData *data,
                                  Qt::DropAction action,
                                  int row,
                                  int column,
                                  const QModelIndex &parent);

        /**
         * Returns the drop actions supported by this model.
         *
         * The default implementation returns Qt::CopyAction. Reimplement
         * this function if you wish to support additional actions. Note
         * that you must also reimplement the dropMimeData() function to
         * handle the additional operations.
         */
        virtual Qt::DropActions supportedDropActions() const;

        /**
         *  Get PriKeys
         */
        const QList<QString> &getPriKeys()
        {
            return PriKeys;
        }

        QList<struct ChangeSet>& changes();

        /** A posted change gave the row another key: the hidden copy of the
         * key, by which the row's next change or delete finds it, follows.
         * @param rowKey the row's number in its description (column 0)
         * @param keyColumn the hidden key column, from 1 */
        void keyPosted(int rowKey, int keyColumn, const toQValue &value);

        void revertChanges();

    protected:
        /**
         * Append change to Changes
         */
        void recordChange(const QModelIndex &,
                          const toQValue &,
                          const toQueryAbstr::Row &);

        /**
         * Append a new row to Changes
         */
        void recordAdd(const toQueryAbstr::Row &, bool duplicated);

        /**
         * Record a deletion in Changes
         */
        void recordDelete(const toQueryAbstr::Row &);

    signals:
        /**
         * Parameter is true after changes, false after save or load.
         */
        void changed(bool edit);

    private:
        const QList<QString> PriKeys;
        bool Removing = false;

        // keep a history of changes to commit.
        // this is a fifo -- don't sort or insert. just append.
        QList<struct ChangeSet> Changes;
};

#endif
