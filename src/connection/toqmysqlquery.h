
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

#pragma once

#include "core/toquery.h"
#include "connection/toqsqlquery.h"

#include <QtSql/QSqlRecord>
#include <QtSql/QSqlError>
#include <QtCore/QList>
#include <QtCore/QStringList>

class QSqlQuery;
class toQMySqlConnectionSub;

class mysqlQuery : public qsqlQuery
{
    public:
        mysqlQuery(toQueryAbstr *query, toQMySqlConnectionSub *conn);

        virtual ~mysqlQuery();

        void execute(void) override;

        void execute(QString const&) override;

        void cancel(void) override;

        toQValue readValue(void) override;

        bool eof(void) override;

        unsigned long rowsProcessed(void) override;

        unsigned columns(void) override;

        toQColumnDescriptionList describe(void) override;

        /** The warnings the server counted, as it sends the count with its
         *  answer. Their texts are not asked for: a statement that reads
         *  them changes what ROW_COUNT() gives the user next. */
        toQueryRemarks remarks() override;
    protected:
        toQColumnDescriptionList describe(QSqlRecord record);
        QString stripBinds(const QString &in);
        void bindParam(QSqlQuery *q, toQueryParams const &params);
        QStringList queryParam(const QString &in, toQueryParams &params);

        QSqlQuery *Query;
        QSqlRecord Record;
        QStringList BindParams;
        QStringList ExtraQuery;                            // see toAnalyze
        toQMySqlConnectionSub *Connection;
        toQColumnDescriptionList ColumnDescriptions;
        unsigned CurrentColumn;
        bool EOQ;
        // the error that ended the rows, said when the next row is asked for
        QString Failed;
        // the error of a statement whose answer did not arrive whole
        QSqlError Lost;
        QString said(const class QSqlError &error);
        // the server's number of the error said() put into words last
        QString Code;
        // the error as it is thrown: with what its number says
        toConnection::exception refusal(const QString &message) const;

        void checkQuery(void);

        toQueryRemarks Remarked;
        // what the statement's error did to the transaction
        toConnection::exception::Transaction Ended = toConnection::exception::NotSaid;
        int AtStart = 0;    // the warnings counted when the statement was answered
        // a result read row by row has its last count with its last row
        void rowsEnded();

        QSqlQuery *createQuery(const QString &query) override;
        // bound: the query's own binds apply. A statement given as text
        // (schema switch, reset, init strings) has none of them.
        QSqlQuery *createQuery(const QString &query, bool bound);
        // whether the server finds one statement in the text; if not, its error is asked's, or why it could not be asked
        bool isOne(QSqlQuery *asked, const QString &sql, QString &unsure);
};
