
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

// Before any Qt header: ANTLR has members named "emit"
#include "PlSqlLexer.h"

#include "parsing/tosqlcomplete.h"

#include <QtCore/QMap>
#include <QtCore/QSet>

#include <algorithm>
#include <limits>
#include <vector>

/* How this works
 *
 * The text is cut into tokens by the lexer of the PL/SQL grammar. The parser
 * is not used: while a statement is being typed it is rarely one the parser
 * accepts.
 *
 * 1. The word before the cursor is what is being completed. A name and a dot
 *    before it say whose part it is: "e." a column of e, "scott." an object
 *    of scott.
 * 2. The tables of the statement are collected: what follows FROM, JOIN,
 *    UPDATE and INTO, with the alias if there is one. A table counts at the
 *    cursor if the parentheses it stands in contain the cursor, so that a
 *    subquery sees the tables of the query around it and not the other way.
 * 3. What is offered follows from the two.
 */
namespace
{

struct Token
{
    QString text;
    int start = 0, end = 0; // in QChars; end is behind the last one
    bool word = false;      // a name or a keyword
    bool quoted = false;    // a name in double quotes
    int depth = 0;          // of parentheses
    int group = 0;          // the parentheses it stands in; 0 outside all
};

/** A table of the statement */
struct TableRef
{
    QString schema, table; // as stored; schema empty for the current one
    QString alias;         // as stored, or empty
    int group = 0;
    int start = 0;         // where it stands in the text
};

bool same(const QString &a, const char *b)
{
    return a.compare(QLatin1String(b), Qt::CaseInsensitive) == 0;
}

// The name as the database stores it: as written in quotes, in upper case otherwise
QString stored(const Token &token)
{
    if (token.quoted)
        return token.text.mid(1, token.text.size() - 2).replace("\"\"", "\"");
    return token.text.toUpper();
}

// Whether the name has to be written in double quotes
bool needsQuotes(const QString &name)
{
    if (name.isEmpty() || !(name[0] >= 'A' && name[0] <= 'Z'))
        return true;
    for (const QChar c : name)
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || c == '#'))
            return true;
    return false;
}

class Completer
{
    public:
        Completer(const QString &text, int cursor, const toCompletionSchema &schema, const toCompletionOptions &options)
            : m_cursor(qBound(0, cursor, int(text.size())))
            , m_schema(schema)
            , m_options(options)
        {
            // A name in double quotes that is being typed has no closing quote
            // yet, and the lexer would take the next quote in the text for
            // it. For the lexer it is made a word of the same length.
            QString lexed = text;
            const int lineStart = int(text.lastIndexOf('\n', qMax(0, m_cursor - 1))) + 1;
            const QString line = text.mid(lineStart, m_cursor - lineStart);
            if (line.count('"') % 2 == 1)
            {
                m_openQuote = lineStart + int(line.lastIndexOf('"'));
                for (int i = m_openQuote; i < m_cursor; ++i)
                    lexed[i] = 'x';
                m_quotedPrefix = text.mid(m_openQuote + 1, m_cursor - m_openQuote - 1);
            }
            tokenize(lexed);
        }

        toCompletion complete()
        {
            toCompletion result;
            result.replaceFrom = result.replaceTo = m_cursor;

            // the word being typed: it ends at the cursor
            int at = -1; // the last token before the cursor
            for (int i = 0; i < int(m_tokens.size()) && m_tokens[i].end <= m_cursor; ++i)
                at = i;
            QString prefix;
            if (m_openQuote >= 0 && at >= 0 && m_tokens[at].end == m_cursor && m_tokens[at].start == m_openQuote)
            {
                prefix = m_quotedPrefix;
                result.replaceFrom = m_openQuote;
                --at;
            }
            else if (at >= 0 && m_tokens[at].end == m_cursor && m_tokens[at].word)
            {
                prefix = m_tokens[at].quoted ? stored(m_tokens[at]) : m_tokens[at].text;
                result.replaceFrom = m_tokens[at].start;
                m_reference = m_tokens[at].quoted ? QString() : m_tokens[at].text;
                --at;
            }

            m_group = groupAt(result.replaceFrom);

            // name. name. before it
            QList<Token> qualifiers;
            while (at >= 1 && m_tokens[at].text == "." && m_tokens[at - 1].word
                    && m_tokens[at].end == (qualifiers.isEmpty() ? result.replaceFrom : qualifiers.first().start)
                    && m_tokens[at - 1].end == m_tokens[at].start)
            {
                qualifiers.prepend(m_tokens[at - 1]);
                at -= 2;
            }
            if (m_reference.isEmpty() && !qualifiers.isEmpty() && !qualifiers.last().quoted)
                m_reference = qualifiers.last().text;
            if (m_reference.isEmpty() && at >= 0 && m_tokens[at].word && !m_tokens[at].quoted)
                m_reference = m_tokens[at].text;

            // what is being typed may look like a table of the statement itself: "from hr."
            m_typedFrom = qualifiers.isEmpty() ? result.replaceFrom : qualifiers.first().start;
            collectTables();

            QStringList names;
            if (qualifiers.size() == 1)
            {
                const QString name = stored(qualifiers[0]);
                const TableRef *table = tableFor(qualifiers[0]);
                if (table)
                {
                    result.kind = toCompletion::Columns;
                    names = m_schema.columns(table->schema.isEmpty() ? m_options.currentSchema : table->schema, table->table);
                }
                else if (m_schema.hasSchema(name))
                {
                    result.kind = toCompletion::Objects;
                    names = m_schema.objects(name);
                }
                else
                {
                    // a table that the statement does not name yet
                    result.kind = toCompletion::Columns;
                    names = m_schema.columns(m_options.currentSchema, name);
                }
            }
            else if (qualifiers.size() == 2)
            {
                result.kind = toCompletion::Columns;
                names = m_schema.columns(stored(qualifiers[0]), stored(qualifiers[1]));
            }
            else if (qualifiers.isEmpty() && tableExpected(at))
            {
                result.kind = toCompletion::Objects;
                names = m_schema.objects(m_options.currentSchema);
            }
            else if (qualifiers.isEmpty() && !prefix.isEmpty())
            {
                // the columns of the tables of the statement, and the names to reach them by
                result.kind = toCompletion::Names;
                for (const TableRef &table : m_tables)
                {
                    if (!visible(table))
                        continue;
                    names << (table.alias.isEmpty() ? table.table : table.alias);
                    names << m_schema.columns(table.schema.isEmpty() ? m_options.currentSchema : table.schema, table.table);
                }
            }

            QSet<QString> seen;
            for (const QString &name : std::as_const(names))
            {
                if (!name.startsWith(prefix, Qt::CaseInsensitive) || seen.contains(name))
                    continue;
                seen.insert(name);
                result.items << written(name);
            }
            // columns stay in the order of the table; everything else by name
            if (result.kind != toCompletion::Columns)
                std::sort(result.items.begin(), result.items.end(), [](const QString &a, const QString &b)
                {
                    return a.compare(b, Qt::CaseInsensitive) < 0;
                });
            if (result.items.isEmpty())
                result.kind = toCompletion::None;
            return result;
        }

    private:
        void tokenize(const QString &text)
        {
            const QByteArray utf8 = text.toUtf8();
            antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
            PlSqlLexer lexer(&input);
            lexer.removeErrorListeners();
            antlr4::CommonTokenStream stream(&lexer);
            stream.fill();

            // The lexer counts in code points, QString in QChars
            std::vector<int> offset;
            for (int i = 0; i < int(text.size()); ++i)
            {
                offset.push_back(i);
                if (text[i].isHighSurrogate())
                    ++i;
            }
            offset.push_back(int(text.size()));
            const auto position = [&offset](size_t codePoint)
            {
                return offset[std::min(codePoint, offset.size() - 1)];
            };

            std::vector<int> open { 0 }; // the groups around the current token
            int groups = 0;
            for (const antlr4::Token *lexed : stream.getTokens())
            {
                if (lexed->getChannel() != antlr4::Token::DEFAULT_CHANNEL || lexed->getType() == antlr4::Token::EOF)
                    continue;
                Token token;
                token.start = position(lexed->getStartIndex());
                token.end = position(lexed->getStopIndex() + 1);
                token.text = text.mid(token.start, token.end - token.start);
                token.quoted = lexed->getType() == PlSqlLexer::DELIMITED_ID;
                token.word = token.quoted || (!token.text.isEmpty() && (token.text[0].isLetter() || token.text[0] == '_'));
                if (token.text == ")" && open.size() > 1)
                {
                    m_groupEnd[open.back()] = token.start;
                    open.pop_back();
                }
                token.depth = int(open.size()) - 1;
                token.group = open.back();
                if (token.text == "(")
                {
                    open.push_back(++groups);
                    m_groupParent[groups] = token.group;
                    m_groupStart[groups] = token.end;
                }
                m_tokens.push_back(token);
            }
        }

        // The innermost parentheses a position is in
        int groupAt(int position) const
        {
            int found = 0, start = -1;
            for (auto it = m_groupStart.begin(); it != m_groupStart.end(); ++it)
            {
                const int end = m_groupEnd.value(it.key(), std::numeric_limits<int>::max());
                if (it.value() <= position && position <= end && it.value() > start)
                {
                    found = it.key();
                    start = it.value();
                }
            }
            return found;
        }

        // Whether a table named in some parentheses counts where the cursor is
        bool visible(const TableRef &table) const
        {
            for (int group = m_group; ; group = m_groupParent.value(group))
            {
                if (group == table.group)
                    return true;
                if (group == 0)
                    return false;
            }
        }

        static bool endsTableList(const Token &token)
        {
            static const char *const words[] = {
                "WHERE", "ON", "JOIN", "INNER", "LEFT", "RIGHT", "FULL", "CROSS", "NATURAL", "OUTER", "GROUP", "ORDER",
                "HAVING", "CONNECT", "START", "UNION", "MINUS", "INTERSECT", "SET", "VALUES", "USING", "WHEN", "PARTITION",
                "FOR", "FETCH", "OFFSET", "MODEL", "PIVOT", "UNPIVOT", "RETURNING", "RETURN", "LOG", "SELECT", "FROM", "INTO",
                "WITH", "BEGIN", "END", "LOOP", "THEN", "IS", "AS"
            };
            if (!token.word || token.quoted)
                return !token.word;
            for (const char *word : words)
                if (same(token.text, word))
                    return true;
            return false;
        }

        // [schema .] table [@link] [[AS] alias] from the token at i on; i ends behind it
        bool tableAt(size_t &i, TableRef &table) const
        {
            if (i >= m_tokens.size() || !m_tokens[i].word || endsTableList(m_tokens[i]))
                return false;
            table.group = m_tokens[i].group;
            table.start = m_tokens[i].start;
            table.table = stored(m_tokens[i++]);
            if (i + 1 < m_tokens.size() && m_tokens[i].text == "." && m_tokens[i + 1].word)
            {
                table.schema = table.table;
                table.table = stored(m_tokens[i + 1]);
                i += 2;
            }
            if (i + 1 < m_tokens.size() && m_tokens[i].text == "@" && m_tokens[i + 1].word)
                i += 2;
            alias(i, table);
            return true;
        }

        void alias(size_t &i, TableRef &table) const
        {
            if (i < m_tokens.size() && m_tokens[i].word && !m_tokens[i].quoted && same(m_tokens[i].text, "AS")
                    && i + 1 < m_tokens.size() && m_tokens[i + 1].word)
                ++i;
            if (i < m_tokens.size() && m_tokens[i].word && !endsTableList(m_tokens[i]))
                table.alias = stored(m_tokens[i++]);
        }

        void collectTables()
        {
            for (size_t i = 0; i < m_tokens.size(); ++i)
            {
                const Token &token = m_tokens[i];
                if (!token.word || token.quoted)
                    continue;
                const bool from = same(token.text, "FROM");
                if (!from && !same(token.text, "JOIN") && !same(token.text, "UPDATE") && !same(token.text, "INTO"))
                    continue;
                // FROM a, b c, (subquery) d
                size_t next = i + 1;
                for (;;)
                {
                    TableRef table;
                    if (next < m_tokens.size() && m_tokens[next].text == "(")
                    {
                        // a subquery: only its alias is known
                        const int group = m_tokens[next].group;
                        size_t close = next + 1;
                        while (close < m_tokens.size() && !(m_tokens[close].text == ")" && m_tokens[close].group == group))
                            ++close;
                        if (close >= m_tokens.size())
                            break;
                        next = close + 1;
                        table.group = group;
                        alias(next, table);
                        if (!table.alias.isEmpty())
                            m_tables.push_back(table);
                    }
                    else if (tableAt(next, table))
                    {
                        if (table.start != m_typedFrom)
                            m_tables.push_back(table);
                    }
                    else
                        break;
                    if (!from || next >= m_tokens.size() || m_tokens[next].text != ",")
                        break;
                    ++next;
                }
            }
        }

        // The table that a name before a dot stands for: an alias first, then a table by its own name
        const TableRef *tableFor(const Token &qualifier) const
        {
            const QString name = stored(qualifier);
            for (const TableRef &table : m_tables)
                if (visible(table) && table.alias == name)
                    return &table;
            for (const TableRef &table : m_tables)
                if (visible(table) && table.alias.isEmpty() && table.table == name && !table.table.isEmpty())
                    return &table;
            return nullptr;
        }

        // Whether the name of a table is what comes next behind the token at "at"
        bool tableExpected(int at) const
        {
            if (at < 0)
                return false;
            const Token &before = m_tokens[size_t(at)];
            if (before.word && !before.quoted)
                return same(before.text, "FROM") || same(before.text, "JOIN") || same(before.text, "UPDATE")
                       || same(before.text, "INTO") || same(before.text, "TABLE") || same(before.text, "DESCRIBE")
                       || same(before.text, "DESC");
            if (before.text != ",")
                return false;
            // a comma: in the list of FROM if that is the last clause begun in these parentheses
            for (int i = at - 1; i >= 0; --i)
            {
                const Token &token = m_tokens[size_t(i)];
                if (token.group != before.group || !token.word || token.quoted)
                    continue;
                if (same(token.text, "FROM"))
                    return true;
                if (endsTableList(token))
                    return false;
            }
            return false;
        }

        // A stored name as it is written into the text
        QString written(const QString &name) const
        {
            if (needsQuotes(name) || m_openQuote >= 0)
                return '"' + QString(name).replace('"', "\"\"") + '"';
            switch (m_options.identifierCase)
            {
                case toSqlFormatOptions::Upper:
                    return name;
                case toSqlFormatOptions::Lower:
                    return name.toLower();
                default:
                    break;
            }
            // in the case of what was typed so far: that of its first letter
            for (const QChar c : m_reference)
                if (c.isLetter())
                    return c.isLower() ? name.toLower() : name;
            return name;
        }

        const int m_cursor;
        const toCompletionSchema &m_schema;
        const toCompletionOptions m_options;
        std::vector<Token> m_tokens;
        QMap<int, int> m_groupParent, m_groupStart, m_groupEnd;
        QList<TableRef> m_tables;
        QString m_reference; // what was typed last, for the case of what is offered
        int m_group = 0;
        int m_typedFrom = 0;
        int m_openQuote = -1;   // where a name in double quotes that is not closed yet starts
        QString m_quotedPrefix; // what is typed of it
};

}

toCompletion toSqlComplete(const QString &text, int cursor, const toCompletionSchema &schema, const toCompletionOptions &options)
{
    return Completer(text, cursor, schema, options).complete();
}
