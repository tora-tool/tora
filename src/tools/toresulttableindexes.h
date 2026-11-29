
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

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
