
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
            toQueryAbstr::Row       row;          /* the row as it was read, before
                                          * any change that still waits */
            QSet<int>          opaque;       /* the columns that held a long
                                          * value then: it is with the grid's
                                          * row, and never compared */
            QSet<int>          given;        /* a new row: the columns somebody
                                          * gave a value, NULL included */
            bool               duplicated = false; /* a new row copied from another */
            int                source = -1;  /* a copied row: the number of the
                                          * row it was copied from, when the
                                          * table holds that row under a key */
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
         * The Data tab's Read Only: with it the rows are for looking only.
         * Said here once, so that every way to a row meets it.
         */
        void setLookOnly(bool on)
        {
            LookOnly = on;
        }

        /** Whether addRow, deleteRow and setData do anything now. */
        bool mayChange() const
        {
            return state() == Ready && !LookOnly;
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
        /** True if the row (of this model) is a new one nobody gave a value */
        bool rowUntouched(int row) const;
        /** A change that is a new row nobody gave a value: it is never sent */
        static bool untouched(const ChangeSet &change);
        /** A Post is in: what it sent is no change any more. A new row nobody
         * gave a value stays, as new as it was. */
        void dropPosted();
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
         *  Get PriKeys
         */
        const QList<QString> &getPriKeys()
        {
            return PriKeys;
        }

        QList<struct ChangeSet>& changes();

        /** A posted row as the table holds it now, read back by its key: its
         * cells and the hidden copy of its key take what was read. The row
         * stays where it stands.
         * @param number the row's number in its description (column 0)
         * @param values the row as a reading gives it; place 0 is not used */
        void rowReadBack(int number, toQueryAbstr::Row &values);

        /** A posted row that was not found again by its key: it has none
         * until the rows are read again, and takes no change until then. */
        void keyUnknown(int number);

        void revertChanges();

    protected:
        /**
         * Append change to Changes
         */
        void recordChange(const QModelIndex &,
                          const toQValue &,
                          const toQueryAbstr::Row &,
                          const QSet<int> &opaque);

        /**
         * Append a new row to Changes
         */
        void recordAdd(const toQueryAbstr::Row &, bool duplicated, int source = -1, const QSet<int> &given = QSet<int>());

        /**
         * Record a deletion in Changes
         */
        void recordDelete(const toQueryAbstr::Row &, const QSet<int> &opaque);

        /** The columns of a row that hold a long value (a LOB, a collection) */
        static QSet<int> opaqueOf(const toQueryAbstr::Row &row);

    signals:
        /**
         * Parameter is true after changes, false after save or load.
         */
        void changed(bool edit);

    private:
        const QList<QString> PriKeys;
        // the Data tab is switched to Read Only
        bool LookOnly = false;
        bool Removing = false;

        // keep a history of changes to commit.
        // this is a fifo -- don't sort or insert. just append.
        QList<struct ChangeSet> Changes;
};

#endif
