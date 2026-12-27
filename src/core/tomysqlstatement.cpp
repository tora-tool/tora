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

    // The names followed by "(" in a statement that reads, by its text
    QStringList called(const QString &all)
    {
        const QString rest = all.mid(putBefore(all));
        static const QRegularExpression reads(QString::fromLatin1("^(?:SELECT|SET|DO|WITH|VALUES|TABLE)\\b|^\\("));
        if (!reads.match(rest).hasMatch())
            return QStringList();
        // (a name in quotes is blanked to '' in this form of the text)
        static const QRegularExpression call(QString::fromLatin1("([A-Z_$][A-Z0-9_$]*|'')\\s*\\("));
        QStringList names;
        for (QRegularExpressionMatchIterator each = call.globalMatch(rest); each.hasNext();)
        {
            const QString name = each.next().captured(1);
            names << (name == QLatin1String("''") ? QString() : name);
        }
        return names;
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
    State either;
    for (const int reading : std::as_const(readings))
        for (const bool executable : std::as_const(comments))
        {
            const QString rest = toScriptSplit::bare(sql, toScriptSplit::MySql, executable, reading);
            const State each = withAutoCommit(rest, state, noteAs(rest, state));
            for (const QString &name : called(rest))
                if (!either.Called.contains(name))
                    either.Called << name;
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
    // commits for neither.
    static const QRegularExpression preload(QString::fromLatin1("^LOAD\\s+INDEX\\b"), QRegularExpression::CaseInsensitiveOption);
    if (!state.MariaDb && preload.match(rest).hasMatch())
    {
        state.Changed = state.Open = false;
        return state;
    }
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
