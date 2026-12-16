// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topgstatement.h"

#include <QtCore/QRegularExpression>

namespace
{
    bool wordChar(QChar c)
    {
        return c.isLetterOrNumber() || c == '_' || c == '$';
    }
}

QStringList toPgStatement::tokens(const QString &sql)
{
    QStringList found;
    const int size = sql.size();
    int i = 0;
    while (i < size)
    {
        const QChar c = sql.at(i);
        if (c.isSpace())
        {
            ++i;
            continue;
        }
        // comments: to the end of the line, or a block, which may hold blocks
        if (c == '-' && i + 1 < size && sql.at(i + 1) == '-')
        {
            while (i < size && sql.at(i) != '\n')
                ++i;
            continue;
        }
        if (c == '/' && i + 1 < size && sql.at(i + 1) == '*')
        {
            int depth = 1;
            i += 2;
            while (i < size && depth > 0)
            {
                if (sql.at(i) == '/' && i + 1 < size && sql.at(i + 1) == '*')
                {
                    ++depth;
                    i += 2;
                }
                else if (sql.at(i) == '*' && i + 1 < size && sql.at(i + 1) == '/')
                {
                    --depth;
                    i += 2;
                }
                else
                    ++i;
            }
            continue;
        }
        // a string; with E before it a backslash takes the next character with it
        if (c == '\'')
        {
            bool escapes = false;
            if (!found.isEmpty() && i > 0 && (sql.at(i - 1) == 'e' || sql.at(i - 1) == 'E') && found.last() == "E")
            {
                escapes = true;
                found.removeLast();
            }
            else if (!found.isEmpty() && i > 0 && wordChar(sql.at(i - 1))
                     && (found.last() == "B" || found.last() == "X" || found.last() == "N" || found.last() == "U&"))
                found.removeLast();
            ++i;
            while (i < size)
            {
                if (escapes && sql.at(i) == '\\' && i + 1 < size)
                    i += 2;
                else if (sql.at(i) == '\'' && i + 1 < size && sql.at(i + 1) == '\'')
                    i += 2;
                else if (sql.at(i) == '\'')
                    break;
                else
                    ++i;
            }
            ++i;
            continue;
        }
        // a quoted name: kept with its quotes, so it is no keyword
        if (c == '"')
        {
            const int from = i++;
            while (i < size)
            {
                if (sql.at(i) == '"' && i + 1 < size && sql.at(i + 1) == '"')
                    i += 2;
                else if (sql.at(i) == '"')
                    break;
                else
                    ++i;
            }
            ++i;
            found << sql.mid(from, i - from);
            continue;
        }
        // a dollar-quoted text: $$ ... $$ or $tag$ ... $tag$ ($1 is a parameter)
        if (c == '$' && (i == 0 || !wordChar(sql.at(i - 1))))
        {
            int end = i + 1;
            while (end < size && (sql.at(end).isLetterOrNumber() || sql.at(end) == '_'))
                ++end;
            if (end < size && sql.at(end) == '$' && (end == i + 1 || !sql.at(i + 1).isDigit()))
            {
                const QString tag = sql.mid(i, end - i + 1);
                const int close = sql.indexOf(tag, end + 1);
                i = close < 0 ? size : close + tag.size();
                continue;
            }
        }
        if (wordChar(c))
        {
            const int from = i;
            while (i < size && wordChar(sql.at(i)))
                ++i;
            found << sql.mid(from, i - from).toUpper();
            continue;
        }
        if (c == '(' || c == ')' || c == ',')
            found << QString(c);
        ++i;
    }
    return found;
}

QStringList toPgStatement::words(const QStringList &tokens)
{
    QStringList w;
    for (const QString &token : tokens)
        if (token != "(" && token != ")" && token != ",")
            w << token;
    return w;
}

bool toPgStatement::controls(const QStringList &w)
{
    static const QStringList control = {"BEGIN", "START", "COMMIT", "END", "ROLLBACK", "ABORT", "SAVEPOINT", "RELEASE"};
    return !w.isEmpty() && (control.contains(w.at(0)) || (w.at(0) == "PREPARE" && w.value(1) == "TRANSACTION"));
}

bool toPgStatement::outsideOnly(const QStringList &w)
{
    if (w.isEmpty())
        return false;
    const QString first = w.at(0), second = w.value(1);
    if (first == "VACUUM" || (first == "ALTER" && second == "SYSTEM") || (first == "DISCARD" && second == "ALL"))
        return true;
    if ((first == "CREATE" || first == "DROP") && (second == "DATABASE" || second == "TABLESPACE"))
        return true;
    if ((first == "CREATE" || first == "ALTER" || first == "DROP") && second == "SUBSCRIPTION")
        return true;
    return (first == "CREATE" || first == "DROP" || first == "REINDEX") && w.contains("CONCURRENTLY");
}

bool toPgStatement::definition(const QStringList &w)
{
    static const QStringList ddl = {"CREATE", "ALTER", "DROP", "TRUNCATE", "COMMENT", "GRANT", "REVOKE",
                                    "REINDEX", "CLUSTER", "SECURITY", "IMPORT"};
    return !w.isEmpty() && ddl.contains(w.at(0));
}

bool toPgStatement::explainRuns(const QStringList &tokens)
{
    // EXPLAIN ( option [value] [, ...] ) statement, or the old form
    // EXPLAIN [ANALYZE] [VERBOSE] statement
    const auto analyze = [](const QString &word) { return word == "ANALYZE" || word == "ANALYSE"; };
    if (tokens.value(0) != "EXPLAIN")
        return false;
    if (tokens.value(1) != "(")
        return analyze(tokens.value(1));
    for (int i = 2; i < tokens.size() && tokens.at(i) != ")"; ++i)
        if (analyze(tokens.at(i)) && (tokens.at(i - 1) == "(" || tokens.at(i - 1) == ","))
        {
            const QString value = tokens.value(i + 1);
            return value != "FALSE" && value != "OFF" && value != "0";
        }
    return false;
}

bool toPgStatement::readsOnly(const QStringList &tokens)
{
    const QStringList w = words(tokens);
    if (w.isEmpty())
        return true;
    const QString first = w.at(0);
    // SET and RESET of a session's setting (not SET TRANSACTION, SET LOCAL ...)
    if ((first == "SET" && w.value(1) != "TRANSACTION" && w.value(1) != "LOCAL" && w.value(1) != "CONSTRAINTS"
         && w.value(1) != "SESSION")
        || first == "RESET" || first == "SHOW")
        return true;
    if (first == "EXPLAIN")
        return !explainRuns(tokens);
    if (first == "SELECT" || first == "VALUES" || first == "TABLE" || first == "WITH")
    {
        static const QStringList writes = {"INSERT", "UPDATE", "DELETE", "MERGE", "INTO", "FOR"};
        for (const QString &word : w)
            if (writes.contains(word))
                return false;   // data-modifying WITH, SELECT INTO, FOR UPDATE/SHARE
        return true;
    }
    return false;
}

bool toPgStatement::withWrites(const QString &text, bool backticks)
{
    QString sql = text;
    if (backticks)
    {
        // a MySQL name in backticks is a name whatever it holds
        static const QRegularExpression name("`(?:[^`]|``)*`");
        static const QRegularExpression escaped("\\\\.", QRegularExpression::DotMatchesEverythingOption);
        sql.replace(escaped, QString());
        sql.replace(name, "\"n\"");
    }
    const QStringList tokens = toPgStatement::tokens(sql);
    const qsizetype size = tokens.size();
    const auto writes = [&tokens, size](qsizetype at)
    {
        if (at >= size)
            return false;
        const QString &word = tokens.at(at);
        return word == "INSERT" || word == "UPDATE" || word == "DELETE"
               || (word == "MERGE" && at + 1 < size && tokens.at(at + 1) == "INTO");
    };
    // past the bracket opened at `at`
    const auto past = [&tokens, size](qsizetype at)
    {
        int depth = 0;
        for (; at < size; ++at)
        {
            if (tokens.at(at) == "(")
                ++depth;
            else if (tokens.at(at) == ")" && --depth == 0)
                return at + 1;
        }
        return size;
    };
    if (size == 0 || tokens.first() != "WITH")
        return false;
    qsizetype at = 1;
    if (at < size && tokens.at(at) == "RECURSIVE")
        ++at;
    for (;;)
    {
        // name [(columns)] AS [[NOT] MATERIALIZED] (query)
        ++at;
        if (at < size && tokens.at(at) == "(")
            at = past(at);
        if (at >= size || tokens.at(at) != "AS")
            return false;
        ++at;
        if (at < size && tokens.at(at) == "NOT")
            ++at;
        if (at < size && tokens.at(at) == "MATERIALIZED")
            ++at;
        if (at >= size || tokens.at(at) != "(")
            return false;
        if (writes(at + 1))
            return true;
        at = past(at);
        // SEARCH and CYCLE clauses of a recursive query name columns only
        if (at < size && (tokens.at(at) == "SEARCH" || tokens.at(at) == "CYCLE"))
        {
            static const QStringList beforeName{"SEARCH", "CYCLE", "BY", "SET", "USING", "TO", "DEFAULT", ","};
            for (++at; at < size; ++at)
            {
                const QString &word = tokens.at(at);
                const bool name = beforeName.contains(tokens.at(at - 1));
                if (word == "," && at + 2 < size && (tokens.at(at + 2) == "AS" || tokens.at(at + 2) == "("))
                    break; // the next query of the WITH (a list of columns goes on with "," or SET)
                if (!name && (word == "(" || word == "SELECT" || word == "VALUES" || word == "TABLE" || writes(at)))
                    break;
            }
        }
        if (at >= size || tokens.at(at) != ",")
            break;
        ++at;
    }
    return writes(at);
}
