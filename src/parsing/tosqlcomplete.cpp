// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Before any Qt header: ANTLR has members named "emit"
#include "PlSqlLexer.h"

#include "parsing/tosqlcomplete.h"
#include "parsing/tomysqlnames.h"
#include "parsing/topgnames.h"

#include <QtCore/QHash>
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
 *
 * A subquery in the FROM clause and a query of a WITH clause are tables too.
 * Their columns are what their select lists name.
 */
namespace
{

struct Token
{
    QString text;
    int start = 0, end = 0; // in QChars; end is behind the last one
    bool word = false;      // a name or a keyword
    bool quoted = false;    // a name in double quotes (MySQL: backticks)
    bool mysql = false;     // of MySQL's SQL
    bool postgres = false;  // of PostgreSQL's SQL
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
    int query = 0;         // for a subquery or a query of WITH: its parentheses
};

bool same(const QString &a, const char *b)
{
    return a.compare(QLatin1String(b), Qt::CaseInsensitive) == 0;
}

// The name as the database stores it: as written in quotes, in upper case
// otherwise; MySQL: as written, between backticks or not; PostgreSQL: in
// lower case outside quotes (letters beyond ASCII as written)
QString stored(const Token &token)
{
    if (token.quoted && token.mysql)
        return token.text.mid(1, token.text.size() - 2).replace("``", "`");
    if (token.quoted)
        return token.text.mid(1, token.text.size() - 2).replace("\"\"", "\"");
    if (token.postgres)
    {
        QString name = token.text;
        for (QChar &c : name)
            if (c >= 'A' && c <= 'Z')
                c = c.toLower();
        return name;
    }
    return token.mysql ? token.text : token.text.toUpper();
}

// MySQL's SQL as a text of the same length that the PL/SQL lexer reads with
// the same names, strings and comments in the same places: a name between
// backticks becomes one in double quotes, a string in double quotes or with
// backslash escapes an Oracle string, a comment from # one from --. What is
// in a string or comment is not looked at.
QString forLexer(const QString &text)
{
    QString out = text;
    const int n = int(text.size());
    for (int i = 0; i < n;)
    {
        const QChar c = text[i];
        if (c == '`')
        {
            out[i++] = '"';
            while (i < n)
            {
                if (text[i] == '`' && i + 1 < n && text[i + 1] == '`')
                {
                    out[i] = out[i + 1] = '"';
                    i += 2;
                }
                else if (text[i] == '`')
                {
                    out[i++] = '"';
                    break;
                }
                else
                {
                    if (text[i] == '"')
                        out[i] = 'x';
                    ++i;
                }
            }
        }
        else if (c == '\'' || c == '"')
        {
            out[i++] = '\'';
            while (i < n)
            {
                if (text[i] == '\\' && i + 1 < n)
                {
                    out[i] = out[i + 1] = 'x';
                    i += 2;
                }
                else if (text[i] == c && i + 1 < n && text[i + 1] == c)
                {
                    out[i] = out[i + 1] = 'x';
                    i += 2;
                }
                else if (text[i] == c)
                {
                    out[i++] = '\'';
                    break;
                }
                else
                {
                    if (text[i] == '\'')
                        out[i] = 'x';
                    ++i;
                }
            }
        }
        else if (c == '#')
        {
            out[i] = i + 1 < n && text[i + 1] != '\n' ? '-' : ' ';
            if (i + 1 < n && text[i + 1] != '\n')
                out[i + 1] = '-';
            while (i < n && text[i] != '\n')
                ++i;
        }
        else if (c == '-' && i + 1 < n && text[i + 1] == '-' && i + 2 < n && text[i + 2] != ' ' && text[i + 2] != '\t'
                 && text[i + 2] != '\n')
        {
            // MySQL: "--" starts a comment only before a space; "a--b" is a minus a negative b
            out[i + 1] = ' ';
            i += 2;
        }
        else
            ++i;
    }
    return out;
}

// PostgreSQL's SQL as a text of the same length that the PL/SQL lexer reads
// with the same names, strings and comments in the same places: a string
// with backslash escapes (E'...') or in dollar quotes ($$...$$, $tag$...$tag$)
// becomes an Oracle string, and a cast (::) a concatenation. Names in double
// quotes and comments are as in Oracle. What is in a string or comment is
// not looked at.
QString forPgLexer(const QString &text)
{
    QString out = text;
    const int n = int(text.size());
    const auto wordChar = [](QChar c)
    {
        return c.isLetterOrNumber() || c == '_' || c == '$';
    };
    for (int i = 0; i < n;)
    {
        const QChar c = text[i];
        if (c == '-' && i + 1 < n && text[i + 1] == '-')
        {
            while (i < n && text[i] != '\n')
                ++i;
        }
        else if (c == '/' && i + 1 < n && text[i + 1] == '*')
        {
            const int end = int(text.indexOf("*/", i + 2));
            i = end < 0 ? n : end + 2;
        }
        else if (c == '"')
        {
            ++i;
            while (i < n && !(text[i] == '"' && !(i + 1 < n && text[i + 1] == '"')))
                i += text[i] == '"' ? 2 : 1;
            ++i;
        }
        else if (c == '\'')
        {
            // E'...' takes backslash escapes
            const bool escapes = i > 0 && (text[i - 1] == 'E' || text[i - 1] == 'e') && (i < 2 || !wordChar(text[i - 2]));
            ++i;
            while (i < n)
            {
                if (escapes && text[i] == '\\' && i + 1 < n)
                {
                    out[i] = out[i + 1] = 'x';
                    i += 2;
                }
                else if (text[i] == '\'' && i + 1 < n && text[i + 1] == '\'')
                    i += 2;
                else if (text[i] == '\'')
                {
                    ++i;
                    break;
                }
                else
                    ++i;
            }
        }
        else if (c == '$' && (i == 0 || !wordChar(text[i - 1])))
        {
            // $tag$ ... $tag$, the tag a name or nothing
            int j = i + 1;
            while (j < n && (text[j].isLetterOrNumber() || text[j] == '_') && !(j == i + 1 && text[j].isDigit()))
                ++j;
            if (j < n && text[j] == '$')
            {
                const QString tag = text.mid(i, j - i + 1);
                const int end = int(text.indexOf(tag, j + 1));
                const int stop = end < 0 ? n : end + int(tag.size());
                out[i] = '\'';
                for (int k = i + 1; k < stop - 1; ++k)
                    if (out[k] != '\n')
                        out[k] = 'x';
                if (end >= 0)
                    out[stop - 1] = '\'';
                else if (stop - 1 > i)
                    out[stop - 1] = 'x';
                i = stop;
            }
            else
                ++i;
        }
        else if (c == ':' && i + 1 < n && text[i + 1] == ':')
        {
            out[i] = out[i + 1] = '|';
            i += 2;
        }
        else
            ++i;
    }
    return out;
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
            QString lexed = options.mysql ? forLexer(text) : options.postgres ? forPgLexer(text) : text;
            // (MySQL: counted in the text for the lexer, where a backtick in
            // a string or comment is no quote and a name's is a double one)
            const int lineStart = int(text.lastIndexOf('\n', qMax(0, m_cursor - 1))) + 1;
            const QString line = (options.mysql || options.postgres ? lexed : text).mid(lineStart, m_cursor - lineStart);
            if (line.count('"') % 2 == 1)
            {
                m_openQuote = lineStart + int(line.lastIndexOf('"'));
                for (int i = m_openQuote; i < m_cursor; ++i)
                    lexed[i] = 'x';
                m_quotedPrefix = text.mid(m_openQuote + 1, m_cursor - m_openQuote - 1);
            }
            // MySQL: the words are taken from the text as written (backticks)
            QString named = text;
            if (options.mysql && m_openQuote >= 0)
                for (int i = m_openQuote; i < m_cursor; ++i)
                    named[i] = 'x';
            tokenize(lexed, options.mysql ? named : lexed);
        }

        toCompletion complete()
        {
            toCompletion result;
            result.replaceFrom = result.replaceTo = m_cursor;

            // nothing is completed inside a string or a comment
            for (const auto &range : m_closed)
                if (range.first < m_cursor && m_cursor < range.second)
                    return result;
            for (const auto &range : m_toLineEnd)
                if (range.first < m_cursor && m_cursor <= range.second)
                    return result;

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
            // failing that, the word typed last before it
            for (int i = at; m_reference.isEmpty() && i >= 0; --i)
                if (m_tokens[i].word && !m_tokens[i].quoted)
                    m_reference = m_tokens[i].text;

            // what is being typed may look like a table of the statement itself: "from hr."
            m_typedFrom = qualifiers.isEmpty() ? result.replaceFrom : qualifiers.first().start;
            collectTables();

            // the call the cursor is in, if it is one of a known routine
            const QList<toCompletionSchema::Routine> called = calledRoutines(result);

            QStringList names, qualified;
            if (qualifiers.size() == 1)
            {
                const QString name = stored(qualifiers[0]);
                const TableRef *table = tableFor(qualifiers[0]);
                if (table)
                {
                    result.kind = toCompletion::Columns;
                    names = columnsOf(*table);
                    noteColumns(*table);
                }
                else if (m_schema.hasSchema(name))
                {
                    result.kind = toCompletion::Objects;
                    names = m_schema.objects(name);
                    m_objectsOf = name;
                }
                else
                {
                    // a table that the statement does not name yet, or a package
                    result.kind = toCompletion::Columns;
                    names = m_schema.columns(m_options.currentSchema, name);
                    noteColumns(m_options.currentSchema, name);
                    if (names.isEmpty())
                    {
                        result.kind = toCompletion::Members;
                        names = memberNames(m_options.currentSchema, name);
                    }
                }
            }
            else if (qualifiers.size() == 2)
            {
                result.kind = toCompletion::Columns;
                names = m_schema.columns(stored(qualifiers[0]), stored(qualifiers[1]));
                noteColumns(stored(qualifiers[0]), stored(qualifiers[1]));
                if (names.isEmpty())
                {
                    result.kind = toCompletion::Members;
                    names = memberNames(stored(qualifiers[0]), stored(qualifiers[1]));
                }
            }
            else if (qualifiers.isEmpty() && tableExpected(at))
            {
                result.kind = toCompletion::Objects;
                names = m_schema.objects(m_options.currentSchema);
                m_objectsOf = m_options.currentSchema;
            }
            else if (qualifiers.isEmpty() && !called.isEmpty() && at >= 0
                     && (m_tokens[size_t(at)].text == "," || m_tokens[size_t(at)].end == result.callAt + 1)
                     && m_tokens[size_t(at)].end <= result.replaceFrom
                     && !(names = parameterNames(called, prefix)).isEmpty())
            {
                // At the start of an argument: the parameters not given yet, as "name => "
                result.kind = toCompletion::Parameters;
                for (const QString &name : std::as_const(names))
                {
                    toCompletionItem entry = m_noted.value(name);
                    entry.text = written(name) + " => ";
                    entry.kind = toCompletionItem::Parameter;
                    result.items << entry.text;
                    result.entries << entry;
                }
                return result;
            }
            else if (qualifiers.isEmpty())
            {
                const QString clause = clauseAt(at);
                const bool behindOn = at >= 0 && m_tokens[size_t(at)].word && same(m_tokens[size_t(at)].text, "ON");
                QStringList conditions;
                if (behindOn && prefix.isEmpty())
                    conditions = joinConditions();
                if (!conditions.isEmpty())
                {
                    result.kind = toCompletion::Conditions;
                    result.items = conditions;
                    for (const QString &condition : std::as_const(conditions))
                    {
                        toCompletionItem entry;
                        entry.text = condition;
                        entry.kind = toCompletionItem::Condition;
                        result.entries << entry;
                    }
                    return result;
                }
                // The columns of the tables of the statement, and the names to
                // reach them by. Not where a table or its alias is being
                // written, and not without a table to take them from.
                if (clause != "FROM" && clause != "JOIN" && clause != "INTO")
                {
                    QList<const TableRef*> tables;
                    for (const TableRef &table : m_tables)
                        if (visible(table))
                            tables << &table;
                    QMap<QString, int> owners; // how many tables have a column of the name
                    for (const TableRef *table : std::as_const(tables))
                        for (const QString &column : columnsOf(*table))
                            ++owners[column];
                    for (const TableRef *table : std::as_const(tables))
                    {
                        if (tables.size() > 1 || !prefix.isEmpty())
                        {
                            names << nameOf(*table);
                            toCompletionItem alias;
                            alias.kind = toCompletionItem::Alias;
                            alias.detail = table->query ? QString() : table->table;
                            if (!m_noted.contains(nameOf(*table)))
                                m_noted.insert(nameOf(*table), alias);
                        }
                        noteColumns(*table);
                        for (const QString &column : columnsOf(*table))
                        {
                            if (owners.value(column) > 1 && column.startsWith(prefix, Qt::CaseInsensitive))
                            {
                                // in several tables: offered once for each, with the table
                                const QString text = written(nameOf(*table)) + "." + written(column);
                                qualified << text;
                                toCompletionItem entry = columnEntry(*table, column);
                                entry.text = text;
                                m_qualified.insert(text, entry);
                            }
                            else
                                names << column;
                        }
                    }
                    if (!names.isEmpty() || !qualified.isEmpty())
                        result.kind = toCompletion::Names;
                }
            }

            QSet<QString> seen;
            for (const QString &name : std::as_const(names))
            {
                if (!name.startsWith(prefix, Qt::CaseInsensitive) || seen.contains(name))
                    continue;
                seen.insert(name);
                result.items << written(name);
                toCompletionItem entry = m_noted.value(name);
                entry.text = written(name);
                if (result.kind == toCompletion::Objects)
                    entry.kind = kindOf(m_schema.objectType(m_objectsOf, name));
                else if (result.kind == toCompletion::Columns && entry.kind == toCompletionItem::Other)
                    entry.kind = toCompletionItem::Column;
                m_qualified.insert(entry.text, entry);
            }
            result.items << qualified;
            // columns stay in the order of their tables; objects go by name
            if (result.kind == toCompletion::Objects)
                std::sort(result.items.begin(), result.items.end(), [](const QString &a, const QString &b)
                {
                    return a.compare(b, Qt::CaseInsensitive) < 0;
                });
            if (result.items.isEmpty())
                result.kind = toCompletion::None;
            for (const QString &item : std::as_const(result.items))
                result.entries << m_qualified.value(item);
            return result;
        }

    private:
        // "text" is what the lexer reads, "words" what the tokens are given
        // as their text (the same length)
        void tokenize(const QString &text, const QString &words)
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
                if (lexed->getType() == antlr4::Token::EOF)
                    continue;
                const int startAt = position(lexed->getStartIndex()), endAt = position(lexed->getStopIndex() + 1);
                if (lexed->getType() == PlSqlLexer::SINGLE_LINE_COMMENT || lexed->getType() == PlSqlLexer::REMARK_COMMENT)
                    m_toLineEnd.push_back({ startAt + 1, endAt });
                else if (lexed->getType() == PlSqlLexer::MULTI_LINE_COMMENT || lexed->getType() == PlSqlLexer::CHAR_STRING)
                    m_closed.push_back({ startAt, endAt });
                if (lexed->getChannel() != antlr4::Token::DEFAULT_CHANNEL)
                    continue;
                Token token;
                token.start = position(lexed->getStartIndex());
                token.end = position(lexed->getStopIndex() + 1);
                token.text = words.mid(token.start, token.end - token.start);
                token.quoted = lexed->getType() == PlSqlLexer::DELIMITED_ID;
                token.mysql = m_options.mysql;
                token.postgres = m_options.postgres;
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

        // WITH name AS ( ... ), name AS ( ... ): the names and their parentheses
        void collectWithQueries()
        {
            for (size_t i = 0; i + 2 < m_tokens.size(); ++i)
            {
                const Token &name = m_tokens[i];
                if (!name.word || !(m_tokens[i + 1].word && same(m_tokens[i + 1].text, "AS")) || m_tokens[i + 2].text != "(")
                    continue;
                const bool first = i > 0 && m_tokens[i - 1].word && same(m_tokens[i - 1].text, "WITH");
                const bool further = i > 1 && m_tokens[i - 1].text == "," && m_tokens[i - 2].text == ")";
                if ((first || further) && i + 3 < m_tokens.size())
                    m_withQueries.insert(stored(name), m_tokens[i + 3].group);
            }
        }

        // The columns of a table of the statement
        QStringList columnsOf(const TableRef &table, int depth = 0) const
        {
            if (table.query == 0)
                return m_schema.columns(table.schema.isEmpty() ? m_options.currentSchema : table.schema, table.table);
            if (depth > 8)
                return QStringList(); // a query of WITH that names itself

            // What the select list of the query names. Only the tokens right
            // in its parentheses count; those of calls and subqueries inside
            // stand in parentheses of their own.
            QStringList names;
            std::vector<const Token*> item;
            bool inList = false;
            const auto finish = [&]
            {
                if (item.empty())
                    return;
                const Token &last = *item.back();
                if (last.text == "*")
                {
                    // all columns: of one table if it is "t.*", else of every table of the query
                    const Token *owner = item.size() >= 3 && item[item.size() - 2]->text == "." ? item[item.size() - 3] : nullptr;
                    for (const TableRef &inner : m_tables)
                        if (inner.group == table.query
                                && (!owner || stored(*owner) == (inner.alias.isEmpty() ? inner.table : inner.alias)))
                            names << columnsOf(inner, depth + 1);
                }
                else if (last.word)
                    names << stored(last);
                item.clear();
            };
            for (const Token &token : m_tokens)
            {
                if (token.group != table.query)
                    continue;
                if (token.word && !token.quoted && same(token.text, "SELECT"))
                {
                    if (inList || !names.isEmpty())
                        break; // the second query of a UNION names the same columns
                    inList = true;
                }
                else if (inList && token.word && !token.quoted && same(token.text, "FROM"))
                {
                    finish();
                    inList = false;
                }
                else if (inList && token.text == ",")
                    finish();
                else if (inList)
                    item.push_back(&token);
            }
            finish();
            return names;
        }

        // What a list of offers shows beside the columns of a table: their types, and which are of the primary key
        void noteColumns(const QString &schema, const QString &object)
        {
            const QStringList columns = m_schema.columns(schema, object), types = m_schema.columnTypes(schema, object);
            const QStringList key = m_schema.primaryKey(schema, object);
            for (qsizetype i = 0; i < columns.size(); ++i)
            {
                if (m_noted.contains(columns[i]))
                    continue; // the first table that has the name
                toCompletionItem entry;
                entry.kind = toCompletionItem::Column;
                entry.detail = types.value(i);
                entry.key = key.contains(columns[i]);
                m_noted.insert(columns[i], entry);
            }
        }

        // The same for one column of one table: a name that several tables have differs between them
        toCompletionItem columnEntry(const TableRef &table, const QString &column) const
        {
            toCompletionItem entry;
            entry.kind = toCompletionItem::Column;
            if (table.query != 0)
                return entry;
            const QString schema = table.schema.isEmpty() ? m_options.currentSchema : table.schema;
            entry.detail = m_schema.columnTypes(schema, table.table).value(m_schema.columns(schema, table.table).indexOf(column));
            entry.key = m_schema.primaryKey(schema, table.table).contains(column);
            return entry;
        }

        void noteColumns(const TableRef &table)
        {
            if (table.query == 0)
            {
                noteColumns(table.schema.isEmpty() ? m_options.currentSchema : table.schema, table.table);
                return;
            }
            for (const QString &column : columnsOf(table))
                if (!m_noted.contains(column))
                {
                    toCompletionItem entry;
                    entry.kind = toCompletionItem::Column;
                    m_noted.insert(column, entry);
                }
        }

        static toCompletionItem::Kind kindOf(const QString &objectType)
        {
            if (objectType == "TABLE")
                return toCompletionItem::Table;
            if (objectType == "VIEW" || objectType == "MATERIALIZED VIEW")
                return toCompletionItem::View;
            if (objectType == "PACKAGE" || objectType == "PACKAGE BODY")
                return toCompletionItem::Package;
            if (objectType == "PROCEDURE")
                return toCompletionItem::Procedure;
            if (objectType == "FUNCTION")
                return toCompletionItem::Function;
            if (objectType == "SYNONYM")
                return toCompletionItem::Synonym;
            if (objectType == "SEQUENCE")
                return toCompletionItem::Sequence;
            if (objectType == "TYPE")
                return toCompletionItem::Type;
            return toCompletionItem::Other;
        }

        // What a procedure or function takes, as a list shows it beside the name
        static QString signature(const toCompletionSchema::Routine &routine)
        {
            QStringList parameters;
            for (const toCompletionSchema::Parameter &parameter : routine.parameters)
                parameters << parameter.name + " " + parameter.mode + " " + parameter.type;
            return "(" + parameters.join(", ") + ")" + (routine.returns.isEmpty() ? QString() : " RETURN " + routine.returns);
        }

        // The names of the procedures and functions of a package, each once
        QStringList memberNames(const QString &schema, const QString &package)
        {
            QStringList names;
            for (const toCompletionSchema::Routine &routine : m_schema.routines(schema, package, QString()))
            {
                if (names.contains(routine.name))
                {
                    // one more of the same name: the first one's signature is shown, and that there are more
                    if (!m_noted[routine.name].detail.endsWith(QStringLiteral(" ...")))
                        m_noted[routine.name].detail += QStringLiteral(" ...");
                    continue;
                }
                names << routine.name;
                toCompletionItem entry;
                entry.kind = routine.returns.isEmpty() ? toCompletionItem::Procedure : toCompletionItem::Function;
                entry.detail = signature(routine);
                m_noted.insert(routine.name, entry);
            }
            return names;
        }

        // The routines that the call around the cursor may be of; sets the call tips
        QList<toCompletionSchema::Routine> calledRoutines(toCompletion &result) const
        {
            QList<toCompletionSchema::Routine> routines;
            if (m_group == 0)
                return routines;
            // the parenthesis that opens the cursor's group, and the name before it
            size_t open = 0;
            while (open < m_tokens.size() && !(m_tokens[open].text == "(" && m_tokens[open].end == m_groupStart.value(m_group)))
                ++open;
            if (open == 0 || open >= m_tokens.size() || !m_tokens[open - 1].word)
                return routines;
            QList<Token> name { m_tokens[open - 1] };
            for (size_t i = open - 1; i >= 2 && m_tokens[i - 1].text == "." && m_tokens[i - 2].word && name.size() < 3; i -= 2)
                name.prepend(m_tokens[i - 2]);

            if (name.size() == 1)
            {
                if (m_options.unqualifiedCalls)
                    routines = m_schema.routines(m_options.currentSchema, QString(), stored(name[0]));
            }
            else if (name.size() == 2)
            {
                // package.routine, or schema.routine
                routines = m_schema.routines(m_options.currentSchema, stored(name[0]), stored(name[1]));
                if (routines.isEmpty() && m_schema.hasSchema(stored(name[0])))
                    routines = m_schema.routines(stored(name[0]), QString(), stored(name[1]));
            }
            else
                routines = m_schema.routines(stored(name[0]), stored(name[1]), stored(name[2]));

            for (const toCompletionSchema::Routine &routine : std::as_const(routines))
            {
                QStringList parameters;
                for (const toCompletionSchema::Parameter &parameter : routine.parameters)
                    parameters << parameter.name + " " + parameter.mode + " " + parameter.type
                                  + (parameter.hasDefault ? QStringLiteral(" DEFAULT") : QString());
                result.callTips << routine.name + "(" + parameters.join(", ") + ")"
                                   + (routine.returns.isEmpty() ? QString() : " RETURN " + routine.returns);
            }
            if (!routines.isEmpty())
                result.callAt = m_tokens[open].start;
            return routines;
        }

        // The parameters of the routines called that the call does not name yet
        QStringList parameterNames(const QList<toCompletionSchema::Routine> &routines, const QString &prefix)
        {
            QSet<QString> given;
            for (size_t i = 0; i + 2 < m_tokens.size(); ++i)
                if (m_tokens[i].group == m_group && m_tokens[i].word && m_tokens[i + 1].text == "=" && m_tokens[i + 2].text == ">")
                    given.insert(stored(m_tokens[i]));
            QStringList names;
            for (const toCompletionSchema::Routine &routine : routines)
                for (const toCompletionSchema::Parameter &parameter : routine.parameters)
                    if (!given.contains(parameter.name) && !names.contains(parameter.name)
                            && parameter.name.startsWith(prefix, Qt::CaseInsensitive))
                    {
                        names << parameter.name;
                        toCompletionItem entry;
                        entry.detail = parameter.mode + " " + parameter.type;
                        m_noted.insert(parameter.name, entry);
                    }
            return names;
        }

        // The clause the place behind the token "at" is in: the last keyword
        // that starts a clause in the same parentheses
        QString clauseAt(int at) const
        {
            static const char *const clauses[] = {
                "SELECT", "FROM", "JOIN", "ON", "WHERE", "GROUP", "HAVING", "ORDER", "SET", "VALUES", "CONNECT", "START", "INTO", "USING"
            };
            for (int i = at; i >= 0; --i)
            {
                const Token &token = m_tokens[size_t(i)];
                if (token.group != m_group || !token.word || token.quoted)
                    continue;
                for (const char *clause : clauses)
                    if (same(token.text, clause))
                        return QLatin1String(clause);
            }
            return QString();
        }

        // The name a table is reached by in the statement
        static QString nameOf(const TableRef &table)
        {
            return table.alias.isEmpty() ? table.table : table.alias;
        }

        // Join conditions for two tables without a foreign key between them:
        // columns of the same name. A column that most tables of the schema
        // have, a version or audit column, is no reason to join and is left
        // out. Columns of a primary key or unique index come first: a key
        // that both tables have whole as one condition, then the single
        // columns of keys, then the rest.
        template<class Condition>
        QStringList sameNameConditions(const TableRef &joined, const TableRef &other, const Condition &condition) const
        {
            const auto schemaOf = [this](const TableRef &table)
            {
                return table.schema.isEmpty() ? m_options.currentSchema : table.schema;
            };
            QStringList common, everywhere;
            QList<QStringList> keys;
            for (const TableRef *table : { &joined, &other })
                if (table->query == 0)
                {
                    everywhere << m_schema.commonColumns(schemaOf(*table), table->table);
                    keys << m_schema.uniqueKeys(schemaOf(*table), table->table);
                }
            const QStringList theirs = columnsOf(other);
            for (const QString &column : columnsOf(joined))
                if (theirs.contains(column) && !everywhere.contains(column))
                    common << column;

            QStringList conditions, inKeys;
            for (const QStringList &key : std::as_const(keys))
            {
                bool whole = !key.isEmpty();
                for (const QString &column : key)
                {
                    whole = whole && common.contains(column);
                    if (common.contains(column) && !inKeys.contains(column))
                        inKeys << column;
                }
                if (whole)
                    conditions << condition(joined, key, other, key);
            }
            for (const QString &column : std::as_const(inKeys))
                conditions << condition(joined, { column }, other, { column });
            for (const QString &column : std::as_const(common))
                if (!inKeys.contains(column))
                    conditions << condition(joined, { column }, other, { column });
            conditions.removeDuplicates();
            return conditions;
        }

        // The conditions that join the table named last before the cursor to
        // the ones before it: by foreign keys where they are known, else by
        // columns of the same name.
        QStringList joinConditions() const
        {
            const TableRef *joined = nullptr;
            for (const TableRef &table : m_tables)
                if (table.group == m_group && table.start < m_typedFrom && (!joined || table.start > joined->start))
                    joined = &table;
            if (!joined)
                return QStringList();
            const QString conjunction = written(QStringLiteral("AND"));
            const auto schemaOf = [this](const TableRef &table)
            {
                return table.schema.isEmpty() ? m_options.currentSchema : table.schema;
            };
            const auto condition = [&](const TableRef &a, const QStringList &ac, const TableRef &b, const QStringList &bc)
            {
                QStringList parts;
                for (qsizetype i = 0; i < ac.size() && i < bc.size(); ++i)
                    parts << written(nameOf(a)) + "." + written(ac[i]) + " = " + written(nameOf(b)) + "." + written(bc[i]);
                return parts.join(" " + conjunction + " ");
            };

            QStringList conditions;
            for (const TableRef &other : m_tables)
            {
                if (!visible(other) || other.group != m_group || other.start >= joined->start)
                    continue;
                QStringList byKey;
                if (joined->query == 0 && other.query == 0)
                {
                    for (const toCompletionSchema::ForeignKey &key : m_schema.foreignKeys(schemaOf(*joined), joined->table))
                        if (key.table == other.table && key.schema == schemaOf(other))
                            byKey << condition(*joined, key.columns, other, key.referenced);
                    for (const toCompletionSchema::ForeignKey &key : m_schema.foreignKeys(schemaOf(other), other.table))
                        if (key.table == joined->table && key.schema == schemaOf(*joined))
                            byKey << condition(*joined, key.referenced, other, key.columns);
                }
                if (byKey.isEmpty())
                    byKey = sameNameConditions(*joined, other, condition);
                conditions << byKey;
            }
            return conditions;
        }

        void collectTables()
        {
            collectWithQueries();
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
                        table.query = m_tokens[next + 1].group;
                        table.start = m_tokens[next].start;
                        next = close + 1;
                        table.group = group;
                        alias(next, table);
                        if (!table.alias.isEmpty())
                            m_tables.push_back(table);
                    }
                    else if (tableAt(next, table))
                    {
                        if (table.schema.isEmpty())
                            table.query = m_withQueries.value(table.table);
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
            // MySQL: as stored, between backticks where needed
            if (m_options.mysql)
                return m_openQuote >= 0 || toMySqlNames::needsQuotes(name)
                       ? QChar('`') + QString(name).replace('`', "``") + QChar('`') : name;
            // PostgreSQL: stored in lower case, so written in the case the
            // option asks for unless it needs quotes
            if (m_options.postgres)
            {
                if (toPgNames::needsQuotes(name) || m_openQuote >= 0)
                    return '"' + QString(name).replace('"', "\"\"") + '"';
                if (m_options.identifierCase == toSqlFormatOptions::Upper)
                    return name.toUpper();
                if (m_options.identifierCase == toSqlFormatOptions::Unchanged)
                    for (const QChar c : m_reference)
                        if (c.isLetter())
                            return c.isUpper() ? name.toUpper() : name;
                return name;
            }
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
        // strings and comments: closed ones, and comments up to the end of the line
        std::vector<std::pair<int, int> > m_closed, m_toLineEnd;
        QList<TableRef> m_tables;
        QMap<QString, int> m_withQueries;
        QString m_reference; // what was typed last, for the case of what is offered
        int m_group = 0;
        int m_typedFrom = 0;
        // What a list of offers shows beside a name: by the stored name, and by the text offered
        QHash<QString, toCompletionItem> m_noted, m_qualified;
        QString m_objectsOf;    // the schema whose objects are offered
        int m_openQuote = -1;   // where a name in double quotes that is not closed yet starts
        QString m_quotedPrefix; // what is typed of it
};

}

toCompletion toSqlComplete(const QString &text, int cursor, const toCompletionSchema &schema, const toCompletionOptions &options)
{
    return Completer(text, cursor, schema, options).complete();
}
