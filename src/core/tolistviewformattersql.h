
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

#ifndef TOLISTVIEWFORMATTERSQL_H
#define TOLISTVIEWFORMATTERSQL_H

#include "core/tolistviewformatter.h"
#include "core/tora_export.h"
#include "core/tosqlliteral.h"

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariant>

#include <map>
#include <list>

typedef std::map<QString, int> SQLTypeMap;

class toConnectionTraits;

// The one writer of the values in INSERT statements that TOra makes of rows
// it read: "SQL" in Copy As and Export, and the rows of an extracted script.
namespace toSqlInsert
{
    // A value as the statement names it, by the type of its column: a LOB
    // read whole, bytes as bytes, a date by the session's format. What
    // cannot be written is NULL with a comment that says why, and `why` has
    // the reason then; else it is empty.
    TORA_EXPORT QString value(toSqlLiteral::Dialect dialect, const QString &datatype, const QVariant &value,
                              const toSqlLiteral::Formats &formats, QString &why);
    // The formats a session of the connection shows dates in, which read them back
    TORA_EXPORT toSqlLiteral::Formats formats(const toConnectionTraits &traits);
    // What a script of INSERTs begins with: SQL*Plus and Toad ask for a value
    // at every "&" in a text, and SQL*Plus ends a statement at a blank line,
    // inside a text too
    TORA_EXPORT QStringList before(toSqlLiteral::Dialect dialect);
}

class toListViewFormatterSQL : public toListViewFormatter
{

    public:
        toListViewFormatterSQL();
        virtual ~toListViewFormatterSQL();
        bool write(toExportSettings &settings, const QAbstractItemModel * model, toExportSink &sink) override;
};



#endif
