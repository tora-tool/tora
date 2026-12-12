// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/todbaviews.h"

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QHash>
#include <QtCore/QMutex>

namespace
{
    // What each connection can read, asked once. A statement's text is
    // looked up on the interface's thread and on the thread that reads the
    // cache of object names alike, so this is kept here under a lock and
    // not as a property of the connection.
    QRecursiveMutex Lock;
    QHash<const toConnection*, QStringList> Known;

    // parsed only: no row is read from any of them
    bool parses(toConnection &connection, const QStringList &names)
    {
        QStringList parts;
        for (const QString &name : names)
            parts << QString::fromLatin1("SELECT 1 FROM sys.dba_%1 WHERE 1 = 0").arg(name.toLower());
        try
        {
            toConnectionSubLoan loan(connection);
            toQuery query(loan, QString::fromLatin1("SELECT COUNT(*) FROM (%1)").arg(parts.join(" UNION ALL ")), toQueryParams());
            if (!query.eof())
                query.readValue();
            return true;
        }
        catch (...)
        {
            return false;
        }
    }
}

const QStringList &toDbaViews::views()
{
    // the longer names first where one starts another (ALL_ALL_TABLES, ALL_TABLES)
    static const QStringList list =
    {
        "ALL_TABLES", "TABLES", "OBJECTS", "VIEWS", "INDEXES", "IND_COLUMNS", "IND_EXPRESSIONS", "IND_PARTITIONS",
        "IND_SUBPARTITIONS", "SEQUENCES", "SYNONYMS", "TRIGGERS", "TRIGGER_COLS", "DB_LINKS", "DIRECTORIES", "SOURCE",
        "CONSTRAINTS", "CONS_COLUMNS", "DEPENDENCIES", "TAB_COMMENTS", "COL_COMMENTS", "TAB_COLUMNS", "TAB_PARTITIONS",
        "TAB_SUBPARTITIONS", "PART_TABLES", "PART_INDEXES", "MVIEWS", "ERRORS"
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

QSet<QString> toDbaViews::readable(const toConnection &given)
{
    toConnection &connection = const_cast<toConnection&>(given);
    if (!connection.providerIs("Oracle"))
        return QSet<QString>();
    QMutexLocker locker(&Lock);
    const auto known = Known.constFind(&given);
    if (known != Known.constEnd())
        return QSet<QString>(known->begin(), known->end());
    Known.insert(&given, QStringList());    // (first: the question is a statement itself)
    QStringList can;
    if (parses(connection, views()))
        can = views();                      // the usual case: all of them, in one question
    else if (parses(connection, QStringList() << "OBJECTS"))
        // some of them granted one by one: each asked for
        for (const QString &name : views())
            if (parses(connection, QStringList() << name))
                can << name;
    Known.insert(&given, can);
    return QSet<QString>(can.begin(), can.end());
}

void toDbaViews::forget(const toConnection &connection)
{
    QMutexLocker locker(&Lock);
    Known.remove(&connection);
}

QString toDbaViews::rewritten(const QString &sql, const QSet<QString> &can)
{
    if (can.isEmpty())
        return sql;
    QStringList names;
    for (const QString &name : views())
        if (can.contains(name))
            names << QRegularExpression::escape(name);
    if (names.isEmpty())
        return sql;
    const QRegularExpression view("(?<![A-Za-z0-9_$#.])(?:sys\\s*\\.\\s*)?all_(" + names.join('|') + ")(?![A-Za-z0-9_$#])",
                                  QRegularExpression::CaseInsensitiveOption);
    QString text = sql;
    text.replace(view, "SYS.DBA_\\1");
    return text;
}
