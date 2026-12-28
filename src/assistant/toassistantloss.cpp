// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantloss.h"

#include "core/topgstatement.h"
#include "parsing/toscriptsplit.h"
#include "parsing/tosqltokens.h"
#include "parsing/tosqlwrites.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QScopedValueRollback>
#include <QtCore/QSet>

#include <algorithm>

using namespace toAssistantLoss;

namespace
{
    struct Words
    {
        Q_DECLARE_TR_FUNCTIONS(toAssistantLoss)
    };

    struct Token
    {
        QString text, up;      // up: in upper case, of a word that is code
        toSqlTokens::Kind kind = toSqlTokens::End;
        bool word = false;     // a word that is code
        int line = 1;
        qsizetype start = 0, end = 0;
    };

    // Tokens of a statement, comments left out. Past the end: an empty one
    struct Tokens
    {
        QString source;
        QList<Token> all;

        qsizetype size() const { return all.size(); }
        const Token &at(qsizetype i) const
        {
            static const Token none;
            return i >= 0 && i < all.size() ? all.at(i) : none;
        }
        QString up(qsizetype i) const { return at(i).up; }
        bool is(qsizetype i, const char *sign) const { return !at(i).word && at(i).kind == toSqlTokens::Code && at(i).text == QLatin1String(sign); }
        Tokens part(qsizetype from, qsizetype to) const
        {
            return { source, all.mid(from, std::max<qsizetype>(0, to - from)) };
        }
        QString text() const
        {
            return all.isEmpty() ? QString() : source.mid(all.first().start, all.last().end - all.first().start);
        }
        // the first word of these, outside brackets, from there on; -1 for none
        qsizetype find(const QSet<QString> &words, qsizetype from = 0) const
        {
            int depth = 0;
            for (qsizetype i = from; i < size(); ++i)
            {
                if (is(i, "("))
                    ++depth;
                else if (is(i, ")"))
                    --depth;
                else if (depth <= 0 && at(i).word && words.contains(up(i)))
                    return i;
            }
            return -1;
        }
        // behind the bracket that closes the one there
        qsizetype behind(qsizetype open) const
        {
            int depth = 0;
            for (qsizetype i = open; i < size(); ++i)
            {
                if (is(i, "("))
                    ++depth;
                else if (is(i, ")") && --depth <= 0)
                    return i + 1;
            }
            return size();
        }
    };

    toScriptSplit::Dialect splitDialect(toAssistantContext::Dialect dialect)
    {
        return dialect == toAssistantContext::MySql ? toScriptSplit::MySql
               : dialect == toAssistantContext::Postgres ? toScriptSplit::Postgres : toScriptSplit::Oracle;
    }

    Tokens cut(const QString &sql, toAssistantContext::Dialect dialect, int modes)
    {
        Tokens result;
        result.source = sql;
        toSqlTokens::Reader reader(sql, splitDialect(dialect), modes);
        int line = 1;
        qsizetype counted = 0;
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
        {
            line += int(QStringView(sql).mid(counted, token.start - counted).count(QLatin1Char('\n')));
            counted = token.start;
            if (token.kind == toSqlTokens::Blank || token.kind == toSqlTokens::Comment || token.kind == toSqlTokens::OpenComment)
                continue;
            if (token.kind == toSqlTokens::Executable || token.kind == toSqlTokens::OpenExecutable)
            {
                // /*!80000 DROP ... */: the server may carry it out
                qsizetype from = token.start + 2, to = token.kind == toSqlTokens::Executable ? token.end - 2 : token.end;
                while (from < to && (sql.at(from) == QLatin1Char('M') || sql.at(from) == QLatin1Char('m') || sql.at(from) == QLatin1Char('!')))
                    ++from;
                while (from < to && sql.at(from).isDigit())
                    ++from;
                for (Token inner : cut(sql.mid(from, to - from), dialect, modes).all)
                {
                    inner.line = line;
                    inner.start = token.start;
                    inner.end = token.end;
                    result.all << inner;
                }
                continue;
            }
            Token one;
            one.text = sql.mid(token.start, token.end - token.start);
            one.kind = token.kind;
            one.line = line;
            one.start = token.start;
            one.end = token.end;
            const QChar first = one.text.at(0);
            one.word = token.kind == toSqlTokens::Code && (first.isLetter() || first == QLatin1Char('_') || first.isSurrogate());
            if (one.word)
                one.up = one.text.toUpper();
            result.all << one;
        }
        // what ends the statement is no part of it
        while (!result.all.isEmpty() && (result.is(result.size() - 1, ";") || result.is(result.size() - 1, "/")))
            result.all.removeLast();
        return result;
    }

    // What a text in quotes says
    QString decoded(const QString &text, toAssistantContext::Dialect dialect, int modes)
    {
        QString rest = text;
        if (dialect == toAssistantContext::Oracle)
        {
            if (rest.startsWith(QLatin1Char('N'), Qt::CaseInsensitive))
                rest = rest.mid(1);
            if (rest.startsWith(QLatin1Char('Q'), Qt::CaseInsensitive))
                // q'[ ... ]'
                return rest.size() >= 5 ? rest.mid(3, rest.size() - 5) : QString();
        }
        const QChar quote = rest.isEmpty() ? QChar() : rest.at(0);
        const bool escapes = dialect == toAssistantContext::MySql && !(modes & toScriptSplit::NoBackslashEscapes);
        QString said;
        for (qsizetype i = 1; i + 1 < rest.size(); ++i)
        {
            QChar c = rest.at(i);
            if (c == quote)
                ++i;           // written twice
            else if (escapes && c == QLatin1Char('\\') && i + 2 < rest.size())
            {
                c = rest.at(++i);
                if (c == QLatin1Char('n') || c == QLatin1Char('r') || c == QLatin1Char('t'))
                    c = QLatin1Char(' ');
            }
            said += c;
        }
        return said;
    }

    // Reads one statement after the other, as a session gets them
    class Scanner
    {
        public:
            Scanner(const Session &session, int modes)
                : m_dialect(session.dialect), m_mariaDb(session.mariaDb), m_modes(modes)
            {
            }

            Part part(const QString &sql)
            {
                Part result;
                result.schema = m_schema;
                const toAssistantTools::TextModes reading(m_modes);
                const Tokens tokens = cut(sql, m_dialect, m_modes);
                if (commits(tokens))
                    result.commits = start(tokens);
                m_nested = false;
                m_block = false;
                m_line = 0;
                statement(tokens, result);
                if (m_dialect == toAssistantContext::MySql)
                    m_modes = toScriptSplit::textModesAfter(sql, m_modes);
                return result;
            }

        private:
            const toAssistantContext::Dialect m_dialect;
            const bool m_mariaDb;
            int m_modes;
            QString m_schema;                   // MySQL: the last USE
            QHash<QString, QString> m_prepared; // MySQL: by name; null: put together at run time
            bool m_nested = false;              // in dynamic SQL
            bool m_block = false;               // in a block
            bool m_job = false;                 // in the text of a job
            int m_line = 0;                     // of the dynamic SQL

            bool mysql() const { return m_dialect == toAssistantContext::MySql; }
            bool pg() const { return m_dialect == toAssistantContext::Postgres; }
            bool oracle() const { return m_dialect == toAssistantContext::Oracle; }

            // the database commits what was done before it
            bool commits(const Tokens &t) const
            {
                if (pg())
                    return false;
                for (qsizetype i = 1; i < 4 && i < t.size(); ++i)
                    if (t.up(i) == "TEMPORARY" && mysql())
                        return false;
                return toAssistantTools::commitsAtOnce(t.text(), m_dialect);
            }

            // how a statement begins, for a list
            static QString start(const Tokens &t)
            {
                qsizetype to = 0;
                while (to < t.size() && to < 6 && !t.is(to, "(") && !(to > 1 && (t.up(to) == "AS" || t.up(to) == "ON")))
                    ++to;
                return t.part(0, to).text().simplified().left(80);
            }

            bool nameAt(const Tokens &t, qsizetype i) const
            {
                return t.at(i).word || t.at(i).kind == toSqlTokens::Name
                       || (t.at(i).kind == toSqlTokens::Text && mysql() && (m_modes & toScriptSplit::AnsiQuotes));
            }

            // schema.name from there on; moves behind it
            bool name(const Tokens &t, qsizetype &i, Name &found) const
            {
                if (!nameAt(t, i))
                    return false;
                QStringList parts, shown;
                for (;;)
                {
                    const Token &one = t.at(i);
                    QString plain = one.text;
                    if (one.word)
                        plain = oracle() ? one.up : pg() ? one.text.toLower() : one.text;
                    else if (plain.size() >= 2)
                    {
                        const QChar quote = plain.at(0);
                        plain = plain.mid(1, plain.size() - 2).replace(QString(2, quote), QString(quote));
                    }
                    parts << plain;
                    shown << (one.word ? one.text : plain);
                    ++i;
                    if (!t.is(i, ".") || !nameAt(t, i + 1))
                        break;
                    ++i;
                }
                found.name = parts.takeLast();
                found.schema = parts.isEmpty() ? QString() : parts.last();
                found.shown = shown.join(QLatin1Char('.'));
                return true;
            }

            // a, b, c; a list of arguments behind a name is passed over
            QList<Name> names(const Tokens &t, qsizetype &i) const
            {
                QList<Name> all;
                for (;;)
                {
                    if (t.up(i) == "ONLY")
                        ++i;
                    const bool inBrackets = t.is(i, "(");
                    if (inBrackets)
                        ++i;
                    Name one;
                    if (!name(t, i, one))
                        break;
                    all << one;
                    if (inBrackets && t.is(i, ")"))
                        ++i;
                    else if (t.is(i, "("))
                        i = t.behind(i);
                    if (t.is(i, "*"))
                        ++i;
                    if (!t.is(i, ","))
                        break;
                    ++i;
                }
                return all;
            }

            static QString joined(const QList<Name> &names)
            {
                QStringList all;
                for (const Name &one : names)
                    all << one.shown;
                return all.join(QStringLiteral(", "));
            }

            // IF EXISTS, IF NOT EXISTS
            static void passIf(const Tokens &t, qsizetype &i)
            {
                if (t.up(i) != "IF")
                    return;
                ++i;
                if (t.up(i) == "NOT")
                    ++i;
                if (t.up(i) == "EXISTS")
                    ++i;
            }

            Act &add(Part &part, Act::Kind kind, int rank, const QString &says, const Tokens &t) const
            {
                Act act;
                act.kind = kind;
                act.rank = rank;
                act.says = says;
                act.brief = t.text().simplified();
                act.later = m_job;
                part.acts << act;
                return part.acts.last();
            }

            void statement(const Tokens &given, Part &part)
            {
                qsizetype open = 0;
                while (given.is(open, "("))
                    ++open;
                const Tokens t = given.part(open, given.size());
                const QString first = t.up(0), second = t.up(1);
                static const QSet<QString> writes { "INSERT", "UPDATE", "DELETE", "MERGE", "REPLACE" };

                if (first == "SET" && second == "STATEMENT" && mysql())
                {
                    // MariaDB: SET STATEMENT max_statement_time = 1 FOR DELETE ...
                    const qsizetype from = t.find({ "FOR" });
                    if (from > 0)
                        statement(t.part(from + 1, t.size()), part);
                    return;
                }
                if (first == "EXPLAIN" || first == "DESCRIBE" || first == "DESC" || (first == "ANALYZE" && mysql()))
                {
                    // it runs what it explains only with ANALYZE
                    bool runs = first == "ANALYZE";
                    for (qsizetype i = 1; i < 6 && !oracle(); ++i)
                        runs = runs || t.up(i) == "ANALYZE" || t.up(i) == "ANALYSE";
                    const qsizetype from = runs ? t.find(writes + QSet<QString> { "WITH", "SELECT", "TABLE" }, 1) : -1;
                    if (from > 0 && t.up(from) != "SELECT" && t.up(from) != "TABLE")
                        statement(t.part(from, t.size()), part);
                    return;
                }
                if (first == "BEGIN" || first == "DECLARE" || t.is(0, "<") || (first == "WITH" && (second == "FUNCTION" || second == "PROCEDURE")))
                {
                    // (PostgreSQL has its blocks in a text, and what they do waits for Commit)
                    if (!pg())
                        block(t, part);
                    return;
                }
                if (first == "WITH")
                {
                    const qsizetype from = t.find(writes, 1);
                    // PostgreSQL: a query of the WITH that writes
                    for (qsizetype i = 1; pg() && i < t.size(); ++i)
                        if (t.is(i, "(") && writes.contains(t.up(i + 1)))
                            statement(t.part(i + 1, t.behind(i) - 1), part);
                    if (from > 0)
                        statement(t.part(from, t.size()), part);
                    return;
                }
                if (first == "DROP")
                    return drop(t, part);
                if (first == "TRUNCATE")
                    return truncate(t, part);
                if (first == "PURGE")
                    return purge(t, part);
                if (first == "ALTER")
                    return alter(t, part);
                if (first == "CREATE")
                    return create(t, part);
                if (first == "UPDATE")
                    return update(t, part);
                if (first == "DELETE")
                    return erase(t, part);
                if (first == "MERGE" || first == "REPLACE" || first == "INSERT")
                    return put(t, part);
                if (first == "LOAD" && mysql())
                    return load(t, part);
                if (first == "KILL" && mysql())
                    return kill(t, part);
                if (first == "RESET" && mysql())
                    return reset(t, part);
                if (first == "FLASHBACK" && oracle())
                    return flashback(t, part);
                if (first == "COPY" && pg())
                    return copy(t, part);
                if (first == "USE" && mysql())
                {
                    Name schema;
                    qsizetype i = 1;
                    if (name(t, i, schema))
                        m_schema = schema.name;
                    return;
                }
                if (first == "PREPARE" && mysql())
                {
                    const qsizetype from = t.find({ "FROM" });
                    QString whole, prefix;
                    if (from > 1)
                        m_prepared.insert(t.at(1).text.toUpper(), literal(t.part(from + 1, t.size()), whole, prefix) ? whole : QString());
                    return;
                }
                if (first == "EXECUTE" && second == "IMMEDIATE")
                {
                    static const QSet<QString> ends { "INTO", "USING", "RETURNING", "RETURN", "BULK" };
                    const qsizetype to = t.find(ends, 2);
                    dynamic(t.part(2, to < 0 ? t.size() : to), QStringLiteral("EXECUTE IMMEDIATE"), t.at(0).line, part);
                    return;
                }
                if (first == "EXECUTE" && mysql())
                {
                    const QString named = m_prepared.value(t.at(1).text.toUpper());
                    if (named.isNull())
                        unreadable(QString(), start(t), t.at(0).line, part);
                    else
                        inner(named, t.at(0).line, part);
                    return;
                }
                if (!pg())
                    calls(t, part);
            }

            // ---- blocks

            void block(const Tokens &t, Part &part)
            {
                // a statement of a block has other ones around it, whatever text holds it
                const bool before = m_block;
                m_block = true;
                part.block = true;
                static const QSet<QString> opens { "BEGIN", "THEN", "ELSE", "LOOP", "DO", "REPEAT", "ATOMIC", "IS", "AS" };
                // PL/SQL has DML of its own and everything else as dynamic SQL
                static const QSet<QString> plsql { "UPDATE", "DELETE", "MERGE", "INSERT", "EXECUTE" };
                static const QSet<QString> server { "UPDATE", "DELETE", "MERGE", "INSERT", "REPLACE", "LOAD", "WITH", "DROP", "TRUNCATE", "ALTER",
                                                    "CREATE", "RENAME", "GRANT", "REVOKE", "KILL", "PREPARE", "EXECUTE", "PURGE", "USE", "ANALYZE", "RESET" };
                const QSet<QString> &verbs = oracle() ? plsql : server;
                int depth = 0;
                for (qsizetype i = 0; i < t.size(); ++i)
                {
                    if (t.is(i, "("))
                        ++depth;
                    else if (t.is(i, ")"))
                        --depth;
                    if (depth > 0 || !t.at(i).word)
                        continue;
                    const bool begins = i == 0 || t.is(i - 1, ";") || (t.at(i - 1).word && opens.contains(t.up(i - 1)))
                                        || (t.is(i - 1, ">") && t.is(i - 2, ">")) || t.is(i - 1, ":");
                    if (!begins)
                        continue;
                    qsizetype from = i, to = i;
                    for (int in = 0; to < t.size() && !(in <= 0 && t.is(to, ";")); ++to)
                        in += t.is(to, "(") ? 1 : t.is(to, ")") ? -1 : 0;
                    // FORALL i IN 1 .. n UPDATE; DECLARE ... HANDLER FOR SQLEXCEPTION DELETE
                    if (t.up(i) == "FORALL" || (t.up(i) == "DECLARE" && t.part(i, to).find({ "HANDLER" }) > 0))
                        from = t.part(0, to).find(verbs, i + 1);
                    if (from < 0 || !verbs.contains(t.up(from)))
                        continue;
                    // a function of that name in an expression, or a call
                    if (t.is(from + 1, "(") && t.up(from) != "UPDATE" && t.up(from) != "DELETE" && t.up(from) != "WITH")
                        continue;
                    if (t.is(from + 1, ".") || t.is(from + 1, ":=") || t.is(from + 1, "=") || t.is(from + 1, ";"))
                        continue;
                    const Tokens one = t.part(from, to);
                    if (mysql() && commits(one) && part.commits.isEmpty())
                        part.commits = start(one);
                    statement(one, part);
                }
                if (oracle())
                    calls(t, part);
                m_block = before;
            }

            // ---- dynamic SQL

            // Texts in quotes and nothing else, put together. prefix: what they say up to the first other thing
            bool literal(const Tokens &t, QString &whole, QString &prefix) const
            {
                bool all = t.size() > 0, leading = true;
                for (qsizetype i = 0; i < t.size(); ++i)
                {
                    if (t.at(i).kind == toSqlTokens::Text)
                    {
                        const QString said = decoded(t.at(i).text, m_dialect, m_modes);
                        whole += said;
                        if (leading)
                            prefix += said;
                    }
                    else if (t.is(i, "(") || t.is(i, ")") || (oracle() && (t.is(i, "|") || t.is(i, "||"))))
                        continue;
                    else if (mysql() && i == 0 && t.up(0) == "CONCAT")
                        all = false; // its first text is how the statement begins
                    else if (mysql() && t.is(i, ",") && t.up(0) == "CONCAT")
                        continue;
                    else
                        all = leading = false;
                }
                return all && !whole.trimmed().isEmpty();
            }

            void dynamic(const Tokens &expression, const QString &how, int line, Part &part)
            {
                QString whole, prefix;
                if (literal(expression, whole, prefix))
                    inner(whole, line, part);
                else
                    unreadable(prefix, how, line, part);
            }

            void inner(const QString &sql, int line, Part &part)
            {
                const Tokens t = cut(sql, m_dialect, m_modes);
                const bool nested = m_nested;
                const int before = m_line;
                if (!nested)
                    m_line = line;
                m_nested = true;
                if (commits(t) && part.commits.isEmpty())
                    part.commits = start(t);
                statement(t, part);
                m_nested = nested;
                m_line = before;
            }

            void unreadable(const QString &prefix, const QString &how, int line, Part &part)
            {
                // The words it begins with, as far as they are complete
                const Tokens t = cut(prefix, m_dialect, m_modes);
                const auto known = [&](qsizetype i) { return t.at(i).word && t.at(i).end < prefix.size() ? t.up(i) : QString(); };
                const QString first = known(0), second = known(1);
                static const QSet<QString> defines { "GRANT", "REVOKE", "COMMENT", "ANALYZE" };
                const bool creates = first == "CREATE" && !second.isEmpty() && second != "OR";
                if (defines.contains(first) || creates)
                {
                    if (!(creates && second == "TEMPORARY") && part.commits.isEmpty())
                        part.commits = first + " " + second;
                    return;
                }
                if (first == "SELECT" || (first == "ALTER" && second == "SESSION") || (first == "INSERT" && oracle()))
                    return;
                if (oracle() && (first == "UPDATE" || first == "DELETE" || first == "MERGE"))
                {
                    // it waits for Commit, whatever the table
                    Act &act = add(part, Act::Changes, 2, first == "DELETE" ? Words::tr("This deletes rows.") : Words::tr("This changes rows."), t);
                    act.brief = first;
                    return;
                }
                const bool removes = first == "DROP" || first == "TRUNCATE" || first == "PURGE";
                const QString begins = first.isEmpty() ? QString() : (first + " " + second).trimmed();
                Act &act = add(part, Act::Unreadable, removes ? 0 : 1, QString(), t);
                act.whole = !m_block;
                if (m_block)
                {
                    act.says = Words::tr("This block builds a statement while it runs (%1, line %2), and TOra cannot read it beforehand. "
                                         "It may remove or change data for good.").arg(how).arg(m_nested ? m_line : line);
                    act.brief = Words::tr("a block with dynamic SQL that TOra cannot read");
                }
                else
                {
                    act.says = Words::tr("This runs a statement that TOra cannot read beforehand. It may remove or change data for good.");
                    act.brief = Words::tr("%1, which TOra cannot read").arg(how);
                }
                if (!begins.isEmpty())
                {
                    act.says += " " + Words::tr("It begins with %1.").arg(begins);
                    act.brief += " " + Words::tr("(it begins with %1)").arg(begins);
                }
            }

            // A name as the dictionary has it: a word in capitals, one in quotes as it is written
            static QString called(const Tokens &t, qsizetype i)
            {
                const Token &one = t.at(i);
                if (one.word)
                    return one.up;
                return one.kind == toSqlTokens::Name && one.text.size() > 2 ? one.text.mid(1, one.text.size() - 2) : QString();
            }

            // The arguments of a call, the bracket at open: from and to of each, and the name it is given by
            struct Argument
            {
                QString name;
                qsizetype from = 0, to = 0;
            };
            static QList<Argument> arguments(const Tokens &t, qsizetype open)
            {
                QList<Argument> all;
                const qsizetype end = t.behind(open) - 1;
                qsizetype from = open + 1;
                int depth = 0;
                for (qsizetype i = from; i <= end; ++i)
                {
                    if (i < end)
                    {
                        depth += t.is(i, "(") ? 1 : t.is(i, ")") ? -1 : 0;
                        if (depth > 0 || !t.is(i, ","))
                            continue;
                    }
                    Argument one;
                    one.from = from;
                    one.to = i;
                    // name => value
                    const qsizetype gives = t.is(from + 1, "=>") ? 2 : t.is(from + 1, "=") && t.is(from + 2, ">") ? 3 : 0;
                    if (gives && !called(t, from).isEmpty())
                    {
                        one.name = called(t, from);
                        one.from = from + gives;
                    }
                    if (one.to > one.from)
                        all << one;
                    from = i + 1;
                }
                return all;
            }
            // the one of that name, or at that place where none before it is given by name; -1 for none
            static qsizetype argument(const QList<Argument> &all, const QString &name, qsizetype place)
            {
                for (qsizetype i = 0; i < all.size(); ++i)
                    if (all.at(i).name == name)
                        return i;
                for (qsizetype i = 0; i <= place && i < all.size(); ++i)
                    if (!all.at(i).name.isEmpty())
                        return -1;
                return place < all.size() ? place : -1;
            }

            // Oracle's packages that run a text, at once or as a job
            void calls(const Tokens &t, Part &part)
            {
                if (!oracle())
                    return;
                for (qsizetype i = 0; i + 3 < t.size(); ++i)
                {
                    if (!t.is(i + 1, ".") || !t.is(i + 3, "("))
                        continue;
                    const QString package = called(t, i), routine = called(t, i + 2);
                    const QString how = package + "." + routine;
                    const QList<Argument> all = arguments(t, i + 3);
                    const auto given = [&](qsizetype at) { return t.part(all.at(at).from, all.at(at).to); };
                    qsizetype text = -1;
                    if ((package == "DBMS_SQL" || package == "DBMS_SYS_SQL") && (routine == "PARSE" || routine == "PARSE_AS_USER"))
                        text = argument(all, "STATEMENT", 1);
                    else if (package == "DBMS_UTILITY" && routine == "EXEC_DDL_STATEMENT")
                        text = argument(all, "PARSE_STRING", 0);
                    if (text >= 0)
                    {
                        dynamic(given(text), how, t.at(i).line, part);
                        continue;
                    }
                    // A job runs its text later, in a session of its own, and commits there
                    QString type;
                    bool typed = true;
                    if (package == "DBMS_JOB" && (routine == "SUBMIT" || routine == "CHANGE" || routine == "WHAT"))
                        text = argument(all, "WHAT", 1);
                    else if (package == "DBMS_SCHEDULER" && (routine == "CREATE_JOB" || routine == "CREATE_PROGRAM"))
                    {
                        const bool job = routine == "CREATE_JOB";
                        static const QSet<QString> types { "PLSQL_BLOCK", "STORED_PROCEDURE", "EXECUTABLE", "SQL_SCRIPT", "EXTERNAL_SCRIPT", "BACKUP_SCRIPT" };
                        // (the job is made, and what waited in the session is committed with it)
                        if (part.commits.isEmpty())
                            part.commits = how;
                        qsizetype kind = argument(all, job ? "JOB_TYPE" : "PROGRAM_TYPE", 1);
                        text = argument(all, job ? "JOB_ACTION" : "PROGRAM_ACTION", 2);
                        const auto typeAt = [&](qsizetype at, bool &read)
                        {
                            QString whole, prefix;
                            read = at >= 0 && literal(given(at), whole, prefix);
                            return read ? whole.trimmed().toUpper() : QString();
                        };
                        type = typeAt(kind, typed);
                        // by place: a job of a program has no text; one of a schedule has it one further on
                        if (job && typed && !types.contains(type) && all.value(kind).name.isEmpty())
                        {
                            bool next = false;
                            const QString further = typeAt(kind + 1 < all.size() && all.at(kind + 1).name.isEmpty() ? kind + 1 : -1, next);
                            if (!types.contains(further))
                                continue;
                            type = further;
                            text = kind + 2 < all.size() ? kind + 2 : -1;
                        }
                        if (kind < 0 && text < 0)
                            continue;
                    }
                    else
                        continue;
                    const QScopedValueRollback<bool> job(m_job, true);
                    static const QSet<QString> programs { "EXECUTABLE", "EXTERNAL_SCRIPT", "BACKUP_SCRIPT" };
                    QString whole, prefix;
                    if (programs.contains(type))
                    {
                        Act &act = add(part, Act::Beyond, 1, Words::tr("This makes a job that runs a program or a script on the database server. "
                                                                         "TOra cannot tell what it does, and no rollback undoes it."), t);
                        act.brief = Words::tr("%1 of a program on the server").arg(how);
                    }
                    else if (type == "STORED_PROCEDURE")
                        continue;      // a call like another: what the procedure does is not in this text
                    else if (text < 0 || !typed || !literal(given(text), whole, prefix))
                        unreadable(text < 0 ? QString() : prefix, how, t.at(i).line, part);
                    else
                    {
                        // a text that is one name calls a procedure
                        const Tokens what = cut(whole, m_dialect, m_modes);
                        bool name = what.size() > 0;
                        for (qsizetype w = 0; w < what.size(); ++w)
                            name = name && (w % 2 ? what.is(w, ".") : !called(what, w).isEmpty());
                        if (!name)
                            inner(whole, t.at(i).line, part);
                    }
                }
            }

            // ---- what removes

            void drop(const Tokens &t, Part &part)
            {
                static const QStringList longer
                {
                    "MATERIALIZED VIEW LOG ON", "MATERIALIZED VIEW", "MATERIALIZED ZONEMAP", "PUBLIC DATABASE LINK", "DATABASE LINK", "PLUGGABLE DATABASE",
                    "PACKAGE BODY", "TYPE BODY", "PUBLIC SYNONYM", "FOREIGN TABLE", "FOREIGN DATA WRAPPER", "TEMPORARY TABLE", "TEMPORARY SEQUENCE",
                    "EVENT TRIGGER", "OWNED BY", "USER MAPPING FOR", "ACCESS METHOD", "OPERATOR CLASS", "OPERATOR FAMILY", "TEXT SEARCH CONFIGURATION",
                    "TEXT SEARCH DICTIONARY", "TEXT SEARCH PARSER", "TEXT SEARCH TEMPLATE", "JAVA SOURCE", "JAVA CLASS", "JAVA RESOURCE",
                    "RESTORE POINT", "FLASHBACK ARCHIVE", "RESOURCE GROUP", "LOGFILE GROUP", "UNDO TABLESPACE", "SPATIAL REFERENCE SYSTEM",
                    "PROCEDURAL LANGUAGE", "PROPERTY GRAPH"
                };
                QString type = t.up(1);
                qsizetype i = 2;
                for (const QString &each : longer)
                {
                    const QStringList words = each.split(QLatin1Char(' '));
                    bool same = true;
                    for (qsizetype w = 0; same && w < words.size(); ++w)
                        same = t.up(1 + w) == words.at(w);
                    if (same)
                    {
                        type = each;
                        i = 1 + words.size();
                        break;
                    }
                }
                // DROP PREPARE lets go of a prepared statement
                if (type == "PREPARE")
                    return;
                if (t.up(i) == "CONCURRENTLY")
                    ++i;
                passIf(t, i);
                const QList<Name> all = names(t, i);
                const QString what = type.toLower();
                static const QSet<QString> holds { "DATABASE", "SCHEMA", "PLUGGABLE DATABASE" };
                QString says;
                if (type == "DATABASE" && all.isEmpty())
                    says = Words::tr("This removes the database and everything in it.");
                else if (all.isEmpty())
                    says = Words::tr("This removes what it names.");
                else if (type == "TABLE" || type == "FOREIGN TABLE" || type == "TEMPORARY TABLE")
                    says = all.size() > 1 ? Words::tr("This removes the tables %1 and their rows.").arg(joined(all))
                           : Words::tr("This removes the table %1 and its rows.").arg(joined(all));
                else if (type == "OWNED BY")
                    says = Words::tr("This removes everything %1 owns in this database.").arg(joined(all));
                else if (holds.contains(type) || (type == "USER" && oracle() && t.find({ "CASCADE" }, i) > 0) || (type == "TABLESPACE" && t.find({ "INCLUDING" }, i) > 0))
                    says = Words::tr("This removes the %1 %2 and everything in it.").arg(what, joined(all));
                else
                    says = Words::tr("This removes the %1 %2.").arg(what, joined(all));
                Act &act = add(part, Act::Removes, 0, says, t);
                act.atOnce = type.startsWith("TEMPORARY") && mysql();
                act.outside = outside(t);
            }

            bool outside(const Tokens &t) const
            {
                return pg() && toPgStatement::outsideOnly(toSqlWrites::postgresWords(t.text()));
            }

            void truncate(const Tokens &t, Part &part)
            {
                qsizetype i = 1;
                if (t.up(i) == "TABLE" || t.up(i) == "CLUSTER")
                    ++i;
                passIf(t, i);
                const QList<Name> all = names(t, i);
                add(part, Act::Removes, 0, Words::tr("This removes all rows of %1.").arg(joined(all)), t);
            }

            void purge(const Tokens &t, Part &part)
            {
                qsizetype i = 2;
                Name one;
                const QString what = t.up(1);
                QString says;
                if (!oracle())
                    says = Words::tr("This removes logs of the server.");
                else if ((what == "TABLE" || what == "INDEX") && name(t, i, one))
                    says = Words::tr("This removes the %1 %2 from the recycle bin.").arg(what.toLower(), one.shown);
                else if (what == "TABLESPACE" && name(t, i, one))
                    says = Words::tr("This removes everything of the tablespace %1 from the recycle bin.").arg(one.shown);
                else
                    says = Words::tr("This empties the recycle bin.");
                add(part, Act::Removes, 0, says, t);
            }

            // ---- ALTER

            // the name of a column, or a list of them in brackets
            QList<Name> columns(const Tokens &t, qsizetype &i) const
            {
                QList<Name> all;
                const bool list = t.is(i, "(");
                if (list)
                    ++i;
                Name one;
                while (name(t, i, one))
                {
                    all << one;
                    if (!list || !t.is(i, ","))
                        break;
                    ++i;
                }
                if (list && t.is(i, ")"))
                    ++i;
                return all;
            }

            void alter(const Tokens &t, Part &part)
            {
                qsizetype i = 1;
                bool ignore = false;
                while (t.up(i) == "ONLINE" || t.up(i) == "IGNORE" || t.up(i) == "FOREIGN" || t.up(i) == "PLUGGABLE" || t.up(i) == "MATERIALIZED")
                    ignore = t.up(i++) == "IGNORE" || ignore;
                // MySQL: ALTER ALGORITHM = MERGE DEFINER = ... VIEW v AS, ALTER DEFINER = ... EVENT e DO
                if (mysql())
                {
                    const qsizetype kind = t.find({ "TABLE", "VIEW", "EVENT", "PROCEDURE", "FUNCTION", "DATABASE", "SCHEMA", "TABLESPACE", "USER", "SERVER", "INSTANCE" }, i);
                    if (kind > 0)
                        i = kind;
                }
                const QString type = t.up(i++);
                if (type == "SYSTEM" && oracle())
                {
                    if ((t.up(i) == "KILL" || t.up(i) == "DISCONNECT") && t.up(i + 1) == "SESSION")
                        add(part, Act::Ends, 2, Words::tr("This ends session %1. Its work that is not committed is rolled back.")
                            .arg(decoded(t.at(i + 2).text, m_dialect, m_modes)), t);
                    return;
                }
                if (type == "SESSION")
                    return;
                passIf(t, i);
                if (t.up(i) == "ONLY")
                    ++i;
                Name object;
                name(t, i, object);
                if (t.is(i, "*"))
                    ++i;
                if (mysql() && ((type == "VIEW" && t.find({ "AS" }, i) > 0) || (type == "EVENT" && t.find({ "DO" }, i) > 0)))
                {
                    replaces(type, object, t, part);
                    return;
                }
                // named in a list by its own clause, which may stand far behind in the statement
                const QString before = t.part(0, i).text().simplified() + QLatin1Char(' ');
                const auto removes = [&](const QString &says, qsizetype from, qsizetype to)
                {
                    add(part, Act::Removes, 0, says, t).brief = before + t.part(from, to).text().simplified();
                };
                const auto cuts = [&](const QString &column, qsizetype from, qsizetype to)
                {
                    add(part, Act::Removes, 2, Words::tr("This changes the type of %1 in %2. Values that do not fit may be shortened or rounded.")
                        .arg(column, object.shown), t).brief = before + t.part(from, to).text().simplified();
                };
                if (type == "TABLESPACE" || type == "DATABASE" || type == "DISKGROUP")
                {
                    if (t.find({ "DROP" }, i) > 0)
                        removes(Words::tr("This removes files of the database."), i, t.size());
                    return;
                }
                const bool table = type == "TABLE";
                if (table && ignore)
                    removes(Words::tr("ALTER IGNORE removes rows of %1 that a unique key has twice, and shortens values that do not fit.").arg(object.shown), i, i);

                int depth = 0;
                for (; i < t.size(); ++i)
                {
                    if (t.is(i, "("))
                        ++depth;
                    else if (t.is(i, ")"))
                        --depth;
                    if (depth > 0 || !t.at(i).word)
                        continue;
                    const QString word = t.up(i), next = t.up(i + 1);
                    static const QSet<QString> partitions { "PARTITION", "PARTITIONS", "SUBPARTITION", "SUBPARTITIONS" };
                    if ((word == "DROP" || word == "TRUNCATE") && partitions.contains(next))
                    {
                        qsizetype at = i + 2;
                        passIf(t, at);
                        // FOR (value) and ALL name no partition
                        const bool named = t.up(at) != "FOR" && t.up(at) != "ALL";
                        const QString what = next.startsWith("SUB") ? Words::tr("subpartition") : Words::tr("partition");
                        const QList<Name> which = named ? names(t, at) : QList<Name>();
                        if (word == "DROP")
                            removes(which.isEmpty() ? Words::tr("This removes a %1 of %2, with its rows.").arg(what, object.shown)
                                    : Words::tr("This removes the %1 %2 of %3, with its rows.").arg(what, joined(which), object.shown), i, std::max(at, i + 2));
                        else if (t.up(i + 2) == "ALL")
                            removes(Words::tr("This removes all rows of %1.").arg(object.shown), i, i + 3);
                        else
                            removes(which.isEmpty() ? Words::tr("This removes all rows of a %1 of %2.").arg(what, object.shown)
                                    : Words::tr("This removes all rows of the %1 %2 of %3.").arg(what, joined(which), object.shown), i, std::max(at, i + 2));
                        i = std::max(i + 1, at - 1);
                        continue;
                    }
                    if (word == "DROP" && type == "TYPE" && next == "ATTRIBUTE")
                    {
                        qsizetype at = i + 2;
                        passIf(t, at);
                        const QString which = joined(columns(t, at));
                        removes(Words::tr("This removes the attribute %1 from the type %2, with everything in it.").arg(which, object.shown), i, at);
                        i = at - 1;
                        continue;
                    }
                    if (!table && !(pg() && type == "TYPE"))
                        continue;
                    if (word == "DROP" || (word == "SET" && next == "UNUSED"))
                    {
                        // what holds no rows, or none of its own
                        static const QSet<QString> without { "CONSTRAINT", "PRIMARY", "UNIQUE", "INDEX", "KEY", "FOREIGN", "CHECK", "DEFAULT", "NOT", "IDENTITY",
                                                             "EXPRESSION", "SUPPLEMENTAL", "STORAGE", "ALL", "CLUSTERING", "VALUES", "MATERIALIZED", "PERIOD" };
                        if (word == "DROP" && without.contains(next))
                            continue;
                        if (next == "SYSTEM")
                        {
                            removes(Words::tr("This removes the history of the rows of %1.").arg(object.shown), i, i + 3);
                            continue;
                        }
                        qsizetype at = i + (word == "SET" ? 2 : 1);
                        if (word == "DROP" && (next == "UNUSED" || (next == "COLUMNS" && t.up(at + 1) == "CONTINUE")))
                        {
                            removes(Words::tr("This removes the unused columns of %1.").arg(object.shown), i, i + 3);
                            continue;
                        }
                        if (t.up(at) == "COLUMN")
                            ++at;
                        passIf(t, at);
                        const QList<Name> which = columns(t, at);
                        removes(which.size() > 1 ? Words::tr("This removes the columns %1 from %2, with everything in them.").arg(joined(which), object.shown)
                                : Words::tr("This removes the column %1 from %2, with everything in it.").arg(joined(which), object.shown), i, at);
                        i = at - 1;
                        continue;
                    }
                    if (mysql() && (word == "MODIFY" || word == "CHANGE"))
                    {
                        qsizetype at = i + 1;
                        if (t.up(at) == "COLUMN")
                            ++at;
                        passIf(t, at);
                        Name column;
                        if (name(t, at, column))
                            cuts(column.shown, i, at);
                        i = at - 1;
                    }
                    else if (oracle() && word == "MODIFY")
                    {
                        // Oracle refuses to shorten a text or a number, and rounds a time
                        qsizetype at = i + 1;
                        const bool list = t.is(at, "(");
                        const qsizetype end = list ? t.behind(at) - 1 : t.size();
                        if (list)
                            ++at;
                        while (at < end)
                        {
                            Name column;
                            if (name(t, at, column) && (t.up(at) == "DATE" || t.up(at) == "TIMESTAMP"))
                                cuts(column.shown, i, at + 1);
                            if (!list)
                                break;
                            for (int in = 0; at < end && !(in == 0 && t.is(at, ",")); ++at)
                                in += t.is(at, "(") ? 1 : t.is(at, ")") ? -1 : 0;
                            ++at;
                        }
                    }
                    else if (pg() && word == "ALTER")
                    {
                        qsizetype at = i + 1;
                        if (t.up(at) == "COLUMN" || t.up(at) == "ATTRIBUTE")
                            ++at;
                        Name column;
                        if (name(t, at, column) && (t.up(at) == "TYPE" || (t.up(at) == "SET" && t.up(at + 1) == "DATA")))
                            cuts(column.shown, i, at + 1);
                        i = at - 1;
                    }
                    else if (mysql() && word == "CONVERT" && next == "TO")
                        add(part, Act::Removes, 2, Words::tr("This changes the character set of %1. Characters the new one does not have may be lost.").arg(object.shown), t)
                        .brief = before + t.part(i, i + 5).text().simplified();
                    else if (mysql() && word == "DISCARD")
                        removes(Words::tr("This removes the rows of %1.").arg(object.shown), i, i + 2);
                    else if (mysql() && word == "ENGINE")
                    {
                        const QString engine = t.at(i + (t.is(i + 1, "=") ? 2 : 1)).text.toUpper();
                        if (engine == "BLACKHOLE" || engine == "MEMORY" || engine == "HEAP")
                            removes(Words::tr("This moves %1 to the engine %2, which does not keep its rows.").arg(object.shown, engine), i, i + 3);
                    }
                }
                for (Act &act : part.acts)
                    act.outside = act.outside || outside(t);
            }

            // ---- code

            void replaces(const QString &type, const Name &object, const Tokens &t, Part &part)
            {
                Act &act = add(part, Act::Replaces, 2, Words::tr("This replaces the %1 %2. TOra has no copy of the source it has now and cannot put it back.")
                               .arg(type.toLower(), object.shown), t);
                act.brief = start(t);
                if (!act.brief.contains(object.shown))
                    act.brief = QStringLiteral("%1 %2 %3").arg(t.up(0) == "ALTER" ? "ALTER" : "CREATE OR REPLACE", type, object.shown);
            }

            void create(const Tokens &t, Part &part)
            {
                if (t.up(1) != "OR" || t.up(2) != "REPLACE")
                    return;
                static const QSet<QString> code { "PROCEDURE", "FUNCTION", "PACKAGE", "TRIGGER", "TYPE", "VIEW", "EVENT", "RULE", "AGGREGATE", "JAVA" };
                static const QSet<QString> things { "TABLE", "DATABASE", "SCHEMA", "SEQUENCE", "USER", "ROLE" };
                qsizetype i = t.find(mysql() ? code + things : code, 3);
                if (i < 0)
                    return;
                bool temporary = false;
                for (qsizetype before = 3; before < i; ++before)
                    temporary = temporary || t.up(before) == "TEMPORARY";
                QString type = t.up(i++);
                if (type == "AGGREGATE" && t.up(i) == "FUNCTION")
                    type = t.up(i++);
                if ((type == "PACKAGE" || type == "TYPE") && t.up(i) == "BODY")
                {
                    type += " BODY";
                    ++i;
                }
                if (type == "JAVA")
                {
                    type += " " + t.up(i);
                    const qsizetype named = t.find({ "NAMED" }, i);
                    if (named > 0)
                        i = named + 1;
                }
                passIf(t, i);
                Name object;
                if (!name(t, i, object))
                    return;
                if (things.contains(type))
                {
                    QString says = Words::tr("This removes the %1 %2 and makes it again.").arg(type.toLower(), object.shown);
                    if (type == "TABLE")
                        says = Words::tr("This removes the table %1 and its rows, and makes it again.").arg(object.shown);
                    else if (type == "DATABASE" || type == "SCHEMA")
                        says = Words::tr("This removes the %1 %2 and everything in it, and makes it again.").arg(type.toLower(), object.shown);
                    add(part, Act::Removes, 0, says, t).brief = QStringLiteral("CREATE OR REPLACE %1 %2").arg(type, object.shown);
                }
                else
                    replaces(type, object, t, part);
                Act &act = part.acts.last();
                act.ifThere = true;
                act.exists.what = Wanted::Exists;
                // (a temporary one is in no list of tables)
                act.exists.type = temporary ? QStringLiteral("TEMPORARY") + type : type;
                act.exists.schema = object.schema;
                act.exists.name = object.name;
                act.atOnce = temporary && mysql();
            }

            // ---- rows

            struct Ref
            {
                Name table;
                QString alias;
            };

            // The tables a statement of MySQL names between two places: t1 a JOIN t2 AS b ON ..., (t3)
            QList<Ref> refs(const Tokens &t, qsizetype from, qsizetype to) const
            {
                static const QSet<QString> joins { "JOIN", "STRAIGHT_JOIN" };
                static const QSet<QString> words { "JOIN", "INNER", "LEFT", "RIGHT", "CROSS", "NATURAL", "STRAIGHT_JOIN", "ON", "USING", "SET", "WHERE",
                                                   "USE", "FORCE", "IGNORE", "OUTER", "FOR", "ORDER", "LIMIT", "RETURNING" };
                QList<Ref> all;
                bool expected = true;
                for (qsizetype i = from; i < to;)
                {
                    if (t.is(i, ",") || joins.contains(t.up(i)))
                    {
                        expected = true;
                        ++i;
                        continue;
                    }
                    if (t.is(i, "("))
                    {
                        // a query reads; what is behind ON (...) are no tables
                        i = !expected || t.up(i + 1) == "SELECT" || t.up(i + 1) == "WITH" || t.up(i + 1) == "VALUES" || t.up(i + 1) == "TABLE" ? t.behind(i) : i + 1;
                        continue;
                    }
                    Ref ref;
                    if (!expected || !name(t, i, ref.table))
                    {
                        expected = false;
                        ++i;
                        continue;
                    }
                    expected = false;
                    if (t.up(i) == "PARTITION" && t.is(i + 1, "("))
                        i = t.behind(i + 1);
                    if (t.up(i) == "AS")
                        ++i;
                    if (nameAt(t, i) && !words.contains(t.up(i)))
                    {
                        Name alias;
                        name(t, i, alias);
                        ref.alias = alias.name;
                    }
                    all << ref;
                }
                return all;
            }

            void changes(const QList<Name> &tables, bool deletes, const QString &verb, const Tokens &t, Part &part)
            {
                const QString named = joined(tables);
                const QString says = named.isEmpty() ? (deletes ? Words::tr("This deletes rows.") : Words::tr("This changes rows."))
                                     : deletes ? Words::tr("This deletes rows of %1.").arg(named) : Words::tr("This changes rows of %1.").arg(named);
                Act &act = add(part, Act::Changes, 2, says, t);
                act.tables = tables;
                act.brief = (verb + " " + named).trimmed();
            }

            static void pass(const Tokens &t, qsizetype &i, const QSet<QString> &words)
            {
                while (t.at(i).word && words.contains(t.up(i)))
                    ++i;
            }

            void update(const Tokens &t, Part &part)
            {
                qsizetype i = 1;
                QList<Name> tables;
                if (mysql())
                {
                    pass(t, i, { "LOW_PRIORITY", "IGNORE" });
                    const qsizetype set = t.find({ "SET" }, i);
                    // which of them it changes depends on whose the columns are
                    for (const Ref &ref : refs(t, i, set < 0 ? t.size() : set))
                        tables << ref.table;
                }
                else
                {
                    if (t.up(i) == "ONLY")
                        ++i;
                    Name one;
                    if (t.is(i, "(") && t.up(i + 1) != "SELECT")
                        ++i;
                    if (name(t, i, one))
                        tables << one;
                }
                changes(tables, false, QStringLiteral("UPDATE"), t, part);
            }

            void erase(const Tokens &t, Part &part)
            {
                qsizetype i = 1;
                QList<Name> tables;
                if (!mysql())
                {
                    pass(t, i, { "FROM", "ONLY" });
                    Name one;
                    if (t.is(i, "(") && t.up(i + 1) != "SELECT")
                        ++i;
                    if (name(t, i, one))
                        tables << one;
                    changes(tables, true, QStringLiteral("DELETE FROM"), t, part);
                    return;
                }
                pass(t, i, { "LOW_PRIORITY", "QUICK", "IGNORE", "HISTORY" });
                static const QSet<QString> ends { "WHERE", "ORDER", "LIMIT", "RETURNING", "BEFORE" };
                const bool from = t.up(i) == "FROM";
                if (from)
                    ++i;
                // DELETE a, b FROM ..., DELETE FROM a, b USING ...: names or aliases of what follows
                const qsizetype list = i, using_ = t.find({ from ? "USING" : "FROM" }, i);
                qsizetype to = t.find(ends, i);
                if (to < 0)
                    to = t.size();
                if (using_ > 0 && using_ < to)
                {
                    const QList<Ref> all = refs(t, using_ + 1, to);
                    qsizetype at = list;
                    while (at < using_)
                    {
                        Name target;
                        if (!name(t, at, target))
                        {
                            ++at;
                            continue;
                        }
                        for (const Ref &ref : all)
                            if (target.schema.isEmpty() && target.name.compare(ref.alias.isEmpty() ? ref.table.name : ref.alias, Qt::CaseInsensitive) == 0)
                                target = ref.table;
                        tables << target;
                    }
                }
                else
                    for (const Ref &ref : refs(t, list, to))
                        tables << ref.table;
                changes(tables, true, QStringLiteral("DELETE FROM"), t, part);
            }

            // MERGE, REPLACE, and an INSERT that changes rows that are there
            void put(const Tokens &t, Part &part)
            {
                const QString verb = t.up(0);
                if (verb == "INSERT")
                {
                    bool over = false;
                    for (qsizetype i = 1; i < t.size() && !over; ++i)
                        over = t.up(i) == "UPDATE"
                               && ((mysql() && t.up(i - 1) == "KEY" && t.up(i - 2) == "DUPLICATE") || (pg() && t.up(i - 1) == "DO"));
                    if (!over)
                        return;
                }
                qsizetype i = 1;
                pass(t, i, { "LOW_PRIORITY", "DELAYED", "HIGH_PRIORITY", "IGNORE", "INTO", "ONLY" });
                QList<Name> tables;
                Name one;
                if (name(t, i, one))
                    tables << one;
                changes(tables, false, verb == "INSERT" ? (mysql() ? QStringLiteral("INSERT ... ON DUPLICATE KEY UPDATE") : QStringLiteral("INSERT ... ON CONFLICT DO UPDATE"))
                        : verb + " INTO", t, part);
            }

            void load(const Tokens &t, Part &part)
            {
                const qsizetype into = t.find({ "INTO" });
                if (into < 1 || t.up(into - 1) != "REPLACE")
                    return;
                qsizetype i = into + 1;
                if (t.up(i) == "TABLE")
                    ++i;
                Name one;
                QList<Name> tables;
                if (name(t, i, one))
                    tables << one;
                changes(tables, false, QStringLiteral("LOAD DATA ... REPLACE INTO"), t, part);
            }

            void kill(const Tokens &t, Part &part)
            {
                // KILL QUERY stops a statement and leaves the session
                if (t.up(1) == "QUERY" || t.up(2) == "QUERY")
                    return;
                qsizetype i = 1;
                pass(t, i, { "HARD", "SOFT", "CONNECTION" });
                const bool user = t.up(i) == "USER";
                const QString who = t.part(user ? i + 1 : i, t.size()).text().simplified();
                add(part, Act::Ends, 2, user ? Words::tr("This ends every session of %1. Their work that is not committed is rolled back.").arg(who)
                    : Words::tr("This ends session %1. Its work that is not committed is rolled back.").arg(who), t);
            }

            // RESET MASTER, RESET BINARY LOGS AND GTIDS, RESET REPLICA: logs and positions that nothing brings back
            void reset(const Tokens &t, Part &part)
            {
                bool logs = false, replica = false, all = false;
                for (qsizetype i = 1; i < t.size(); ++i)
                {
                    const QString word = t.up(i);
                    logs = logs || word == "MASTER" || (word == "BINARY" && t.up(i + 1) == "LOGS");
                    replica = replica || word == "REPLICA" || word == "SLAVE";
                    all = all || word == "ALL";
                }
                if (!logs && !replica)
                    return;
                add(part, Act::Removes, 0,
                    logs ? Words::tr("This deletes every binary log file of the server. What they held for a recovery to a point in time, and for "
                                     "replicas that have not read it yet, is gone.")
                    : all ? Words::tr("This makes the replica forget where it stands in the log of its source, and how it connects to it.")
                    : Words::tr("This makes the replica forget where it stands in the log of its source."), t).atOnce = true;
            }

            // Oracle: FLASHBACK TABLE to an earlier time takes away what came since; TO BEFORE DROP brings a table back
            void flashback(const Tokens &t, Part &part)
            {
                const qsizetype to = t.find({ "TO" }, 1);
                if (to < 0 || (t.up(to + 1) == "BEFORE" && t.up(to + 2) == "DROP"))
                    return;
                qsizetype i = 2;
                const QString named = t.up(1) == "TABLE" ? joined(names(t, i)) : QString();
                Act &act = add(part, Act::Removes, 0, named.isEmpty()
                               ? Words::tr("This puts the database back as it was at an earlier time. Everything done since is gone.")
                               : Words::tr("This puts %1 back as it was at an earlier time. Rows added since, and what was changed since, are gone.").arg(named), t);
                act.brief = named.isEmpty() ? QStringLiteral("FLASHBACK DATABASE") : "FLASHBACK TABLE " + named;
            }

            // PostgreSQL: COPY to a file of the server, or through a program there, reaches where no rollback does
            void copy(const Tokens &t, Part &part)
            {
                const qsizetype at = t.find({ "TO", "FROM" }, 1);
                if (at < 0)
                    return;
                if (t.up(at + 1) == "PROGRAM")
                {
                    Act &act = add(part, Act::Beyond, 1, Words::tr("This runs a program on the database server, as the system user of the server. "
                                                                     "TOra cannot tell what it does, and no rollback undoes it."), t);
                    act.brief = Words::tr("COPY through a program on the server");
                    act.outside = true;
                }
                else if (t.up(at) == "TO" && t.at(at + 1).kind == toSqlTokens::Text)
                {
                    const QString file = decoded(t.at(at + 1).text, m_dialect, m_modes);
                    Act &act = add(part, Act::Beyond, 2, Words::tr("This writes the file %1 on the database server, over what that file holds now. "
                                                                     "No rollback brings the old file back.").arg(file), t);
                    act.brief = Words::tr("COPY to the file %1 on the server").arg(file);
                    act.outside = true;
                }
            }
    };

    // the readings of quotes a session may have, when it is not known which
    QList<int> readings(const Session &session)
    {
        if (session.dialect != toAssistantContext::MySql || !(session.textModes & toScriptSplit::ModesUnknown))
            return { session.textModes };
        return { 0, toScriptSplit::NoBackslashEscapes, toScriptSplit::AnsiQuotes, toScriptSplit::AnsiQuotes | toScriptSplit::NoBackslashEscapes };
    }

    Wanted engineOf(const Name &table, const Part &part)
    {
        Wanted wanted;
        wanted.schema = table.schema.isEmpty() ? part.schema : table.schema;
        wanted.name = table.name;
        return wanted;
    }

    Wanted existsOf(const Act &act, const Part &part)
    {
        Wanted wanted = act.exists;
        if (wanted.schema.isEmpty())
            wanted.schema = part.schema;
        return wanted;
    }

    QString databaseName(const Session &session)
    {
        return session.dialect == toAssistantContext::Oracle ? QStringLiteral("Oracle")
               : session.dialect == toAssistantContext::Postgres ? QStringLiteral("PostgreSQL")
               : session.mariaDb ? QStringLiteral("MariaDB") : QStringLiteral("MySQL");
    }
}

QString Wanted::key() const
{
    return QStringLiteral("%1|%2|%3|%4").arg(int(what)).arg(type, schema, name);
}

QString Wanted::query(toAssistantContext::Dialect dialect) const
{
    if (what == Engine)
        return dialect != toAssistantContext::MySql ? QString()
               : QStringLiteral("select t.engine, (select e.transactions from information_schema.engines e where e.engine = t.engine), t.table_schema, t.table_name "
                                "from information_schema.tables t where t.table_schema = :1 and t.table_name = :2");
    if (dialect == toAssistantContext::Oracle)
        return QStringLiteral("select count(*) from all_objects where owner = :1 and object_name = :2 and object_type = '%1'").arg(type);
    if (dialect == toAssistantContext::Postgres)
    {
        // the schema may be left out: then one of that name anywhere counts
        const QString in = QStringLiteral(" and coalesce(cast(:1 as text), '') in ('', (select cast(n.nspname as text) from pg_catalog.pg_namespace n where n.oid = %1))");
        if (type == "PROCEDURE" || type == "FUNCTION" || type == "AGGREGATE")
            return "select count(*) from pg_catalog.pg_proc p where p.proname = :2" + in.arg("p.pronamespace");
        if (type == "VIEW")
            return "select count(*) from pg_catalog.pg_class c where c.relkind = 'v' and c.relname = :2" + in.arg("c.relnamespace");
        if (type == "TRIGGER")
            return "select count(*) from pg_catalog.pg_trigger g where not g.tgisinternal and g.tgname = :2 and coalesce(cast(:1 as text), '') is not null";
        if (type == "RULE")
            return "select count(*) from pg_catalog.pg_rewrite r where r.rulename = :2 and coalesce(cast(:1 as text), '') is not null";
        return QString();
    }
    const QString from = QStringLiteral("select count(*) from information_schema.%1 where %2 = :1 and %3 = :2");
    if (type == "TABLE" || type == "VIEW" || type == "SEQUENCE")
        return from.arg("tables", "table_schema", "table_name");
    if (type == "PROCEDURE" || type == "FUNCTION" || type == "PACKAGE" || type == "PACKAGE BODY")
        return from.arg("routines", "routine_schema", "routine_name") + QStringLiteral(" and routine_type = '%1'").arg(type);
    if (type == "TRIGGER")
        return from.arg("triggers", "trigger_schema", "trigger_name");
    if (type == "EVENT")
        return from.arg("events", "event_schema", "event_name");
    if (type == "DATABASE" || type == "SCHEMA")
        return QStringLiteral("select count(*) from information_schema.schemata where coalesce(:1, '') is not null and schema_name = :2");
    return QString();
}

Answer Answer::of(const Wanted &wanted, const QList<QStringList> &rows)
{
    Answer answer;
    if (wanted.what == Wanted::Exists)
    {
        if (!rows.isEmpty())
            answer.state = rows.first().value(0) == "0" ? No : Yes;
        return answer;
    }
    // where the server's names differ by case only: the exact one, else all of them
    QList<QStringList> fits;
    for (const QStringList &row : rows)
        if (row.value(2) == wanted.schema && row.value(3) == wanted.name)
            fits << row;
    for (const QStringList &row : fits.isEmpty() ? rows : fits)
    {
        // a view has no engine
        const State here = row.value(0).isEmpty() ? Unknown : row.value(1).compare("YES", Qt::CaseInsensitive) == 0 ? Yes : No;
        if (here == No || answer.engine.isEmpty())
        {
            answer.state = here;
            answer.engine = row.value(0);
        }
        if (here == No)
            break;
    }
    return answer;
}

Reading toAssistantLoss::read(const QStringList &statements, const Session &session)
{
    Reading first;
    for (const int modes : readings(session))
    {
        Reading reading;
        reading.session = session;
        Scanner scanner(session, modes);
        bool found = false;
        for (const QString &statement : statements)
        {
            reading.parts << scanner.part(statement);
            found = found || !reading.parts.last().acts.isEmpty();
        }
        if (found)
            return reading;
        first = reading;
    }
    return first;
}

QList<Wanted> toAssistantLoss::wanted(const Reading &reading)
{
    QList<Wanted> all;
    QSet<QString> seen;
    const auto want = [&](const Wanted &one)
    {
        if (seen.contains(one.key()))
            return;
        seen << one.key();
        all << one;
    };
    const bool pg = reading.session.dialect == toAssistantContext::Postgres;
    for (const Part &part : reading.parts)
        for (const Act &act : part.acts)
        {
            if (act.ifThere && (!pg || (reading.session.autoCommit && !part.block)))
                want(existsOf(act, part));
            if (act.kind == Act::Changes && reading.session.dialect == toAssistantContext::MySql
                    && !(reading.session.autoCommit && !part.block) && !reading.session.sessionCommits && !act.later)
                for (const Name &table : act.tables)
                    want(engineOf(table, part));
        }
    return all;
}

QList<Loss> toAssistantLoss::losses(const Reading &reading, const Answers &answers)
{
    QList<Loss> all;
    const Session &session = reading.session;
    const bool pg = session.dialect == toAssistantContext::Postgres;
    const QString autoCommits = Words::tr("Your setting \"auto commit\" is on: it is committed at once and cannot be rolled back.");
    const QString sessionCommits = Words::tr("The autocommit of this session is on: the server commits it at once, and it cannot be rolled back.");
    const QString jobCommits = Words::tr("A job runs it, later and in a session of its own, which commits it: it cannot be rolled back.");
    for (qsizetype p = 0; p < reading.parts.size(); ++p)
    {
        const Part &part = reading.parts.at(p);
        // "auto commit" commits after a statement of its own, not in a block
        const bool byTora = session.autoCommit && !part.block;
        const bool committed = byTora || session.sessionCommits;
        // the next statement that commits, this block itself included
        qsizetype commits = part.block && !part.commits.isEmpty() ? p : p + 1;
        while (commits < reading.parts.size() && reading.parts.at(commits).commits.isEmpty())
            ++commits;
        for (const Act &act : part.acts)
        {
            Loss loss;
            loss.statement = int(p) + 1;
            loss.rank = act.rank;
            // (what a block of PostgreSQL does waits for Commit)
            if (pg && !act.outside && !committed)
                continue;
            const bool said = act.kind == Act::Unreadable || act.kind == Act::Beyond;   // in words of its own
            const QString within = said ? act.brief
                                   : part.block ? Words::tr("a block with %1").arg(act.brief) : act.brief;
            const QString contains = part.block && !said ? Words::tr("This block contains %1.").arg(act.brief) : act.says;
            loss.line = within;
            loss.sentence = contains;
            if (act.kind == Act::Removes || act.kind == Act::Replaces)
            {
                QString unknown;
                if (act.ifThere)
                {
                    const Answer there = answers.value(existsOf(act, part).key());
                    if (there.state == Answer::No)
                        continue;
                    if (there.state == Answer::Unknown)
                        unknown = " " + Words::tr("TOra could not find out whether there is one now.");
                }
                if (part.block && act.kind == Act::Replaces)
                    loss.sentence += " " + Words::tr("TOra has no copy of the source it has now and cannot put it back.");
                loss.sentence += unknown;
                if (act.kind == Act::Removes)
                    loss.sentence += " " + (act.outside ? Words::tr("PostgreSQL runs this outside a transaction: it takes effect at once and cannot be rolled back.")
                                            : pg ? autoCommits
                                            : act.atOnce ? Words::tr("It takes effect at once and cannot be rolled back.")
                                            : Words::tr("%1 commits it at once: it cannot be rolled back.").arg(databaseName(session)));
                all << loss;
            }
            else if (act.kind == Act::Unreadable || act.kind == Act::Ends || act.kind == Act::Beyond)
                all << loss;
            else if (act.later)
            {
                loss.sentence += " " + jobCommits;
                loss.line += " " + Words::tr("(a job commits it)");
                all << loss;
            }
            else if (committed)
            {
                loss.sentence += " " + (byTora ? autoCommits : sessionCommits);
                loss.line += " " + (byTora ? Words::tr("(auto commit is on)") : Words::tr("(the session's autocommit is on)"));
                all << loss;
            }
            else
            {
                bool added = false;
                if (session.dialect == toAssistantContext::MySql)
                {
                    QStringList unknown;
                    for (const Name &table : act.tables)
                    {
                        const Answer engine = answers.value(engineOf(table, part).key());
                        if (engine.state == Answer::Unknown)
                            unknown << table.shown;
                        if (engine.state != Answer::No || added)
                            continue;
                        const QString says = Words::tr("%1 is a %2 table, which does not support transactions: this takes effect at once and cannot be rolled back.")
                                             .arg(table.shown, engine.engine);
                        loss.sentence = part.block ? loss.sentence + " " + says : says;
                        loss.line += " " + Words::tr("(%1 has no transactions)").arg(engine.engine);
                        added = true;
                    }
                    if (!added && (!unknown.isEmpty() || act.tables.isEmpty()))
                    {
                        const QString says = act.tables.isEmpty() ? Words::tr("TOra could not find out whether its table supports transactions. If it does not, this cannot be rolled back.")
                                             : Words::tr("TOra could not find out whether %1 supports transactions. If it does not, this cannot be rolled back.").arg(unknown.join(", "));
                        loss.sentence = part.block ? loss.sentence + " " + says : says;
                        loss.line += " " + Words::tr("(not known whether it has transactions)");
                        added = true;
                    }
                }
                if (!added && commits < reading.parts.size())
                {
                    const QString by = reading.parts.at(commits).commits;
                    if (commits == p)
                    {
                        loss.sentence += " " + Words::tr("%1 in the same block commits it: it cannot be rolled back.").arg(by);
                        loss.line += " " + Words::tr("(its %1 commits it)").arg(by);
                    }
                    else
                    {
                        loss.sentence += " " + Words::tr("Statement %1 (%2) commits it: it cannot be rolled back.").arg(commits + 1).arg(by);
                        loss.line += " " + Words::tr("(statement %1 commits it: %2)").arg(commits + 1).arg(by);
                    }
                    added = true;
                }
                if (added)
                    all << loss;
            }
        }
    }
    return all;
}

// The longest line of a list that has room for so many
static const int LongestLine = 160;

QStringList toAssistantLoss::shown(const QList<Loss> &losses, int most, int &left, bool numbered, bool *shortened)
{
    QList<Loss> all;
    QStringList lines;
    const auto lineOf = [numbered](const Loss &loss)
    {
        return numbered ? Words::tr("Statement %1: %2").arg(loss.statement).arg(loss.line) : loss.sentence;
    };
    QSet<QString> seen;
    for (const Loss &loss : losses)
        if (!seen.contains(lineOf(loss)))
        {
            seen << lineOf(loss);
            all << loss;
        }
    left = 0;
    if (most > 0 && all.size() > most)
    {
        std::stable_sort(all.begin(), all.end(), [](const Loss &a, const Loss &b) { return a.rank < b.rank; });
        left = int(all.size()) - most;
        all = all.mid(0, most);
    }
    for (const Loss &loss : all)
    {
        lines << lineOf(loss);
        if (most <= 0 || !numbered || lines.last().size() <= LongestLine)
            continue;
        lines.last() = lines.last().left(LongestLine - 3) + "...";
        if (shortened)
            *shortened = true;
    }
    return lines;
}
