// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toresultstore.h"
#include "widgets/toresultmodel.h"

#include <QtCore/QAbstractTableModel>

#include <memory>

/** Every row of a kept result, read from its store, for an export of all
 * rows: the grid's columns and headings, the values presented as the grid
 * presents them (toResultModel::present), the first column the row's
 * number as the grid shows it. Read only.
 *
 * A row that cannot be read or does not check makes the model failed for
 * good: every value after that is empty, failure() says why, and whoever
 * writes must look before taking what was written. verified() counts the
 * rows read and checked from the first one on, however often a value is
 * asked for, so the writer can tell that every row went through. */
class toResultStoreModel : public QAbstractTableModel
{
        Q_OBJECT
    public:
        /** @param store sealed, complete, without gaps (see usable())
         *  @param headers the grid's, column 0 the row number */
        toResultStoreModel(toResultStorePtr store, const toResultModel::HeaderList &headers, QObject *parent = nullptr);
        ~toResultStoreModel() override;

        /** Why the store cannot be exported from whole, or empty: not
         * sealed, failed, with gaps, more rows than a model counts, or
         * columns that are not the grid's. */
        static QString usable(const toResultStorePtr &store, int columns);

        int rowCount(const QModelIndex &parent = QModelIndex()) const override;
        int columnCount(const QModelIndex &parent = QModelIndex()) const override;
        QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
        QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

        const toResultModel::HeaderList &headers() const
        {
            return Headers;
        }
        QString failure() const
        {
            return Failure;
        }
        bool failed() const
        {
            return !Failure.isEmpty();
        }
        /** Rows read and checked, in order from the first. */
        qint64 verified() const
        {
            return Verified;
        }
        /** Every row was read and checked, and nothing failed. */
        bool whole() const
        {
            return !failed() && Verified == Rows;
        }

    private:
        bool load(int row) const;

        const toResultStorePtr Store;
        const toResultModel::HeaderList Headers;
        const int Rows;
        mutable std::unique_ptr<toResultStore::Reader> Reader;
        mutable int CachedRow = -1;
        mutable toQueryAbstr::Row Cached;
        mutable qint64 Verified = 0;
        mutable QString Failure;
};
