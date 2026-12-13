// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/todbaviews.h"

#include "core/tooraclefacts.h"

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QHash>
#include <QtCore/QMutex>

const QStringList &toDbaViews::views()
{
    // the longer names first where one starts another (ALL_ALL_TABLES, ALL_TABLES)
    static const QStringList list =
    {
        "ALL_TABLES", "TABLES", "OBJECTS", "VIEWS", "INDEXES", "IND_COLUMNS", "IND_EXPRESSIONS", "IND_PARTITIONS",
        "IND_SUBPARTITIONS", "SEQUENCES", "SYNONYMS", "TRIGGERS", "TRIGGER_COLS", "DB_LINKS", "DIRECTORIES", "SOURCE",
        "CONSTRAINTS", "CONS_COLUMNS", "DEPENDENCIES", "TAB_COMMENTS", "COL_COMMENTS", "TAB_COLUMNS", "TAB_PARTITIONS",
        "TAB_SUBPARTITIONS", "PART_TABLES", "PART_INDEXES", "MVIEWS", "ERRORS", "TAB_PRIVS"
    };
    return list;
}

bool toDbaViews::covers(const QString &statement)
{
    static const char *const families[] =
    {
        "toBrowser",                    // the lists and the pages of the Schema Browser
        "toCodeModel:",                 // its code tree (and the PL/SQL Editor's)
        "toConnection:ListObjects",     // the cache of object names its lists are filled from
        "toResultCols:",                // Columns
        "toResultTableIndexes:",        // Indexes
        "toResultDepend:",              // Dependencies
        "toResultExtract:",             // what kind of object the DDL is asked for
        "toOracleExtract:",             // the DDL made from the dictionary
        "toStorageExtent:TableTablespace"
    };
    for (const char *family : families)
        if (statement.startsWith(QLatin1String(family)))
            return true;
    return false;
}

QSet<QString> toDbaViews::readable(const toConnection &connection)
{
    // asked in the background when the connection was made (tooraclefacts.h)
    toOracleFacts::Facts facts;
    if (!toOracleFacts::get(connection, &facts))
        return QSet<QString>();
    return QSet<QString>(facts.DbaViews.begin(), facts.DbaViews.end());
}

QString toDbaViews::rewritten(const QString &sql, const QSet<QString> &can)
{
    if (can.isEmpty())
        return sql;
    QString given = sql;
    // DBA_TAB_PRIVS names the owner of the object OWNER where ALL_TAB_PRIVS
    // says TABLE_SCHEMA: read through a view in the text that gives the
    // column its other name too, so that the statements stay as written
    if (can.contains("TAB_PRIVS"))
    {
        static const QRegularExpression privs("(?<![A-Za-z0-9_$#.])(?:sys\\s*\\.\\s*)?all_tab_privs(?![A-Za-z0-9_$#])",
                                              QRegularExpression::CaseInsensitiveOption);
        given.replace(privs, "(SELECT tora_p.*, tora_p.owner AS table_schema FROM SYS.DBA_TAB_PRIVS tora_p)");
    }
    QStringList names;
    for (const QString &name : views())
        if (can.contains(name) && name != "TAB_PRIVS")
            names << QRegularExpression::escape(name);
    if (names.isEmpty())
        return given;
    const QRegularExpression view("(?<![A-Za-z0-9_$#.])(?:sys\\s*\\.\\s*)?all_(" + names.join('|') + ")(?![A-Za-z0-9_$#])",
                                  QRegularExpression::CaseInsensitiveOption);
    QString text = given;
    text.replace(view, "SYS.DBA_\\1");
    return text;
}
