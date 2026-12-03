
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

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

namespace
{
    // MySQL 8.4's reserved words (information_schema.KEYWORDS, RESERVED = 1):
    // a name that is one of them is a name only between backticks
    const QSet<QString> &reservedWords()
    {
        static const QSet<QString> words
        {
        "ACCESSIBLE", "ADD", "ALL", "ALTER", "ANALYZE", "AND", "AS", "ASC", "ASENSITIVE",
        "BEFORE", "BETWEEN", "BIGINT", "BINARY", "BLOB", "BOTH", "BY", "CALL", "CASCADE", "CASE",
        "CHANGE", "CHAR", "CHARACTER", "CHECK", "COLLATE", "COLUMN", "CONDITION", "CONSTRAINT",
        "CONTINUE", "CONVERT", "CREATE", "CROSS", "CUBE", "CUME_DIST", "CURRENT_DATE",
        "CURRENT_TIME", "CURRENT_TIMESTAMP", "CURRENT_USER", "CURSOR", "DATABASE", "DATABASES",
        "DAY_HOUR", "DAY_MICROSECOND", "DAY_MINUTE", "DAY_SECOND", "DEC", "DECIMAL", "DECLARE",
        "DEFAULT", "DELAYED", "DELETE", "DENSE_RANK", "DESC", "DESCRIBE", "DETERMINISTIC",
        "DISTINCT", "DISTINCTROW", "DIV", "DOUBLE", "DROP", "DUAL", "EACH", "ELSE", "ELSEIF",
        "EMPTY", "ENCLOSED", "ESCAPED", "EXCEPT", "EXISTS", "EXIT", "EXPLAIN", "FALSE", "FETCH",
        "FIRST_VALUE", "FLOAT", "FLOAT4", "FLOAT8", "FOR", "FORCE", "FOREIGN", "FROM", "FULLTEXT",
        "FUNCTION", "GENERATED", "GET", "GRANT", "GROUP", "GROUPING", "GROUPS", "HAVING",
        "HIGH_PRIORITY", "HOUR_MICROSECOND", "HOUR_MINUTE", "HOUR_SECOND", "IF", "IGNORE", "IN",
        "INDEX", "INFILE", "INNER", "INOUT", "INSENSITIVE", "INSERT", "INT", "INT1", "INT2",
        "INT3", "INT4", "INT8", "INTEGER", "INTERSECT", "INTERVAL", "INTO", "IO_AFTER_GTIDS",
        "IO_BEFORE_GTIDS", "IS", "ITERATE", "JOIN", "JSON_TABLE", "KEY", "KEYS", "KILL", "LAG",
        "LAST_VALUE", "LATERAL", "LEAD", "LEADING", "LEAVE", "LEFT", "LIKE", "LIMIT", "LINEAR",
        "LINES", "LOAD", "LOCALTIME", "LOCALTIMESTAMP", "LOCK", "LONG", "LONGBLOB", "LONGTEXT",
        "LOOP", "LOW_PRIORITY", "MATCH", "MAXVALUE", "MEDIUMBLOB", "MEDIUMINT", "MEDIUMTEXT",
        "MIDDLEINT", "MINUTE_MICROSECOND", "MINUTE_SECOND", "MOD", "MODIFIES", "NATURAL",
        "NO_WRITE_TO_BINLOG", "NOT", "NTH_VALUE", "NTILE", "NULL", "NUMERIC", "OF", "ON",
        "OPTIMIZE", "OPTIMIZER_COSTS", "OPTION", "OPTIONALLY", "OR", "ORDER", "OUT", "OUTER",
        "OUTFILE", "OVER", "PARTITION", "PERCENT_RANK", "PRECISION", "PRIMARY", "PROCEDURE",
        "PURGE", "QUALIFY", "RANGE", "RANK", "READ", "READ_WRITE", "READS", "REAL", "RECURSIVE",
        "REFERENCES", "REGEXP", "RELEASE", "RENAME", "REPEAT", "REPLACE", "REQUIRE", "RESIGNAL",
        "RESTRICT", "RETURN", "REVOKE", "RIGHT", "RLIKE", "ROW", "ROW_NUMBER", "ROWS", "SCHEMA",
        "SCHEMAS", "SECOND_MICROSECOND", "SELECT", "SENSITIVE", "SEPARATOR", "SET", "SHOW",
        "SIGNAL", "SMALLINT", "SPATIAL", "SPECIFIC", "SQL", "SQL_BIG_RESULT",
        "SQL_CALC_FOUND_ROWS", "SQL_SMALL_RESULT", "SQLEXCEPTION", "SQLSTATE", "SQLWARNING",
        "SSL", "STARTING", "STORED", "STRAIGHT_JOIN", "SYSTEM", "TABLE", "TABLESAMPLE",
        "TERMINATED", "THEN", "TINYBLOB", "TINYINT", "TINYTEXT", "TO", "TRAILING", "TRIGGER",
        "TRUE", "UNDO", "UNION", "UNIQUE", "UNLOCK", "UNSIGNED", "UPDATE", "USAGE", "USE",
        "USING", "UTC_DATE", "UTC_TIME", "UTC_TIMESTAMP", "VALUES", "VARBINARY", "VARCHAR",
        "VARCHARACTER", "VARYING", "VIRTUAL", "WHEN", "WHERE", "WHILE", "WINDOW", "WITH", "WRITE",
        "XOR", "YEAR_MONTH", "ZEROFILL"
        };
        return words;
    }
}

// A name as SQL text: as it is when MySQL takes it bare (letters, digits,
// _ and $, not all digits, not a reserved word), else between backticks,
// with a backtick in it doubled. A name already between backticks stays.
QString toQMySqlTraits::quote(const QString &name) const
{
    if (name.isEmpty() || (name.size() > 1 && name.startsWith('`') && name.endsWith('`')))
        return name;
    static const QRegularExpression bare(QString::fromLatin1("^[A-Za-z0-9_$]+$"));
    static const QRegularExpression digits(QString::fromLatin1("^[0-9]+$"));
    if (bare.match(name).hasMatch() && !digits.match(name).hasMatch() && !reservedWords().contains(name.toUpper()))
        return name;
    QString inner(name);
    inner.replace('`', QString::fromLatin1("``"));
    return QChar('`') + inner + QChar('`');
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

QList<QString> toQMySqlTraits::primaryKeys(toConnection &conn, toCache::ObjectRef const&obj) const
{
    toCache::CacheEntry const* e = conn.getCache().findEntry(obj);
    if (!e || e->type != toCache::TABLE )
        return QList<QString>();

    // Cache is used because the function is called twice for the same table
    static QString cached_table_schema;
    static QString cached_table_name;
    static QList<QString> cached_pk;

    if (obj.owner() == cached_table_schema && obj.name() == cached_table_name)
        return cached_pk;

    cached_table_schema = obj.owner();
    cached_table_name = obj.name();
    cached_pk.clear();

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
        cached_pk << QueryR.readValue();

    return cached_pk;
}
