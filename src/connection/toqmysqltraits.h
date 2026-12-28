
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

#include "core/toconnectiontraits.h"
#include "core/toconnection.h"

class toQMySqlTraits: public toConnectionTraits
{
    public:
        /** Return a string representation to address an object.
        * @param name The name to be quoted.
        * @param quoteLowercase Enclose in quotes when identifier has lowercase letters
        * @return String addressing table.
        */
        QString quote(const QString &name) const override;

        /** Perform the opposite of @ref quote.
        * @param name The name to be un-quoted.
        * @return String addressing table.
        */
        QString unQuote(const QString &name) const override;

        /** Generate SQL statement for Schema switch
         * @param Schema/(Database) name
         * @return SQL statement
         */
        QString schemaSwitchSQL(QString const&) const override;
        QString schemaResetSQL(toConnection const&) const override;

        /** Check if connection provider supports table level comments.
         *  @return bool return true if database supports table level comments
         *  See toSql: toResultCols:TableComment
         */
        bool hasTableComments() const override
        {
            return false;
        }

        /** KILL QUERY from another session: toQMySqlConnectionSub::cancel */
        bool hasAsyncBreak() const override
        {
            return true;
        }

        QString quoteVarchar(const QString &name) const override
        {
        	return quoteVarcharStatic(name);
        }

        static QString quoteVarcharStatic(const QString &name)
        {
        	QString retval;
        	retval.append('\'');
        	for (int j = 0; j < name.length(); j++)
        	{
        		QChar d = name.at(j);
        		// by its code: toLatin1() is 0 for every character beyond
        		// Latin-1, which wrote each of them as a NUL
        		switch (d.unicode())
        		{
        		case 0:
        			retval += QString::fromLatin1("\\0");
        			break;
        		case '\n':
        			retval += QString::fromLatin1("\\n");
        			break;
        		case '\t':
        			retval += QString::fromLatin1("\\t");
        			break;
        		case '\r':
        			retval += QString::fromLatin1("\\r");
        			break;
        		case '\'':
        			// doubled: right with NO_BACKSLASH_ESCAPES too, where
        			// a backslash before it would end the text
        			retval += QString::fromLatin1("\'\'");
        			break;
        		case '\"':
        			retval += QString::fromLatin1("\\\"");
        			break;
        		case '\\':
        			retval += QString::fromLatin1("\\\\");
        			break;
        		default:
        			retval += d;
        		}
        	}
        	retval.append('\'');
        	return retval;
        }

        QList<QString> primaryKeys(toConnection &, toCache::ObjectRef const&) const override;

        QMap<QString, QString> inexactKeys(toConnection &, toCache::ObjectRef const&) const override;

        /** One number: over 1 where the session's time zone does not keep one distance from
         *  UTC (summer time, or a zone that was moved), so that a TIMESTAMP reads the same for
         *  two moments when the clocks are set back. */
        static QString zoneMovesSql();
};
