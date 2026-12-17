// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topgstatement.h"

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
            const int opened = i;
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
            {
                // the value of an option, as the server reads one; any other text is left out
                const QString text = sql.mid(opened + 1, i - opened - 1).toUpper();
                if (text == "TRUE" || text == "ON")
                    found << "?TRUE";
                else if (text == "FALSE" || text == "OFF")
                    found << "?FALSE";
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
    // CONCURRENTLY where the statement has it, never as a name further on
    if (first == "CREATE")
        return (second == "INDEX" && w.value(2) == "CONCURRENTLY") || (second == "UNIQUE" && w.value(2) == "INDEX" && w.value(3) == "CONCURRENTLY");
    if (first == "DROP")
        return second == "INDEX" && w.value(2) == "CONCURRENTLY";
    if (first == "ALTER" && second == "DATABASE")
    {
        // ALTER DATABASE name SET TABLESPACE
        const qsizetype set = w.indexOf("SET");
        return set > 0 && w.value(set + 1) == "TABLESPACE";
    }
    if (first == "ALTER" && second == "TABLE")
    {
        // ALTER TABLE ... DETACH PARTITION name CONCURRENTLY
        const qsizetype detach = w.indexOf("DETACH");
        return detach > 0 && w.value(detach + 1) == "PARTITION" && w.indexOf("CONCURRENTLY", detach) > 0;
    }
    if (first == "REINDEX")
    {
        // REINDEX [(options)] INDEX | TABLE | SCHEMA | DATABASE | SYSTEM [CONCURRENTLY] name
        static const QStringList objects = {"INDEX", "TABLE", "SCHEMA", "DATABASE", "SYSTEM"};
        qsizetype object = 1;
        while (object < w.size() && !objects.contains(w.at(object)))
            ++object;
        if (object >= w.size())
            return false;
        if (w.at(object) == "SCHEMA" || w.at(object) == "DATABASE" || w.at(object) == "SYSTEM" || w.value(object + 1) == "CONCURRENTLY")
            return true;
        // the option, unless it is switched off; a value that is not read
        // is not taken for "on": the statement then runs in a transaction,
        // where the server refuses what cannot run there
        static const QStringList off = {"FALSE", "OFF", "0", "?FALSE", "?"};
        const qsizetype option = w.indexOf("CONCURRENTLY", 1);
        return option > 0 && option < object && !off.contains(w.value(option + 1));
    }
    // CLUSTER of every table, without a name
    if (first == "CLUSTER")
        return w.size() == 1 || (w.size() == 2 && second == "VERBOSE");
    return false;
}

bool toPgStatement::definition(const QStringList &w)
{
    static const QStringList ddl = {"CREATE", "ALTER", "DROP", "TRUNCATE", "COMMENT", "GRANT", "REVOKE",
                                    "REINDEX", "CLUSTER", "SECURITY", "IMPORT"};
    return !w.isEmpty() && ddl.contains(w.at(0));
}

bool toPgStatement::queryShaped(const QStringList &w)
{
    if (w.isEmpty())
        return true;
    const QString first = w.at(0);
    // SET and RESET of a session's setting (not SET TRANSACTION, SET LOCAL ...)
    if (first == "SET")
        return w.value(1) != "TRANSACTION" && w.value(1) != "LOCAL" && w.value(1) != "CONSTRAINTS" && w.value(1) != "SESSION";
    static const QStringList reads = {"SELECT", "VALUES", "TABLE", "WITH", "SHOW", "RESET", "EXPLAIN"};
    return reads.contains(first);
}
