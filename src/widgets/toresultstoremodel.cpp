// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toresultstoremodel.h"

#include <climits>

namespace
{
    int rowsOf(const toResultStorePtr &store)
    {
        if (!store)
            return 0;
        const qint64 rows = store->rows();
        return rows < 0 || rows > INT_MAX ? 0 : int(rows);
    }
}

toResultStoreModel::toResultStoreModel(toResultStorePtr store, const toResultModel::HeaderList &headers, QObject *parent)
    : QAbstractTableModel(parent)
    , Store(std::move(store))
    , Headers(headers)
    , Rows(rowsOf(Store))
{
    if (!usable(Store, Headers.size() - 1).isEmpty())
        Failure = usable(Store, Headers.size() - 1);
}

toResultStoreModel::~toResultStoreModel() = default;

QString toResultStoreModel::usable(const toResultStorePtr &store, int columns)
{
    if (!store)
        return tr("The rows of this result are not kept");
    if (!store->failure().isEmpty())
        return tr("The kept rows of this result are not whole: %1").arg(store->failure());
    if (!store->sealed())
        return tr("The rows of this result are still being read");
    if (!store->gaps().isEmpty())
        return tr("Rows of this result were read and not kept");
    // a model counts its rows in an int
    if (store->rows() > INT_MAX)
        return tr("This result has %L1 rows, more than can be exported from a grid").arg(store->rows());
    if (store->columns() != columns)
        return tr("The kept rows of this result do not have the grid's columns");
    return QString();
}

int toResultStoreModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : Rows;
}

int toResultStoreModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(Headers.size());
}

bool toResultStoreModel::load(int row) const
{
    if (!Failure.isEmpty())
        return false;
    if (row == CachedRow)
        return true;
    if (!Reader)
        Reader = Store->reader();
    QVector<QVariant> values;
    QString problem;
    if (!Reader->read(row, values, &problem))
    {
        Failure = tr("Row %L1 of the kept rows could not be read: %2").arg(qint64(row) + 1).arg(problem);
        Cached.clear();
        CachedRow = -1;
        return false;
    }
    if (values.size() != Headers.size() - 1)
    {
        Failure = tr("Row %L1 of the kept rows has %2 values, not %3").arg(qint64(row) + 1).arg(values.size()).arg(Headers.size() - 1);
        Cached.clear();
        CachedRow = -1;
        return false;
    }
    Cached.clear();
    Cached.reserve(values.size() + 1);
    // the number the grid gives a row: its place among the rows read, from 1
    toRowDesc desc;
    desc.key = row + 1;
    desc.status = EXISTED;
    Cached.append(toQValue(desc));
    for (const QVariant &value : std::as_const(values))
        Cached.append(toQValue::fromVariant(value));
    CachedRow = row;
    if (row == Verified)
        ++Verified;
    return true;
}

QVariant toResultStoreModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= Rows || index.column() >= Headers.size())
        return QVariant();
    if (!load(index.row()))
        return QVariant();
    try
    {
        return toResultModel::present(Cached, index.column(), role, Headers);
    }
    catch (const QString &error)
    {
        Failure = tr("Row %L1 could not be presented: %2").arg(qint64(index.row()) + 1).arg(error);
    }
    catch (...)
    {
        Failure = tr("Row %L1 could not be presented").arg(qint64(index.row()) + 1);
    }
    return QVariant();
}

QVariant toResultStoreModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal)
    {
        if (section < 0 || section >= Headers.size())
            return QVariant();
        if (role == Qt::DisplayRole)
            return Headers.at(section).name;
        if (role == Qt::UserRole)
            return Headers.at(section).datatype;
        return QVariant();
    }
    if (role == Qt::DisplayRole)
        return section + 1;
    return QVariant();
}
