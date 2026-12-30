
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

#include "widgets/toresultmodeledit.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toqvalue.h"
#include "core/toeventquery.h"
#include "core/toconnectiontraits.h"

#include <QtCore/QDebug>

toResultModelEdit::toResultModelEdit(toEventQuery *query,
                                     QList<QString> priKeys,
                                     QObject *parent,
                                     bool read)
    : toResultModel(query, parent, read)
    , PriKeys(priKeys)
{
#if QT_VERSION < 0x050000
    setSupportedDragActions(Qt::CopyAction | Qt::MoveAction);
#endif
}

toResultModelEdit::~toResultModelEdit()
{
}

int toResultModelEdit::addRow(QModelIndex ind, bool duplicate)
{
    int newRowPos;

    if (!mayChange())
        return -1;

    if (duplicate && (!ind.isValid() || ind.row() >= Rows.size()))
        return -1; // unable to duplicate a record if there are no records

    if (ind.isValid() && ind.row() < Rows.size())
        newRowPos = ind.row() + 1; // new row is inserted right after the current one
    else
        newRowPos = Rows.size(); // new row is appended at the end (row zero)

    toQueryAbstr::Row row;
    toRowDesc rowDesc;
    rowDesc.key = CurrRowKey++;
    rowDesc.status = ADDED;
    // A row the table holds under a key is copied by the database when the
    // copy is posted: the grid's copy is what shows until then. A new row
    // that is not posted yet is copied as it stands: with what was typed
    // into it and, when it is a copy itself, with the row it was copied from.
    int stored = -1;
    QSet<int> typed;

    if (duplicate)
    {
        // Cell by cell, the source read and not written: a LOB's value goes
        // with the one cell that holds it, so the copy gets what the LOB
        // holds, as a text or as bytes. A copy that would not be the row is
        // not made.
        const toQueryAbstr::Row &source = std::as_const(Rows).at(ind.row());
        const toRowDesc from = source.at(0).getRowDesc();
        if (from.status == ADDED)
        {
            duplicate = false;
            for (const ChangeSet &change : std::as_const(Changes))
                if (change.kind == Add && change.row.at(0).getRowDesc().key == from.key)
                {
                    typed = change.given;
                    duplicate = change.duplicated;
                    stored = change.source;
                }
        }
        else if (!rowKey(ind.row()).isEmpty())
            stored = from.key;
        row.append(toQValue(rowDesc));
        for (int i = 1; i < source.size(); ++i)
        {
            const toQValue &cell = source.at(i);
            if (i <= PriKeys.size())
                // a new row has no key of its own: the source's stays with the source
                row.append(toQValue());
            else if (!cell.isComplexType())
                row.append(cell);
            else
            {
                const toQValue::complexType *held = cell.toQVariant().value<toQValue::complexType*>();
                QByteArray bytes;
                QString problem;
                // bytes go into the new row as a literal, which holds 2,000 of them
                if (!held || !held->readWhole(bytes, problem, held->isBinary() ? 2000 : -1))
                {
                    // (the database copies it: the grid shows it once the row is posted)
                    if (stored >= 0)
                    {
                        row.append(toQValue());
                        continue;
                    }
                    Utils::toStatusMessage(tr("The row was not duplicated: its value in column %1 cannot be copied (%2).")
                                           .arg(headerData(i, Qt::Horizontal, Qt::DisplayRole).toString(),
                                                held ? problem : tr("no value")));
                    return -1;
                }
                row.append(held->isBinary() ? toQValue::createBinary(bytes) : toQValue(QString::fromUtf8(bytes)));
            }
        }
    }
    else
    {
        // Create a new empty row
        row.append(toQValue(rowDesc));

        // null out the rest of the row
        int cols = Headers.size();
        for (int j = 1; j < cols; j++)
            row.append(toQValue());
    }

    beginInsertRows(QModelIndex(), newRowPos, newRowPos);
    Rows.insert(newRowPos, row);
    endInsertRows();
    unsorted();
    recordAdd(row, duplicate, stored, typed);
    return newRowPos;
} // addRow


bool toResultModelEdit::deleteRow(QModelIndex index)
{
    if (!mayChange() || !index.isValid() || index.row() >= Rows.size())
        return false;

    // (asked before the copy: a long value has one holder, which stays with the grid's row)
    const QSet<int> opaque = opaqueOf(Rows.at(index.row()));
    toQueryAbstr::Row deleted = Rows[index.row()];
    toRowDesc rowDesc = deleted[0].getRowDesc();

    if (rowDesc.status == REMOVED)
    {
        //Make sure removed row can't be removed twice
        return false;
    }
    else if (rowDesc.status == ADDED)
    {
        // A row the database has not seen: what waited for it is dropped
        // first, and nothing is to be deleted there. Taking the row away
        // moves the cursor, which is no reason to post anything.
        for (int i = Changes.size() - 1; i >= 0; --i)
            if (!Changes.at(i).row.isEmpty() && Changes.at(i).row.at(0).getRowDesc().key == rowDesc.key)
                Changes.removeAt(i);
        Removing = true;
        beginRemoveRows(QModelIndex(), index.row(), index.row());
        Rows.takeAt(index.row());
        endRemoveRows();
        Removing = false;
        emit changed(changed());
        return true;
    }
    else  //Existed and Modified
    {
        rowDesc.status = REMOVED;
        Rows[index.row()][0] = toQValue(rowDesc);
    }
    recordDelete(deleted, opaque);
    return true;
}

bool toResultModelEdit::untouched(const ChangeSet &change)
{
    return change.kind == Add && !change.duplicated && change.given.isEmpty();
}

bool toResultModelEdit::rowUntouched(int row) const
{
    if (!rowAdded(row))
        return false;
    const int number = Rows.at(row).at(0).getRowDesc().key;
    return std::any_of(Changes.constBegin(), Changes.constEnd(), [number](const ChangeSet &change)
    {
        return untouched(change) && change.row.at(0).getRowDesc().key == number;
    });
}

void toResultModelEdit::dropPosted()
{
    Changes.removeIf([](const ChangeSet &change) { return !untouched(change); });
    emit changed(changed());
}

void toResultModelEdit::clearStatus()
{
    // (a new row whose change still waits stays new)
    QSet<int> waiting;
    for (const ChangeSet &change : std::as_const(Changes))
        if (change.kind == Add)
            waiting << change.row.at(0).getRowDesc().key;
    // Go through all records and set their status to be existed
    for (int row = 0; row < Rows.size();)
    {
        toRowDesc rowDesc = Rows[row].at(0).getRowDesc();
        if (waiting.contains(rowDesc.key))
        {
            ++row;
            continue;
        }
        if (rowDesc.status == REMOVED)
        {
            beginRemoveRows(QModelIndex(), row, row);
            Rows.removeAt(row);
            endRemoveRows();
            continue;
        }
        if (rowDesc.status == ADDED)
            for (int key = 1; key <= PriKeys.size() && key < Rows[row].size(); ++key)
                Rows[row][key] = toQValue();
        if (rowDesc.status != EXISTED)
        {
            rowDesc.status = EXISTED;
            Rows[row][0] = toQValue(rowDesc);
        }
        ++row;
    }
    if (!Rows.isEmpty())
        emit headerDataChanged(Qt::Vertical, 0, Rows.size() - 1);
}

QList<int> toResultModelEdit::ownColumns() const
{
    QList<int> columns;
    if (state() == Ready)
        for (int column = 1 + PriKeys.size(); column < Headers.size(); ++column)
            columns << column;
    return columns;
}

QList<toQValue> toResultModelEdit::rowKey(int row) const
{
    QList<toQValue> key;
    if (state() != Ready || row < 0 || row >= Rows.size())
        return key;
    const toQueryAbstr::Row &held = Rows.at(row);
    for (int i = 1; i <= PriKeys.size() && i < held.size(); ++i)
    {
        if (held.at(i).isNull())
            return QList<toQValue>();
        key << held.at(i);
    }
    return key;
}

int toResultModelEdit::rowOfKey(const QList<toQValue> &key) const
{
    if (key.isEmpty() || state() != Ready)
        return -1;
    int found = -1;
    for (int row = 0; row < Rows.size(); ++row)
        if (rowKey(row) == key)
        {
            if (found >= 0)
                return -1;
            found = row;
        }
    return found;
}

bool toResultModelEdit::changed(void)
{
    // (a new row nobody typed into is nothing to post, commit or ask about)
    return std::any_of(Changes.constBegin(), Changes.constEnd(), [](const ChangeSet &change) { return !untouched(change); });
}

bool toResultModelEdit::setData(const QModelIndex &index,
                                const QVariant &_value,
                                int role)
{
    if (role != Qt::EditRole)
        return false;

    if (index.column() == 0)
        return false;           // can't change number column

    if (!mayChange() || !index.isValid() || index.row() >= Rows.size() || index.column() >= Headers.size())
        return false;
    if (keyColumn(index.column()))
        return false;           // the copy of the key says which row this is

    toQueryAbstr::Row &row = Rows[index.row()];
    if (index.column() >= row.size())
        return false;
    toQValue newValue = toQValue::fromVariant(_value);
    // Bytes are never given a text: what a line or a memo holds of them is
    // another value. NULL and other bytes are taken.
    if (index.column() < row.size() && row[index.column()].isBinary() && !newValue.isNull() && !newValue.isBinary())
        return false;
    toRowDesc rowDesc = Rows.at(index.row())[0].getRowDesc();
    if (rowDesc.status != ADDED)
    {
        // An equal value in another spelling (020 for 20) is the value that
        // was read: the row is compared by it before it is changed.
        toQValue read = row[index.column()];
        for (const ChangeSet &known : std::as_const(Changes))
            if (known.kind == Update && known.column == index.column() && known.row.at(0).getRowDesc().key == rowDesc.key)
                read = known.row.at(index.column());
        if (newValue == read)
            newValue = read;
    }
    if (rowDesc.status == EXISTED && !(row[index.column()] == newValue))
    {
        // leave row that's added as in status added
        rowDesc.status = MODIFIED;
        Rows[index.row()][0] = toQValue(rowDesc);
    }

    {
        // If no prikey is used, data is recorded in change list
        // (asked before the copy: a long value has one holder, which stays with the grid's row)
        const QSet<int> opaque = opaqueOf(row);
        toQueryAbstr::Row oldRow = row;           // keep old version
        row[index.column()] = newValue;
        unsorted();
        // for writing to the database
        recordChange(index, newValue, oldRow, opaque);

        if (!row[index.column()].updateNewValue(newValue))
            return false;
        qDebug() << "Value is changed from " << (QString)row[index.column()] << " to " << (QString)newValue << "At " << index;
    }

    // for the view
    emit dataChanged(index, index);

    return true;
}

Qt::ItemFlags toResultModelEdit::flags(const QModelIndex &index) const
{
    Qt::ItemFlags defaultFlags = QAbstractTableModel::flags(index);
    Qt::ItemFlags fl = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;

    if (index.column() == 0)
        return fl;              // row number column

    if (!index.isValid() || index.row() >= Rows.size())
    {
        return defaultFlags;
    }

    toQueryAbstr::Row const& row = Rows.at(index.row());
    if (index.column() >= row.size())
        return defaultFlags;

    toQValue const &data = row.at(index.column());
    // (bytes are shown as hexadecimal digits, which is not what would be typed)
    if (keyColumn(index.column()) || data.isComplexType() || data.isBinary())
    {
        return ( defaultFlags | fl ) & ~Qt::ItemIsEditable;
    }

    fl |= defaultFlags | Qt::ItemIsEditable;

    //Check the status of current record
    toRowDesc rowDesc = row.at(0).getRowDesc();
    if (rowDesc.status == REMOVED)
        fl &= ~Qt::ItemIsEditable;
    return fl;
}

QList<struct toResultModelEdit::ChangeSet>& toResultModelEdit::changes()
{
    return Changes;
}

void toResultModelEdit::revertChanges()
{
    bool c = changed();
    Changes.clear();
    emit changed(changed());
}

QSet<int> toResultModelEdit::opaqueOf(const toQueryAbstr::Row &row)
{
    QSet<int> opaque;
    for (int column = 1; column < row.size(); ++column)
        if (row.at(column).isComplexType())
            opaque << column;
    return opaque;
}

void toResultModelEdit::recordChange(const QModelIndex &index,
                                     const toQValue &newValue,
                                     const toQueryAbstr::Row &row,
                                     const QSet<int> &opaque)
{
    // first, if it was an added row, find and update the ChangeSet so
    // they all get inserted as one.
    toQValue rowDesc = row[0];
    for (int changeIndex = 0; changeIndex < Changes.size(); changeIndex++)
    {
        if (Changes[changeIndex].kind == Add && Changes[changeIndex].row[0].getRowDesc().key == rowDesc.getRowDesc().key)
        {
            Changes[changeIndex].row[index.column()] = newValue;
            Changes[changeIndex].given.insert(index.column());
            emit changed(changed());
            return;
        }
    }

    // A cell changed again before its change was posted is one change, from
    // the value read to the last one typed: a value the database refused is
    // not sent again ahead of its correction.
    for (int changeIndex = 0; changeIndex < Changes.size(); changeIndex++)
    {
        ChangeSet &known = Changes[changeIndex];
        if (known.kind != Update || known.column != index.column() || known.row[0].getRowDesc().key != rowDesc.getRowDesc().key)
            continue;
        if (newValue == known.row[index.column()])
            Changes.removeAt(changeIndex);   // back at what was read: nothing to post
        else
            known.newValue = newValue;
        emit changed(changed());
        return;
    }

    // don't record if not changed
    if (newValue == row[index.column()])
        return;


    struct ChangeSet change;

    change.columnName = headerData(index.column(),
                                   Qt::Horizontal,
                                   Qt::DisplayRole).toString();
    change.newValue = newValue;
    change.row      = row;
    change.opaque   = opaque;
    change.column   = index.column();
    change.kind     = Update;
    // The row as it was read: a cell whose change still waits holds what was
    // typed, and goes back to what it held. (A cell typed back to that has
    // no change any more, and holds it already.)
    for (const ChangeSet &known : std::as_const(Changes))
        if (known.kind == Update && known.row.at(0).getRowDesc().key == rowDesc.getRowDesc().key && known.column < change.row.size())
        {
            change.row[known.column] = known.row.at(known.column);
            change.opaque.unite(known.opaque);
        }

    Changes.append(change);
    emit changed(changed());
}


void toResultModelEdit::rowReadBack(int number, toQueryAbstr::Row &values)
{
    const int at = rowOfNumber(number);
    if (at < 0 || values.size() != Rows.at(at).size())
        return;
    toQueryAbstr::Row &row = Rows[at];
    // (moved: a long value has one holder)
    for (int column = 1; column < row.size(); ++column)
        row[column] = std::move(values[column]);
    emit dataChanged(index(at, 0), index(at, row.size() - 1));
}

void toResultModelEdit::keyUnknown(int number)
{
    const int at = rowOfNumber(number);
    if (at < 0)
        return;
    for (int key = 1; key <= PriKeys.size() && key < Rows[at].size(); ++key)
        Rows[at][key] = toQValue();
}

int toResultModelEdit::rowOfNumber(int number) const
{
    for (int row = 0; row < Rows.size(); ++row)
        if (!Rows.at(row).isEmpty() && Rows.at(row).at(0).getRowDesc().key == number)
            return row;
    return -1;
}

bool toResultModelEdit::rowChanged(int row) const
{
    if (row < 0 || row >= Rows.size() || Rows.at(row).isEmpty())
        return false;
    const toRowStatus status = Rows.at(row).at(0).getRowDesc().status;
    return status == ADDED || status == MODIFIED;
}

bool toResultModelEdit::rowAdded(int row) const
{
    if (row < 0 || row >= Rows.size() || Rows.at(row).isEmpty())
        return false;
    return Rows.at(row).at(0).getRowDesc().status == ADDED;
}

void toResultModelEdit::recordAdd(const toQueryAbstr::Row &row, bool duplicated, int source, const QSet<int> &given)
{
    struct ChangeSet change;

    change.row      = row;
    change.kind     = Add;
    change.duplicated = duplicated;
    change.source   = source;
    change.given    = given;

    Changes.append(change);
    emit changed(changed());
}

void toResultModelEdit::recordDelete(const toQueryAbstr::Row &row, const QSet<int> &opaque)
{
    // Loop through all previously recorded changes. If there is an insert (add)
    // statement for the row being deleted - remove it (as there is no point of
    // trying to insert a possibly bad row and throw exceptions then that row
    // must be deleted).
    QMutableListIterator<struct ChangeSet> j(Changes);
    struct ChangeSet cs;
    bool insertFound = false;
    while (j.hasNext() && !insertFound)
    {
        cs = j.next();
        if ((cs.row[0].getRowDesc().key == row[0].getRowDesc().key) &&
                (cs.kind == Add))
        {
            j.remove();
            insertFound = true;
        }
    }

    if (!insertFound)
    {
        struct ChangeSet change;

        change.row      = row;
        change.opaque   = opaque;
        change.kind     = Delete;

        Changes.append(change);
    }
    emit changed(changed());
}
