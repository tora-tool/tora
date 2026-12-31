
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

#include "connection/toqmysqltraits.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "parsing/tomysqlnames.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QStringList>


QString toQMySqlTraits::quote(const QString &name) const
{
    return toMySqlNames::quote(name);
}

QString toQMySqlTraits::quoteExact(const QString &name) const
{
    return toMySqlNames::exact(name);
}

QString toQMySqlTraits::unQuote(const QString &name) const
{
    if (name.size() > 1 && name.at(0).toLatin1() == '`' && name.at(name.length() - 1).toLatin1() == '`')
        return name.mid(1, name.length() - 2).replace(QString::fromLatin1("``"), QString::fromLatin1("`"));
    else
        return name;
}

QString toQMySqlTraits::schemaSwitchSQL(const QString &schema) const
{
    static const QString USE_DATABASE("USE `%1`");
    return USE_DATABASE.arg(schema);
}

toConnectionTraits::LockWait toQMySqlTraits::lockWait(toConnection const &, int seconds) const
{
    // The session's setting is set for the read and put back: MySQL has no
    // words for the wait, and the setting is not one a statement can carry
    // as a hint. MariaDB has the words (WAIT n) and is told the same way
    // all the same, for the one case that needs the server's answer first:
    // started with innodb_rollback_on_timeout, either ends the whole
    // transaction when a wait ends, and what was posted before would go
    // with it. There the server is told twice the time, whatever the
    // session had, so that it is the caller who ends the wait: stopping
    // the statement costs the statement alone.
    return LockWait { QStringLiteral("SET @tora_lock_wait = @@SESSION.innodb_lock_wait_timeout, SESSION innodb_lock_wait_timeout = "
                                     "CAST(IF(@@GLOBAL.innodb_rollback_on_timeout, %2, %1) AS UNSIGNED)")
                      .arg(seconds).arg(2 * seconds),
                      QString(),
                      QStringLiteral("SET SESSION innodb_lock_wait_timeout = @tora_lock_wait") };
}

QString toQMySqlTraits::schemaResetSQL(toConnection const &conn) const
{
    // the database the connection was made to. Made to none, there is no
    // going back to "none": such a session is closed instead.
    QString database = conn.database();
    database.remove(QLatin1Char('`'));
    if (database.isEmpty())
        return QString();
    return schemaSwitchSQL(database);
}

QList<QString> toQMySqlTraits::primaryKeys(toConnection &conn, toCache::ObjectRef const&obj) const
{
    // asked of the server: the list of objects is read when a Schema Browser
    // opens, and a view or a table that is gone has no row here
    QList<QString> keys;
    toConnectionSubLoan loan(conn);
    toQuery QueryR(loan,
        "SELECT column_name"
        "  FROM information_schema.key_column_usage"
        " WHERE table_schema = :f1<char[101]>"
        "   AND table_name = :f2<char[101]>"
        "   AND constraint_name = 'PRIMARY'"
        " ORDER BY ordinal_position",
        toQueryParams() << obj.owner() << obj.name());
    while (!QueryR.eof())
        keys << QueryR.readValue();

    return keys;
}

QString toQMySqlTraits::zoneMovesSql()
{
    // A local time less its moment in UTC is the zone's distance from UTC on
    // that day: asked for a winter and a summer day of every year the
    // server's TIMESTAMP holds.
    QStringList days;
    for (int year = 1971; year <= 2037; ++year)
        days << QString::fromLatin1("SELECT '%1-01-15 12:00:00' d").arg(year) << QString::fromLatin1("SELECT '%1-07-15 12:00:00'").arg(year);
    return QString::fromLatin1("SELECT COUNT(DISTINCT TO_SECONDS(d) - UNIX_TIMESTAMP(d)) FROM (%1) tora_days").arg(days.join(QLatin1String(" UNION ALL ")));
}

QMap<QString, QString> toQMySqlTraits::inexactKeys(toConnection &conn, toCache::ObjectRef const &obj) const
{
    QMap<QString, QString> doubt;
    toConnectionSubLoan loan(conn);
    toQuery columns(loan,
                    "SELECT k.column_name, c.data_type, c.datetime_precision"
                    "  FROM information_schema.key_column_usage k"
                    "  JOIN information_schema.columns c"
                    "    ON c.table_schema = k.table_schema AND c.table_name = k.table_name AND c.column_name = k.column_name"
                    " WHERE k.table_schema = :f1<char[101]>"
                    "   AND k.table_name = :f2<char[101]>"
                    "   AND k.constraint_name = 'PRIMARY'",
                    toQueryParams() << obj.owner() << obj.name());
    QStringList stamps;
    while (!columns.eof())
    {
        const QString name = ((QString) columns.readValue()).toLower();
        const QString type = ((QString) columns.readValue()).toLower();
        const int digits = ((QString) columns.readValue()).toInt();
        // The types whose values are known to come back as the server holds
        // them. One that is not named here is not taken for exact.
        static const QSet<QString> exact = { "tinyint", "smallint", "mediumint", "int", "integer", "bigint", "decimal", "numeric", "double",
                                             "bit", "year", "date", "char", "varchar", "tinytext", "text", "mediumtext", "longtext",
                                             "binary", "varbinary", "tinyblob", "blob", "mediumblob", "longblob", "enum", "set",
                                             "uuid", "inet4", "inet6" };
        if (type == QLatin1String("float"))
            doubt.insert(name, QCoreApplication::translate("toQMySqlTraits", "a FLOAT, of which the server gives six digits"));
        else if ((type == QLatin1String("time") || type == QLatin1String("datetime") || type == QLatin1String("timestamp")) && digits > 3)
            doubt.insert(name, QCoreApplication::translate("toQMySqlTraits", "a time with more digits of a second than TOra is given"));
        else if (type == QLatin1String("timestamp"))
            stamps << name;
        else if (type != QLatin1String("time") && type != QLatin1String("datetime") && !exact.contains(type))
            doubt.insert(name, QCoreApplication::translate("toQMySqlTraits", "a %1, a type TOra does not know to read exactly").arg(type.toUpper()));
    }
    if (stamps.isEmpty())
        return doubt;
    // A TIMESTAMP is read in the session's time zone. The sessions of a
    // connection are opened alike, so this one's zone is the Data tab's.
    static const bool smoke = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
    bool moves = smoke && qEnvironmentVariableIsSet("TORA_TEST_MYSQL_ZONE_MOVES");
    if (!moves)
    {
        toQuery zone(loan, zoneMovesSql(), toQueryParams());
        // (no answer: not known, and so not taken for exact)
        moves = zone.eof() || ((QString) zone.readValue()).toInt() != 1;
    }
    if (moves)
        for (const QString &name : std::as_const(stamps))
            doubt.insert(name, QCoreApplication::translate("toQMySqlTraits", "a TIMESTAMP, read in a time zone that sets its clocks back: there two "
                                                                             "moments an hour apart read alike"));
    return doubt;
}
