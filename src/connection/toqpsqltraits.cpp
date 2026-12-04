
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

#include "connection/toqpsqltraits.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"

QString toQPSqlTraits::schemaSwitchSQL(const QString &schema) const
{
    static const QString USE_DATABASE("SET search_path TO %1,\"$user\",public");
    return USE_DATABASE.arg(schema);
}

QString toQPSqlTraits::quote(const QString &name) const
{
    // the reserved key words of PostgreSQL 18, those that cannot name a
    // table or a column ("reserved" and "reserved, can be function or type")
    static const QSet<QString> reserved = {
        "all", "analyse", "analyze", "and", "any", "array", "as", "asc", "asymmetric", "authorization",
        "binary", "both", "case", "cast", "check", "collate", "collation", "column", "concurrently",
        "constraint", "create", "cross", "current_catalog", "current_date", "current_role",
        "current_schema", "current_time", "current_timestamp", "current_user", "default", "deferrable",
        "desc", "distinct", "do", "else", "end", "except", "false", "fetch", "for", "foreign", "freeze",
        "from", "full", "grant", "group", "having", "ilike", "in", "initially", "inner", "intersect",
        "into", "is", "isnull", "join", "lateral", "leading", "left", "like", "limit", "localtime",
        "localtimestamp", "natural", "not", "notnull", "null", "offset", "on", "only", "or", "order",
        "outer", "overlaps", "placing", "primary", "references", "returning", "right", "select",
        "session_user", "similar", "some", "symmetric", "system_user", "table", "tablesample", "then",
        "to", "trailing", "true", "union", "unique", "user", "using", "variadic", "verbose", "when",
        "where", "window", "with"};
    static const QRegularExpression plain(QString::fromLatin1("^[a-z_][a-z0-9_$]*$"));
    if (name.isEmpty() || (name.startsWith('"') && name.endsWith('"') && name.size() > 1))
        return name;
    if (plain.match(name).hasMatch() && !reserved.contains(name))
        return name;
    QString escaped = name;
    escaped.replace('"', QString::fromLatin1("\"\""));
    return '"' + escaped + '"';
}

QString toQPSqlTraits::unQuote(const QString &name) const
{
    if (name.size() > 1 && name.startsWith('"') && name.endsWith('"'))
    {
        QString inner = name.mid(1, name.size() - 2);
        inner.replace(QString::fromLatin1("\"\""), QString::fromLatin1("\""));
        return inner;
    }
    return name;
}

QList<QString> toQPSqlTraits::primaryKeys(toConnection &conn, toCache::ObjectRef const &obj) const
{
    QList<QString> keys;
    toConnectionSubLoan loan(conn);
    toQuery query(loan,
                  "SELECT a.attname\n"
                  "  FROM pg_index i\n"
                  "  JOIN pg_class c ON c.oid = i.indrelid\n"
                  "  JOIN pg_namespace n ON n.oid = c.relnamespace\n"
                  "  JOIN LATERAL unnest(i.indkey) WITH ORDINALITY AS k(attnum, position) ON true\n"
                  "  JOIN pg_attribute a ON a.attrelid = c.oid AND a.attnum = k.attnum\n"
                  " WHERE i.indisprimary\n"
                  "   AND n.nspname = :f1<char[101]>\n"
                  "   AND c.relname = :f2<char[101]>\n"
                  " ORDER BY k.position",
                  toQueryParams() << obj.owner() << obj.name());
    while (!query.eof())
        keys << quote((QString) query.readValue());
    return keys;
}

QString toQPSqlTraits::quoteVarchar(const QString &value) const
{
    QString text = value;
    text.replace('\'', QString::fromLatin1("''"));
    if (!text.contains('\\'))
        return '\'' + text + '\'';
    text.replace('\\', QString::fromLatin1("\\\\"));
    return QString::fromLatin1("E'") + text + '\'';
}
