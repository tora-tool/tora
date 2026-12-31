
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

#ifndef __QPSQL_TRAITS__
#define __QPSQL_TRAITS__

#include "connection/toqsqlprovider.h"

class toQPSqlTraits: public toQSqlTraits
{
    public:
        /** Generate SQL statement for Schema switch
         * @param Schema/(Database) name
         * @return SQL statement
         */
        QString schemaSwitchSQL(QString const&) const override;
        QString schemaResetSQL(toConnection const&) const override;

        LockWait lockWait(toConnection const&, int seconds) const override;

        /** The name as a statement has to write it: in double quotes
         *  unless it is lower case, a plain identifier and not a reserved
         *  word (an unquoted name is folded to lower case) */
        QString quote(const QString &name) const override;

        /** The name without its double quotes, as the catalog stores it */
        QString unQuote(const QString &name) const override;

        /** A text as a literal: quotes doubled; with a backslash in it an
         *  E'' literal with the backslash doubled, which reads the same
         *  whatever standard_conforming_strings says */
        QString quoteVarchar(const QString &value) const override;

        QString quoteExact(const QString &name) const override;

        /** A word without quotes is the name with A to Z in lower case. */
        QString storedName(const QString &typed) const override;

        /** The columns of the table's primary key, as the catalog names
         *  them; none for a view or a table without one. What the Data
         *  tab finds rows by. */
        QList<QString> primaryKeys(toConnection &, toCache::ObjectRef const&) const override;

        /** The columns of that key which are not known to be read exactly:
         *  a float while the server rounds what it gives, and every type
         *  that is not on the list of those known to come back whole. */
        QMap<QString, QString> inexactKeys(toConnection &, toCache::ObjectRef const&) const override;

        /** A cancel request stops a running statement:
         *  toQPSqlConnectionSub::cancel */
        bool hasAsyncBreak() const override
        {
            return true;
        }
};

#endif
