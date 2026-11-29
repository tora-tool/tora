// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toresult.h"

#include <QtWidgets/QWidget>

class toResultTableView;

/** The indexes of a table, as Toad's Schema Browser shows them: above, a
 * line for each column of each index (unique, logging, degree, column,
 * order, position, owner, type, status); below, everything the dictionary
 * says of the index the cursor is on, as parameter and value.
 */
class toResultTableIndexes : public QWidget, public toResult
{
        Q_OBJECT;
    public:
        explicit toResultTableIndexes(QWidget *parent);

        /** The first parameter is the owner of the table, the second its name; the statement is not used */
        void query(const QString &sql, toQueryParams const& params) override;
        void clearData() override;
        bool canHandle(const toConnection &connection) override;

    private:
        void showIndex();

        toResultTableView *m_indexes, *m_parameters;
        QString m_shown;   // owner.index the lower part shows
};
