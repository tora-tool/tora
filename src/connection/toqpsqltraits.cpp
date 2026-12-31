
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
#include "parsing/topgnames.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QCoreApplication>

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"

QString toQPSqlTraits::schemaSwitchSQL(const QString &schema) const
{
    // the name as stored: a schema with capitals keeps them
    return QString::fromLatin1("SET search_path TO %1, \"$user\", public").arg(toPgNames::quote(schema));
}

QString toQPSqlTraits::schemaResetSQL(toConnection const &) const
{
    // the search path the session started with (the role's or the database's own)
    return QString::fromLatin1("RESET search_path");
}

toConnectionTraits::LockWait toQPSqlTraits::lockWait(toConnection const &, int seconds) const
{
    // lock_timeout, for the read alone: what the transaction had is kept
    // beside it and put back (both end with the transaction)
    return LockWait { QStringLiteral("SELECT set_config('tora.lock_wait', current_setting('lock_timeout'), true), "
                                     "set_config('lock_timeout', '%1s', true)").arg(seconds),
                      QString(),
                      QStringLiteral("SELECT set_config('lock_timeout', current_setting('tora.lock_wait'), true)") };
}

QString toQPSqlTraits::quote(const QString &name) const
{
    return toPgNames::quote(name);
}

QString toQPSqlTraits::quoteExact(const QString &name) const
{
    return toPgNames::exact(name);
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

QString toQPSqlTraits::storedName(const QString &typed) const
{
    if (typed.size() > 1 && typed.startsWith('"') && typed.endsWith('"'))
        return unQuote(typed);
    // as the server does in a database of a multi-byte encoding: A to Z only
    QString folded = typed;
    for (QChar &c : folded)
        if (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            c = c.toLower();
    return folded;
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
        keys << (QString) query.readValue();
    return keys;
}

QMap<QString, QString> toQPSqlTraits::inexactKeys(toConnection &conn, toCache::ObjectRef const &obj) const
{
    QMap<QString, QString> doubt;
    toConnectionSubLoan loan(conn);
    // the type under a domain; an enum by its kind (CAST: "::" reads as a bind here)
    toQuery columns(loan,
                    "SELECT a.attname,\n"
                    "       CAST(CASE WHEN t.typtype = 'd' THEN b.typname ELSE t.typname END AS text),\n"
                    "       CAST(CASE WHEN t.typtype = 'd' THEN b.typtype ELSE t.typtype END AS text),\n"
                    "       current_setting('extra_float_digits')\n"
                    "  FROM pg_index i\n"
                    "  JOIN pg_class c ON c.oid = i.indrelid\n"
                    "  JOIN pg_namespace n ON n.oid = c.relnamespace\n"
                    "  JOIN pg_attribute a ON a.attrelid = c.oid AND a.attnum = ANY(i.indkey)\n"
                    "  JOIN pg_type t ON t.oid = a.atttypid\n"
                    "  LEFT JOIN pg_type b ON b.oid = t.typbasetype\n"
                    " WHERE i.indisprimary\n"
                    "   AND n.nspname = :f1<char[101]>\n"
                    "   AND c.relname = :f2<char[101]>",
                    toQueryParams() << obj.owner() << obj.name());
    // The types whose text is known to come back as the server holds the
    // value. One that is not named here is not taken for exact.
    static const QSet<QString> exact = { "int2", "int4", "int8", "numeric", "oid", "bool", "text", "varchar", "bpchar", "name", "char",
                                         "uuid", "date", "time", "timetz", "timestamp", "timestamptz", "bytea", "inet", "cidr",
                                         "macaddr", "macaddr8" };
    static const bool smoke = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
    while (!columns.eof())
    {
        // as primaryKeys() names it, in lower case
        const QString name = ((QString) columns.readValue()).toLower();
        const QString type = (QString) columns.readValue();
        const QString kind = (QString) columns.readValue();
        const QString digits = (QString) columns.readValue();
        if (type == QLatin1String("float4") || type == QLatin1String("float8"))
        {
            // above 0 a float is written so that the same value comes back
            bool number = false;
            const bool rounded = digits.toInt(&number) < 1 || !number || (smoke && qEnvironmentVariableIsSet("TORA_TEST_PG_FLOAT_ROUNDED"));
            if (rounded)
                doubt.insert(name, QCoreApplication::translate("toQPSqlTraits", "a float, of which the server gives rounded digits "
                                                                                "(extra_float_digits is below 1)"));
        }
        else if (kind != QLatin1String("e") && !exact.contains(type))
            doubt.insert(name, QCoreApplication::translate("toQPSqlTraits", "a %1, a type TOra does not know to read exactly").arg(type));
    }
    return doubt;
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
