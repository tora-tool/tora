// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// the grammars first: Qt makes "emit" a word of its own
#include "parsing/tomysqlparse.h"
#include "pggrammar/PostgreSQLLexer.h"

#include "parsing/tosqlwrites.h"
#include "core/topgstatement.h"

#include <QtCore/QRegularExpression>

namespace
{
    bool writeVerb(const QStringList &tokens, qsizetype at)
    {
        if (at >= tokens.size())
            return false;
        const QString &word = tokens.at(at);
        return word == "INSERT" || word == "UPDATE" || word == "DELETE"
               || (word == "MERGE" && at + 1 < tokens.size() && tokens.at(at + 1) == "INTO");
    }

    // past the bracket opened at `at`
    qsizetype pastBracket(const QStringList &tokens, qsizetype at)
    {
        int depth = 0;
        for (; at < tokens.size(); ++at)
        {
            if (tokens.at(at) == "(")
                ++depth;
            else if (tokens.at(at) == ")" && --depth == 0)
                return at + 1;
        }
        return tokens.size();
    }

    // Whether the statement that begins at `at` writes: by its verb, or, a
    // WITH, by its queries and the statement after them. What cannot be
    // read is a read.
    bool statementWrites(const QStringList &tokens, qsizetype at, int depth = 0)
    {
        const qsizetype size = tokens.size();
        if (at >= size || tokens.at(at) != "WITH")
            return writeVerb(tokens, at);
        if (depth > 20)
            return false;
        ++at;
        if (at < size && tokens.at(at) == "RECURSIVE")
            ++at;
        for (;;)
        {
            // name [(columns)] AS [[NOT] MATERIALIZED] (query)
            ++at;
            if (at < size && tokens.at(at) == "(")
                at = pastBracket(tokens, at);
            if (at >= size || tokens.at(at) != "AS")
                return false;
            ++at;
            if (at < size && tokens.at(at) == "NOT")
                ++at;
            if (at < size && tokens.at(at) == "MATERIALIZED")
                ++at;
            if (at >= size || tokens.at(at) != "(")
                return false;
            if (statementWrites(tokens, at + 1, depth + 1))
                return true;
            at = pastBracket(tokens, at);
            // SEARCH and CYCLE clauses of a recursive query name columns only
            if (at < size && (tokens.at(at) == "SEARCH" || tokens.at(at) == "CYCLE"))
            {
                static const QStringList beforeName{"SEARCH", "CYCLE", "BY", "SET", "USING", "TO", "DEFAULT", ","};
                for (++at; at < size; ++at)
                {
                    const QString &word = tokens.at(at);
                    if (word == "," && at + 2 < size && (tokens.at(at + 2) == "AS" || tokens.at(at + 2) == "("))
                        break; // the next query of the WITH (a list of columns goes on with "," or SET)
                    if (!beforeName.contains(tokens.at(at - 1))
                            && (word == "(" || word == "SELECT" || word == "VALUES" || word == "TABLE" || word == "WITH" || writeVerb(tokens, at)))
                        break;
                }
            }
            if (at >= size || tokens.at(at) != ",")
                break;
            ++at;
        }
        return statementWrites(tokens, at, depth + 1);
    }
}


namespace
{
    // `keyword`: whether a token of that type is a keyword or a sign of the
    // grammar; texts, names and numbers are not, whatever they hold
    template <class Lexer, class Keyword>
    QStringList wordsOf(Lexer &lexer, antlr4::CommonTokenStream &stream, Keyword keyword, bool booleans = false)
    {
        static const QRegularExpression word("^[A-Za-z_][A-Za-z0-9_$]*$");
        // PostgreSQL: the value of an option, as the server reads one
        static const QRegularExpression yes("^(?:1|'(?:true|on)')$", QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression no("^(?:0|'(?:false|off)')$", QRegularExpression::CaseInsensitiveOption);
        QStringList found;
        for (const antlr4::Token *token : stream.getTokens())
        {
            if (token->getType() == antlr4::Token::EOF || token->getChannel() != antlr4::Token::DEFAULT_CHANNEL)
                continue;
            const QString text = QString::fromStdString(token->getText());
            if (!keyword(QString::fromUtf8(lexer.getVocabulary().getSymbolicName(token->getType()))))
                found << (booleans && yes.match(text).hasMatch() ? "?TRUE" : booleans && no.match(text).hasMatch() ? "?FALSE" : "?");
            else if (text == "(" || text == ")" || text == ",")
                found << text;
            else
                found << (word.match(text).hasMatch() ? text.toUpper() : QString("?"));
        }
        return found;
    }
}

QStringList toSqlWrites::postgresWords(const QString &sql)
{
    try
    {
        return toPgStatement::words(tokens(sql, Postgres));
    }
    catch (...)
    {
    }
    return toPgStatement::words(toPgStatement::tokens(sql));
}

QStringList toSqlWrites::tokens(const QString &sql, Dialect dialect, int mysqlVersion, bool ansiQuotes, bool noBackslashEscapes)
{
    const QByteArray utf8 = sql.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    if (dialect == MySql)
    {
        toMySqlParse::MySQLLexer lexer(&input);
        lexer.removeErrorListeners();
        toMySqlParse::setUp(lexer, nullptr, mysqlVersion, ansiQuotes, noBackslashEscapes);
        antlr4::CommonTokenStream stream(&lexer);
        stream.fill();
        toMySqlParse::prepare(stream, ansiQuotes);
        return wordsOf(lexer, stream, [](const QString &name) { return name.endsWith("_SYMBOL"); });
    }
    toPgGrammar::PostgreSQLLexer lexer(&input);
    lexer.removeErrorListeners();
    antlr4::CommonTokenStream stream(&lexer);
    stream.fill();
    // the grammar names keywords and signs in capitals, and Identifier,
    // StringConstant, DollarText and their like in mixed case
    static const QRegularExpression capitals("^[A-Z0-9_]+$");
    return wordsOf(lexer, stream, [](const QString &name) { return capitals.match(name).hasMatch(); }, true);
}

bool toSqlWrites::with(const QString &sql, Dialect dialect, int mysqlVersion, bool ansiQuotes, bool noBackslashEscapes)
{
    // Oracle has no WITH that writes: INSERT, UPDATE, DELETE and MERGE come first there
    if (dialect == Oracle)
        return false;
    try
    {
        const QStringList found = tokens(sql, dialect, mysqlVersion, ansiQuotes, noBackslashEscapes);
        return !found.isEmpty() && found.first() == "WITH" && statementWrites(found, 0);
    }
    catch (...)
    {
        return false;
    }
}

bool toSqlWrites::withInEveryMode(const QString &sql, int mysqlVersion)
{
    for (const bool ansiQuotes : { false, true })
        for (const bool noBackslashEscapes : { false, true })
            if (!with(sql, MySql, mysqlVersion, ansiQuotes, noBackslashEscapes))
                return false;
    return true;
}
