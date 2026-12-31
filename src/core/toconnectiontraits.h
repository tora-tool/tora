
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

#include "core/tocache.h"

#include <QtCore/QString>
#include <QtCore/QList>
#include <QtCore/QMap>

class toConnection;

/**
 * This class provides various Database specific logic.
 * Each DB connection provider should subclass this.
 */
class toConnectionTraits
{
    public:
        /** Return a string representation of the object(table) name
        * @param name The name to be quoted.
        * @return String addressing table.
        */
        virtual QString quote(const QString &name) const = 0;

        /** A name that is known to be the stored one (a column as a result
         * names it, a key column of the catalog), written so that a
         * statement means that column and no other: always between the
         * database's quote characters. quote() decides by the look of a
         * name whether it needs them, which a word the language has a
         * meaning for (USER, CURRENT_DATE) and a name that begins and ends
         * with the quote character itself do not show.
         * The default serves a provider that has no rule of its own.
         */
        virtual QString quoteExact(const QString &name) const
        {
            return quote(name);
        }

        /** Perform the opposite of @ref quote.
        * @param name The name to be un-quoted.
        * @return String addressing table.
        */
        virtual QString unQuote(const QString &name) const = 0;

        /** The stored name a word typed in a statement stands for: the
         * quote characters around it taken off, a word without them
         * folded as the database folds it. The way in for a name from an
         * editor, as quoteExact() is the way out for a stored one.
         * The default serves a database that folds nothing.
         */
        virtual QString storedName(const QString &typed) const
        {
            return unQuote(typed);
        }

        /** Perform the opposite of @ref quote.
        * @param name The name to be un-quoted.
        * @return String addressing table.
        */
        virtual QString quoteVarchar(const QString &value) const
        {
            // a quote in the text doubled, as every SQL database reads it:
            // O'Brien ended the literal (the provider for ODBC uses this)
            QString text(value);
            text.replace(QChar('\''), QLatin1String("\'\'"));
            return QChar('\'') + text + ('\'');
        };

        virtual QString formatDate(const QVariant &value) const
        {
        	return QString("'%1'").arg(value.toString());
        }

        /** The formats this database's sessions show a date, a timestamp and
         * a timestamp with a time zone in, when a literal has to name them
         * to be read back (Oracle). Empty: the text is the literal. */
        enum SessionFormat { DateFormat, TimestampFormat, TimestampTzFormat };
        virtual QString sessionFormat(SessionFormat) const
        {
            return QString();
        }

        /** Generate SQL statement for Schema switch
         * @param Schema/(Database) name
         * @return SQL statement
         */
        virtual QString schemaSwitchSQL(QString const&) const = 0;

        /** A row's mark of its last committed change, as an expression of
         * the table: a number that is not below the moment of that change
         * (Oracle: ORA_ROWSCN, one for the rows of a block). Empty: there
         * is none here. */
        virtual QString rowMark() const
        {
            return QString();
        }

        /** A statement that gives such a mark of a moment that is over: of
         * what is read after it, nothing is older than this. Empty with
         * rowMark(). */
        virtual QString markNow() const
        {
            return QString();
        }

        /** The statement that puts a session back on the schema it had
         * after its login, whatever schemaSwitchSQL() has set since. A
         * session lent with a schema keeps that schema when it is given
         * back; the next borrower that names none runs this first. Empty:
         * there is no such statement here, and a session whose schema was
         * switched is closed when it is given back.
         * @param the connection (its login, its database) */
        virtual QString schemaResetSQL(class toConnection const&) const
        {
            return QString();
        }

        /** How a read that locks its rows (FOR UPDATE) is told to wait no
         * longer than some seconds for a row another session holds: the
         * words behind its FOR UPDATE, or a statement for the session
         * before the read and one after it, which puts back what the first
         * one set. All empty: the database has no such limit here. */
        struct LockWait
        {
            QString before;
            QString clause;
            QString after;
        };
        virtual LockWait lockWait(class toConnection const&, int /*seconds*/) const
        {
            return LockWait();
        }

        /** Check if connection provider supports table level comments.
         *  @return bool return true if database supports table level comments
         *  See toSQL: toResultCols:TableComment
         */
        virtual bool hasTableComments() const = 0;

        /** Check if connection provider supports asynchronous query break.
         *  @return bool return true if db query can be canceled from bg thread
         */
        virtual bool hasAsyncBreak() const = 0;

        /**
         * Return list of primary key columns for a table
         * By default return an empty list => table can not be modified using toResultTableViewEdit
         */
        virtual QList<QString> primaryKeys(toConnection &, toCache::ObjectRef const&) const
        {
            return QList<QString>();
        };

        /**
         * Columns of the table's primary key (in lower case) whose values, as a query gives
         * them, are not known to tell one row from every other, each with the reason: a FLOAT
         * of which the server gives six digits, a time that two moments read alike, a type
         * that is not on the provider's list of those read exactly.
         * Empty: every column of the key is read exactly. (Oracle: a row is known by its ROWID.)
         */
        virtual QMap<QString, QString> inexactKeys(toConnection &, toCache::ObjectRef const&) const
        {
            return QMap<QString, QString>();
        }

        virtual ~toConnectionTraits() {};
};
