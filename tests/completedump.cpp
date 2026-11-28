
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
// (and lines "foreign SCOTT.EMP(DEPTNO) SCOTT.DEPT(DEPTNO)" for foreign keys,
// "routine SCOTT.PKG.NAME(P1 IN NUMBER, P2 OUT DATE DEFAULT) RETURN NUMBER" for
// procedures and functions, with nothing between the dots for one that is not
// in a package, "unique SCOTT.EMP(EMPNO)" for a primary key or unique index,
// "common SCOTT: VERSION" for columns that most tables of a schema have,
// "types SCOTT.EMP: NUMBER(4);VARCHAR2(10)" for the types of columns,
// "primary SCOTT.EMP(EMPNO)" for a primary key, "kind SCOTT.V_EMP VIEW" for
// what is not a table)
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
        QList<Routine> routines(const QString &schema, const QString &package, const QString &name) const override
        {
            QList<Routine> found;
            for (const Routine &routine : all.value(schema + "." + package))
                if (name.isEmpty() || routine.name == name)
                    found << routine;
            return found;
        }
        QList<QStringList> uniqueKeys(const QString &schema, const QString &table) const override
        {
            return unique.value(schema + "." + table);
        }
        QStringList commonColumns(const QString &schema, const QString &) const override
        {
            return common.value(schema);
        }
        QStringList columnTypes(const QString &schema, const QString &object) const override
        {
            return types.value(schema + "." + object);
        }
        QStringList primaryKey(const QString &schema, const QString &table) const override
        {
            return primary.value(schema + "." + table);
        }
        QString objectType(const QString &schema, const QString &object) const override
        {
            return kinds.value(schema + "." + object, tables.value(schema).contains(object) ? "TABLE" : QString());
        }
        QMap<QString, QStringList> types, primary;
        QMap<QString, QString> kinds;
        QMap<QString, QList<QStringList> > unique;
        QMap<QString, QStringList> common;
        QMap<QString, QList<Routine> > all;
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
                                || lines.first().startsWith("foreign ") || lines.first().startsWith("routine ")
                                || lines.first().startsWith("unique ") || lines.first().startsWith("common ")
                                || lines.first().startsWith("types ") || lines.first().startsWith("primary ")
                                || lines.first().startsWith("kind ")))
    {
        const QString line = lines.takeFirst();
        if (line.startsWith("types "))
        {
            // types SCOTT.EMP: NUMBER(4);VARCHAR2(10): the types of the columns, in their order
            schema.types[line.section(':', 0, 0).mid(6).trimmed()] = line.section(':', 1).trimmed().split(';');
            continue;
        }
        if (line.startsWith("primary "))
        {
            // primary SCOTT.EMP(EMPNO)
            const QRegularExpressionMatch match = QRegularExpression("^primary (\\w+\\.\\w+)\\(([^)]*)\\)").match(line);
            schema.primary[match.captured(1)] = match.captured(2).split(',');
            continue;
        }
        if (line.startsWith("kind "))
        {
            // kind SCOTT.V_EMP VIEW; what is described as a table is one unless said otherwise
            schema.kinds[line.section(' ', 1, 1)] = line.section(' ', 2);
            continue;
        }
        if (line.startsWith("unique "))
        {
            // unique SCOTT.EMP(EMPNO): a primary key or unique index
            const QRegularExpressionMatch match = QRegularExpression("^unique (\\w+\\.\\w+)\\(([^)]*)\\)").match(line);
            schema.unique[match.captured(1)] << match.captured(2).split(',');
            continue;
        }
        if (line.startsWith("common "))
        {
            // common SCOTT: VERSION,CRE_DTTM: columns that most tables of the schema have
            schema.common[line.section(':', 0, 0).mid(7).trimmed()] = line.section(':', 1).trimmed().split(',');
            continue;
        }
        if (line.startsWith("routine "))
        {
            // routine SCOTT.PKG.NAME(P1 IN NUMBER, P2 OUT VARCHAR2 DEFAULT) RETURN NUMBER
            // routine SCOTT..NAME(...) for one that stands for itself
            const QRegularExpressionMatch match = QRegularExpression("^routine (\\w+)\\.(\\w*)\\.(\\w+)\\(([^)]*)\\)(?: RETURN (.+))?$").match(line);
            toCompletionSchema::Routine routine;
            routine.name = match.captured(3);
            routine.returns = match.captured(5);
            for (const QString &text : match.captured(4).split(',', Qt::SkipEmptyParts))
            {
                QStringList words = text.trimmed().split(' ');
                toCompletionSchema::Parameter parameter;
                parameter.hasDefault = words.last() == "DEFAULT";
                if (parameter.hasDefault)
                    words.removeLast();
                parameter.name = words.takeFirst();
                parameter.type = words.takeLast();
                parameter.mode = words.join(' ');
                routine.parameters << parameter;
            }
            schema.all[match.captured(1) + "." + match.captured(2)] << routine;
            continue;
        }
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
        // "details" as the first line of a case: each offer on a line, with its kind, detail and key mark
        const bool details = sql.startsWith("details\n");
        if (details)
            sql = sql.section('\n', 1);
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
        static const char *const kinds[] = { "nothing", "columns", "objects", "names", "conditions", "members", "parameters" };
        std::cout << "  " << kinds[result.kind];
        if (result.kind != toCompletion::None)
            std::cout << " for '" << sql.mid(result.replaceFrom, result.replaceTo - result.replaceFrom).toStdString() << "':";
        const bool lines = result.kind == toCompletion::Conditions || result.kind == toCompletion::Parameters;
        if (details)
        {
            static const char *const itemKinds[] = { "other", "column", "table", "view", "package", "procedure", "function",
                                                     "synonym", "sequence", "type", "alias", "parameter", "condition" };
            if (result.entries.size() != result.items.size())
                std::cout << " ENTRIES AND ITEMS DIFFER IN NUMBER";
            for (const toCompletionItem &entry : result.entries)
                std::cout << "\n    [" << entry.text.toStdString() << "] " << itemKinds[entry.kind]
                          << (entry.key ? " key" : "") << (entry.detail.isEmpty() ? "" : " | ") << entry.detail.toStdString();
        }
        else
            for (const QString &item : result.items)
                std::cout << (lines ? "\n    [" : " ") << item.toStdString() << (lines ? "]" : "");
        std::cout << "\n";
        for (const QString &tip : result.callTips)
            std::cout << "  tip at " << result.callAt << ": " << tip.toStdString() << "\n";
    }
    return 0;
}
