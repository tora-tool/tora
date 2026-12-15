// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tomysqlstatement.h"

#include "core/toscriptsplit.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

namespace
{
    toMySqlStatement::State noteAs(const QString &rest, toMySqlStatement::State state);
}

toMySqlStatement::State toMySqlStatement::note(const QString &sql, State state)
{
    // A comment the server may carry out (/*! ... */, /*M! ... */, with or
    // without a version) is text of the statement on one server and a plain
    // comment on another. Which it is here is not known, so the statement is
    // read both ways and whatever either reading leaves waiting or open
    // stays so: "SET /*!99999 autocommit = 1, */ @x = 1" commits on no
    // server of today, "ROLLBACK /*! TO SAVEPOINT s */" ends nothing on any.
    const State with = noteAs(toScriptSplit::bare(sql, toScriptSplit::MySql, true), state);
    if (!sql.contains(QLatin1String("/*!")) && !sql.contains(QLatin1String("/*M!")))
        return with;
    const State without = noteAs(toScriptSplit::bare(sql, toScriptSplit::MySql, false), state);
    State either;
    either.Changed = with.Changed || without.Changed;
    either.Open = with.Open || without.Open;
    either.Locked = with.Locked || without.Locked;
    either.Unsure = with.Unsure || without.Unsure;
    return either;
}

namespace
{
toMySqlStatement::State noteAs(const QString &rest, toMySqlStatement::State state)
{
    // `rest` is the statement without its comments and the contents of its
    // strings and quoted names: a comment between two words hid ROLLBACK ...
    // TO SAVEPOINT and CREATE ... TEMPORARY TABLE, and a word in a string
    // counted as one of the statement.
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
        // SET autocommit = 1 commits; SET PASSWORD and SET DEFAULT ROLE
        // manage accounts, which commits too. Other SETs change nothing.
        static const QRegularExpression commits(QString::fromLatin1("^\\s*SET\\s+(?:(?:SESSION\\s+|@@(?:SESSION\\.)?)?AUTOCOMMIT\\s*(?:=|:=)\\s*(?:1|ON|TRUE)\\b"
                                                                    "|PASSWORD\\b|DEFAULT\\s+ROLE\\b)"),
                                                QRegularExpression::CaseInsensitiveOption);
        if (commits.match(rest).hasMatch())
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
