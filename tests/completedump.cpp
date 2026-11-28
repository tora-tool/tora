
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

// Reads cases of code completion from standard input and prints what
// toSqlComplete offers for each. The input starts with the description of a
// database:
//
//   schema SCOTT: EMP(EMPNO,ENAME) DEPT(DEPTNO,"Mixed Case")
//   current SCOTT
//
// (and lines "foreign SCOTT.EMP(DEPTNO) SCOTT.DEPT(DEPTNO)" for foreign keys)
// and goes on with cases separated by lines "====". A case is SQL with "|"
// where the cursor is; a first line "names upper" or "names lower" sets the
// option for the case of names.
#include "binaryio.h"
#include "parsing/tosqlcomplete.h"

#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>

#include <iostream>

namespace
{

class Described : public toCompletionSchema
{
    public:
        bool hasSchema(const QString &schema) const override
        {
            return tables.contains(schema);
        }
        QStringList objects(const QString &schema) const override
        {
            return tables.value(schema).keys();
        }
        QStringList columns(const QString &schema, const QString &object) const override
        {
            return tables.value(schema).value(object);
        }
        QList<ForeignKey> foreignKeys(const QString &schema, const QString &table) const override
        {
            return keys.value(schema + "." + table);
        }
        QMap<QString, QMap<QString, QStringList> > tables;
        QMap<QString, QList<ForeignKey> > keys;
};

}

int main()
{
    useBinaryStandardStreams();
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    QStringList lines = QString::fromUtf8(input.readAll()).replace("\r\n", "\n").split('\n');

    Described schema;
    toCompletionOptions options;
    while (!lines.isEmpty() && (lines.first().startsWith("schema ") || lines.first().startsWith("current ")
                                || lines.first().startsWith("foreign ")))
    {
        const QString line = lines.takeFirst();
        if (line.startsWith("foreign "))
        {
            // foreign SCOTT.EMP(DEPTNO) SCOTT.DEPT(DEPTNO)
            const QRegularExpressionMatch match = QRegularExpression("^foreign (\\w+)\\.(\\w+)\\(([^)]*)\\) (\\w+)\\.(\\w+)\\(([^)]*)\\)").match(line);
            toCompletionSchema::ForeignKey key;
            key.columns = match.captured(3).split(',');
            key.schema = match.captured(4);
            key.table = match.captured(5);
            key.referenced = match.captured(6).split(',');
            schema.keys[match.captured(1) + "." + match.captured(2)] << key;
            continue;
        }
        if (line.startsWith("current "))
        {
            options.currentSchema = line.mid(8).trimmed();
            continue;
        }
        const QString name = line.section(':', 0, 0).mid(7).trimmed();
        QRegularExpressionMatchIterator table = QRegularExpression("(\"[^\"]+\"|[A-Z0-9_$#]+)\\(([^)]*)\\)").globalMatch(line.section(':', 1));
        schema.tables[name]; // a schema may be empty
        while (table.hasNext())
        {
            const QRegularExpressionMatch match = table.next();
            QStringList columns;
            for (const QString &column : match.captured(2).split(',', Qt::SkipEmptyParts))
                columns << column.trimmed().remove('"');
            schema.tables[name][match.captured(1).remove('"')] = columns;
        }
    }

    const QStringList cases = lines.join('\n').split(QRegularExpression("^====\\n", QRegularExpression::MultilineOption));
    for (QString sql : cases)
    {
        sql = sql.trimmed();
        if (sql.isEmpty())
            continue;
        toCompletionOptions caseOptions = options;
        if (sql.startsWith("names upper\n"))
            caseOptions.identifierCase = toSqlFormatOptions::Upper;
        else if (sql.startsWith("names lower\n"))
            caseOptions.identifierCase = toSqlFormatOptions::Lower;
        if (sql.startsWith("names "))
            sql = sql.section('\n', 1);
        std::cout << sql.toStdString() << "\n";
        const int cursor = int(sql.indexOf('|'));
        if (cursor < 0)
        {
            std::cout << "  NO CURSOR\n";
            continue;
        }
        sql.remove(cursor, 1);
        const toCompletion result = toSqlComplete(sql, cursor, schema, caseOptions);
        static const char *const kinds[] = { "nothing", "columns", "objects", "names", "conditions" };
        std::cout << "  " << kinds[result.kind];
        if (result.kind != toCompletion::None)
            std::cout << " for '" << sql.mid(result.replaceFrom, result.replaceTo - result.replaceFrom).toStdString() << "':";
        for (const QString &item : result.items)
            std::cout << (result.kind == toCompletion::Conditions ? "\n    " : " ") << item.toStdString();
        std::cout << "\n";
    }
    return 0;
}
