// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tomysqlstatement.h"

#include <QtCore/QList>

#include "parsing/toscriptsplit.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include <algorithm>

namespace
{
    toMySqlStatement::State noteAs(const QString &rest, toMySqlStatement::State state);

    // MariaDB runs the statement that ANALYZE [FORMAT=JSON] or SET STATEMENT
    // ... FOR is put before: it does what that statement does. (ANALYZE
    // TABLE is maintenance, and ends a transaction.)
    qsizetype putBefore(const QString &rest)
    {
        static const QRegularExpression before(QString::fromLatin1("^(?:ANALYZE\\s+(?:FORMAT\\s*=\\s*JSON\\s+)?(?=(?:SELECT|WITH|UPDATE|DELETE|INSERT|REPLACE)\\b)"
                                                                   "|SET\\s+STATEMENT\\b.*?\\bFOR\\s+)"),
                                               QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
        const QRegularExpressionMatch put = before.match(rest);
        return put.hasMatch() ? put.capturedEnd() : 0;
    }

    // Names that are never a stored function when written without a schema:
    // the reserved words that stand before "(", and built-in functions that
    // MySQL and MariaDB both have. One that is missing here costs a look at
    // the list of stored functions, no more; one that is here wrongly would
    // hide a stored function.
    bool serversOwn(const QString &name, bool atOnce)
    {
        static const QSet<QString> reserved =
        {
            "ALL", "AND", "AS", "BETWEEN", "BINARY", "BY", "CASE", "CHAR", "CHECK", "DECIMAL", "DEFAULT", "DISTINCT", "DIV", "DOUBLE",
            "ELSE", "EXISTS", "FLOAT", "FROM", "HAVING", "IF", "IN", "INDEX", "INSERT", "INT", "INTEGER", "INTERVAL", "INTO", "IS",
            "JOIN", "KEY", "LEFT", "LIKE", "LIMIT", "MOD", "NOT", "NUMERIC", "ON", "OR", "PARTITION", "PRIMARY", "REPLACE", "RIGHT",
            "SELECT", "SET", "THEN", "UNION", "UNIQUE", "UNSIGNED", "USING", "VALUES", "VARCHAR", "WHEN", "WHERE", "WITH", "XOR"
        };
        if (reserved.contains(name))
            return true;
        // A built-in function is the server's own when "(" follows at once:
        // set apart by a space, some of these names are read as a stored one's.
        static const QSet<QString> builtIn =
        {
            "AVG", "BIT_AND", "BIT_OR", "BIT_XOR", "COUNT", "GROUP_CONCAT", "MAX", "MIN", "STD", "STDDEV", "STDDEV_POP", "STDDEV_SAMP",
            "SUM", "VAR_POP", "VAR_SAMP", "VARIANCE",
            "COALESCE", "GREATEST", "IFNULL", "ISNULL", "LEAST", "NULLIF",
            "ASCII", "BIN", "BIT_LENGTH", "CAST", "CHAR_LENGTH", "CHARACTER_LENGTH", "CONCAT", "CONCAT_WS", "CONVERT", "ELT", "EXPORT_SET",
            "FIELD", "FIND_IN_SET", "FORMAT", "HEX", "INSTR", "LCASE", "LENGTH", "LOCATE", "LOWER", "LPAD", "LTRIM", "MAKE_SET", "MID",
            "OCT", "OCTET_LENGTH", "ORD", "POSITION", "QUOTE", "REPEAT", "REVERSE", "RPAD", "RTRIM", "SOUNDEX", "SPACE", "STRCMP", "SUBSTR",
            "SUBSTRING", "SUBSTRING_INDEX", "TRIM", "UCASE", "UNHEX", "UPPER",
            "ABS", "ACOS", "ASIN", "ATAN", "ATAN2", "CEIL", "CEILING", "CONV", "COS", "COT", "CRC32", "DEGREES", "EXP", "FLOOR", "LN", "LOG",
            "LOG10", "LOG2", "PI", "POW", "POWER", "RADIANS", "RAND", "ROUND", "SIGN", "SIN", "SQRT", "TAN", "TRUNCATE",
            "ADDDATE", "ADDTIME", "CONVERT_TZ", "CURDATE", "CURRENT_DATE", "CURRENT_TIME", "CURRENT_TIMESTAMP", "CURTIME", "DATE", "DATE_ADD",
            "DATE_FORMAT", "DATE_SUB", "DATEDIFF", "DAY", "DAYNAME", "DAYOFMONTH", "DAYOFWEEK", "DAYOFYEAR", "EXTRACT", "FROM_DAYS",
            "FROM_UNIXTIME", "GET_FORMAT", "HOUR", "LAST_DAY", "LOCALTIME", "LOCALTIMESTAMP", "MAKEDATE", "MAKETIME", "MICROSECOND", "MINUTE",
            "MONTH", "MONTHNAME", "NOW", "PERIOD_ADD", "PERIOD_DIFF", "QUARTER", "SEC_TO_TIME", "SECOND", "STR_TO_DATE", "SUBDATE", "SUBTIME",
            "SYSDATE", "TIME", "TIME_FORMAT", "TIME_TO_SEC", "TIMEDIFF", "TIMESTAMP", "TIMESTAMPADD", "TIMESTAMPDIFF", "TO_DAYS", "TO_SECONDS",
            "UNIX_TIMESTAMP", "UTC_DATE", "UTC_TIME", "UTC_TIMESTAMP", "WEEK", "WEEKDAY", "WEEKOFYEAR", "YEAR", "YEARWEEK",
            "BENCHMARK", "CHARSET", "COERCIBILITY", "COLLATION", "CONNECTION_ID", "CURRENT_USER", "DATABASE", "FOUND_ROWS", "LAST_INSERT_ID",
            "ROW_COUNT", "SCHEMA", "SESSION_USER", "SYSTEM_USER", "USER", "VERSION",
            "COMPRESS", "INET_ATON", "INET_NTOA", "MD5", "NAME_CONST", "SHA", "SHA1", "SHA2", "SLEEP", "UNCOMPRESS", "UUID", "UUID_SHORT"
        };
        return atOnce && builtIn.contains(name);
    }

    // The names followed by "(" in a statement that reads, by its text, that
    // can be a stored function's
    QStringList called(const QString &all, bool folded)
    {
        const QString rest = all.mid(putBefore(all));
        static const QRegularExpression reads(QString::fromLatin1("^(?:SELECT|SET|DO|WITH|VALUES|TABLE)\\b|^\\("));
        if (!reads.match(rest).hasMatch())
            return QStringList();
        // (a name in quotes is blanked to '' in this form of the text)
        static const QRegularExpression call(QString::fromLatin1("([\\p{L}\\p{N}_$]+|'')(\\s*)\\("));
        static const QRegularExpression number(QString::fromLatin1("^[0-9]+$"));
        QStringList names;
        // a letter in the text whose capital is a plain one: a name here
        // may not be the one that was written
        if (folded)
            names << QString();
        for (QRegularExpressionMatchIterator each = call.globalMatch(rest); each.hasNext();)
        {
            const QRegularExpressionMatch found = each.next();
            const QString name = found.captured(1);
            // In quotes, or with a letter outside A to Z: it is not looked
            // up, as the server may not compare it the way this does
            const bool plain = std::all_of(name.cbegin(), name.cend(), [](QChar c) { return c.unicode() < 128; });
            if (name == QLatin1String("''") || !plain)
            {
                names << QString();
                continue;
            }
            if (number.match(name).hasMatch())
                continue;
            // after a schema's name and its point any name is a stored one's
            qsizetype before = found.capturedStart(1) - 1;
            while (before >= 0 && rest.at(before).isSpace())
                --before;
            const bool qualified = before >= 0 && rest.at(before) == QLatin1Char('.');
            if (qualified || !serversOwn(name, found.captured(2).isEmpty()))
                names << name;
        }
        return names;
    }

    // CREATE, DROP or ALTER FUNCTION: the stored functions are others after it
    bool definesFunction(const QString &rest)
    {
        static const QRegularExpression defines(QString::fromLatin1("^(?:CREATE\\s+(?:OR\\s+REPLACE\\s+)?(?:DEFINER\\s*=\\s*\\S+(?:\\s*@\\s*\\S+)?\\s+)?(?:AGGREGATE\\s+)?"
                                                                    "|DROP\\s+|ALTER\\s+(?:DEFINER\\s*=\\s*\\S+(?:\\s*@\\s*\\S+)?\\s+)?)FUNCTION\\b"));
        return defines.match(rest).hasMatch();
    }

    // With autocommit on, what a statement changes is committed as it ends:
    // only a transaction opened with START TRANSACTION, BEGIN or XA START
    // waits for Commit.
    toMySqlStatement::State withAutoCommit(const QString &rest, const toMySqlStatement::State &before, toMySqlStatement::State after)
    {
        static const QRegularExpression opens(QString::fromLatin1("^(?:START\\s+TRANSACTION|BEGIN(?!\\s+NOT\\s+ATOMIC)|XA\\s+(?:START|BEGIN))\\b"),
                                              QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression locks(QString::fromLatin1("^LOCK\\b"), QRegularExpression::CaseInsensitiveOption);
        after.AutoCommit = before.AutoCommit;
        if (opens.match(rest).hasMatch())
            after.Explicit = true;
        else
            after.Explicit = before.Explicit && after.Open && !locks.match(rest).hasMatch();
        if (before.AutoCommit && !after.Explicit)
            after.Changed = after.Open = false;
        return after;
    }
}

toMySqlStatement::State toMySqlStatement::note(const QString &sql, State state, int textModes)
{
    // The session's sql_mode not known: read every way
    QList<int> readings { textModes };
    if (textModes & toScriptSplit::ModesUnknown)
        readings = { 0, toScriptSplit::NoBackslashEscapes, toScriptSplit::AnsiQuotes, toScriptSplit::AnsiQuotes | toScriptSplit::NoBackslashEscapes };
    // MySQL and MariaDB may execute versioned comments differently. Parse both
    // interpretations and retain any possible open transaction. For example,
    // ROLLBACK /*! TO SAVEPOINT s */ may leave changes pending.
    QList<bool> comments { true };
    if (sql.contains(QLatin1String("/*!")) || sql.contains(QLatin1String("/*M!")))
        comments << false;
    // \u00df, dotless i, long s, the Kelvin sign and the ligatures: put in
    // capitals they are plain letters
    static const QRegularExpression plainCapital(QString::fromUtf8("[\u00df\u0131\u017f\u212a\ufb00-\ufb06]"));
    const bool folded = sql.contains(plainCapital);
    State either;
    for (const int reading : std::as_const(readings))
        for (const bool executable : std::as_const(comments))
        {
            const QString rest = toScriptSplit::bare(sql, toScriptSplit::MySql, executable, reading);
            const State each = withAutoCommit(rest, state, noteAs(rest, state));
            for (const QString &name : called(rest, folded))
                if (!either.Called.contains(name))
                    either.Called << name;
            either.Functions = either.Functions || definesFunction(rest);
            either.AutoCommit = each.AutoCommit;
            either.MariaDb = each.MariaDb;
            either.Explicit = either.Explicit || each.Explicit;
            either.Changed = either.Changed || each.Changed;
            either.Open = either.Open || each.Open;
            either.Locked = either.Locked || each.Locked;
            either.Unsure = either.Unsure || each.Unsure;
        }
    return either;
}

namespace
{
toMySqlStatement::State noteAs(const QString &rest, toMySqlStatement::State state)
{
    // Strip comments and mask literals and quoted identifiers in `rest` so
    // keywords remain visible only in SQL.
    static const QRegularExpression first(QString::fromLatin1("^([A-Z]+)"));
    const QString word = first.match(rest).captured(1);
    // statements that change data
    static const QSet<QString> changing = {
        "INSERT", "UPDATE", "DELETE", "REPLACE", "LOAD", "CALL", "HANDLER", "DO", "BEGIN", "EXECUTE"
    };
    // statements that commit what was open and start a transaction
    static const QSet<QString> starting = { "BEGIN", "START", "XA", "LOCK" };
    // statements that end the transaction, DDL included: MySQL commits
    // before and after it ("Statements That Cause an Implicit Commit")
    static const QSet<QString> ending = {
        "COMMIT", "ROLLBACK", "CREATE", "ALTER", "DROP", "TRUNCATE", "RENAME", "GRANT", "REVOKE", "UNLOCK", "ANALYZE",
        "OPTIMIZE", "REPAIR", "INSTALL", "UNINSTALL", "CHECK", "FLUSH", "CACHE", "RESET"
    };
    if (const qsizetype behind = putBefore(rest))
        return noteAs(rest.mid(behind), state);
    // DROP PREPARE forgets a prepared statement and XA RECOVER lists
    // transactions: neither is DDL or starts anything
    static const QRegularExpression nothing(QString::fromLatin1("^(?:DROP\\s+PREPARE|XA\\s+RECOVER)\\b"), QRegularExpression::CaseInsensitiveOption);
    if (nothing.match(rest).hasMatch())
        return state;
    // On MySQL LOAD INDEX INTO CACHE commits, as CACHE INDEX does. MariaDB
    // commits for neither: what waited before still does.
    static const QRegularExpression preload(QString::fromLatin1("^LOAD\\s+INDEX\\b"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression assign(QString::fromLatin1("^CACHE\\s+INDEX\\b"), QRegularExpression::CaseInsensitiveOption);
    if (!state.MariaDb && preload.match(rest).hasMatch())
    {
        state.Changed = state.Open = false;
        return state;
    }
    if (state.MariaDb && assign.match(rest).hasMatch())
        return state;
    // MariaDB's BEGIN NOT ATOMIC ... END is a block, no transaction
    static const QRegularExpression block(QString::fromLatin1("^BEGIN\\s+NOT\\s+ATOMIC\\b"), QRegularExpression::CaseInsensitiveOption);
    if (starting.contains(word) && !block.match(rest).hasMatch())
    {
        state.Changed = false;
        state.Open = true;
        if (word == QLatin1String("LOCK"))
            state.Locked = true;
        return state;
    }
    if (word == QLatin1String("ROLLBACK") || word == QLatin1String("COMMIT"))
    {
        // ROLLBACK TO [SAVEPOINT] undoes what came after the savepoint and
        // ends nothing: the transaction and the changes before it stay
        static const QRegularExpression toSavepoint(QString::fromLatin1("^ROLLBACK\\s+(?:WORK\\s+)?TO\\b"), QRegularExpression::CaseInsensitiveOption);
        if (toSavepoint.match(rest).hasMatch())
        {
            state.Open = true;
            return state;
        }
        // AND CHAIN ends the transaction and opens the next one at once
        static const QRegularExpression chain(QString::fromLatin1("\\bAND\\s+CHAIN\\b"), QRegularExpression::CaseInsensitiveOption);
        if (chain.match(rest).hasMatch())
        {
            state.Changed = false;
            state.Open = true;
            return state;
        }
    }
    if (word == QLatin1String("UNLOCK"))
    {
        // UNLOCK TABLES commits only when LOCK TABLES had locked some
        if (!state.Locked)
        {
            state.Open = true;
            return state;
        }
        state.Locked = false;
    }
    if (word == QLatin1String("SET"))
    {
        // SET autocommit = 1 commits, when it was off; SET PASSWORD and SET
        // DEFAULT ROLE manage accounts, which commits too. Other SETs change
        // nothing. (Autocommit switched on in another spelling is seen in
        // what the session says of it after the statement.)
        static const QRegularExpression commits(QString::fromLatin1("^\\s*SET\\s+(?:((?:SESSION\\s+|@@(?:SESSION\\.)?)?AUTOCOMMIT\\s*(?:=|:=)\\s*(?:1|ON|TRUE)\\b)"
                                                                    "|PASSWORD\\b|DEFAULT\\s+ROLE\\b)"),
                                                QRegularExpression::CaseInsensitiveOption);
        if (const QRegularExpressionMatch found = commits.match(rest); found.hasMatch() && !(state.AutoCommit && found.hasCaptured(1)))
            state.Changed = state.Open = false;
        return state;
    }
    if (word == QLatin1String("CREATE") || word == QLatin1String("DROP"))
    {
        // a TEMPORARY table is made and dropped without the commit that
        // other DDL brings: what waits goes on waiting
        static const QRegularExpression temporary(QString::fromLatin1("^(?:CREATE(?:\\s+OR\\s+REPLACE)?|DROP)\\s+TEMPORARY\\b"),
                                                  QRegularExpression::CaseInsensitiveOption);
        if (temporary.match(rest).hasMatch())
        {
            state.Open = true;
            return state;
        }
    }
    state.Open = !ending.contains(word);
    if (changing.contains(word))
    {
        state.Changed = true;
        // what a routine, a block or a prepared statement commits is not seen here
        state.Unsure = word == QLatin1String("CALL") || word == QLatin1String("BEGIN") || word == QLatin1String("EXECUTE");
    }
    else if (word == "WITH")
    {
        // a WITH before an UPDATE or DELETE changes data, before a SELECT not
        static const QRegularExpression dml(QString::fromLatin1("\\b(UPDATE|DELETE)\\b"), QRegularExpression::CaseInsensitiveOption);
        if (dml.match(rest).hasMatch())
            state.Changed = true;
    }
    else if (ending.contains(word))
        state.Changed = false;
    return state;
}
}
