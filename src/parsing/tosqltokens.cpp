// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// the lexers' headers before Qt's: "emit" is a member there
#include "PlSqlLexer.h"
#include "mysqlgrammar/MySQLLexer.h"
#include "pggrammar/PostgreSQLLexer.h"

#include "parsing/tosqltokens.h"

#include <QtCore/QByteArray>

#include <vector>

namespace
{
    using toSqlTokens::Kind;

    // the kind of each type of token, by the name the grammar gives it
    std::vector<Kind> kinds(const antlr4::dfa::Vocabulary &vocabulary, toScriptSplit::Dialect dialect)
    {
        std::vector<Kind> all(vocabulary.getMaxTokenType() + 1, toSqlTokens::Code);
        for (size_t type = 0; type < all.size(); ++type)
        {
            const std::string_view name = vocabulary.getSymbolicName(type);
            const auto has = [name](std::string_view part) { return name.find(part) != std::string_view::npos; };
            Kind kind = toSqlTokens::Code;
            switch (dialect)
            {
                case toScriptSplit::Oracle:
                    if (name == "CHAR_STRING" || name == "NATIONAL_CHAR_STRING_LIT" || name == "BIT_STRING_LIT" || name == "HEX_STRING_LIT")
                        kind = toSqlTokens::Text;
                    else if (name == "DELIMITED_ID")
                        kind = toSqlTokens::Name;
                    else if (name == "SINGLE_LINE_COMMENT" || name == "MULTI_LINE_COMMENT")
                        kind = toSqlTokens::Comment;
                    else if (name == "SPACES")
                        kind = toSqlTokens::Blank;
                    else if (name == "TORA_OPEN_TAIL")
                        kind = toSqlTokens::OpenText; // or a comment: by how it begins
                    break;
                case toScriptSplit::MySql:
                    if (name == "SINGLE_QUOTED_TEXT" || name == "NCHAR_TEXT" || name == "DOUBLE_QUOTED_TEXT")
                        kind = toSqlTokens::Text;
                    else if (name == "BACK_TICK_QUOTED_ID")
                        kind = toSqlTokens::Name;
                    else if (name == "BLOCK_COMMENT" || name == "POUND_COMMENT" || name == "DASHDASH_COMMENT")
                        kind = toSqlTokens::Comment;
                    else if (name == "TORA_EXECUTABLE_COMMENT")
                        kind = toSqlTokens::Executable;
                    else if (name == "TORA_OPEN_EXECUTABLE_COMMENT")
                        kind = toSqlTokens::OpenExecutable;
                    else if (name == "INVALID_BLOCK_COMMENT")
                        kind = toSqlTokens::OpenComment;
                    else if (name == "TORA_OPEN_TAIL")
                        kind = toSqlTokens::OpenText;
                    else if (name == "WHITESPACE")
                        kind = toSqlTokens::Blank;
                    break;
                case toScriptSplit::Postgres:
                    if (name == "UnterminatedBlockComment")
                        kind = toSqlTokens::OpenComment;
                    else if (has("Unterminated"))
                        kind = toSqlTokens::OpenText;
                    else if (has("StringConstant") || has("DollarText"))
                        kind = toSqlTokens::Text;
                    else if (has("QuotedIdentifier") || name == "PLSQLIDENTIFIER")
                        kind = toSqlTokens::Name;
                    else if (name == "LineComment" || name == "BlockComment")
                        kind = toSqlTokens::Comment;
                    else if (name == "Whitespace" || name == "Newline")
                        kind = toSqlTokens::Blank;
                    break;
            }
            all[type] = kind;
        }
        return all;
    }

    size_t typeNamed(const antlr4::dfa::Vocabulary &vocabulary, std::string_view wanted)
    {
        for (size_t type = 0; type <= vocabulary.getMaxTokenType(); ++type)
            if (vocabulary.getSymbolicName(type) == wanted)
                return type;
        return antlr4::Token::INVALID_TYPE;
    }
}

struct toSqlTokens::Reader::Private
{
    const QString &text;
    toScriptSplit::Dialect dialect;
    int modes;
    QByteArray utf8;
    std::unique_ptr<antlr4::ANTLRInputStream> input;
    std::unique_ptr<antlr4::Lexer> lexer;
    toMySqlGrammar::MySQLLexer *mysql = nullptr;
    std::vector<Kind> kindOf;
    size_t dollarBegin = antlr4::Token::INVALID_TYPE, dollarEnd = antlr4::Token::INVALID_TYPE;
    // the UTF-16 offset of each code point, when they are not the same
    std::vector<qsizetype> units;
    // behind what next() has given
    qsizetype given = 0;
    // a token read ahead of a stretch the lexer did not know
    Token held;
    bool holds = false;
    bool ended = false;

    Private(const QString &t, toScriptSplit::Dialect dia, int m) : text(t), dialect(dia), modes(m) {}

    qsizetype unit(size_t codePoint) const
    {
        if (units.empty())
            return qsizetype(codePoint);
        return codePoint < units.size() ? units[codePoint] : text.size();
    }

    size_t codePoint(qsizetype at) const
    {
        if (units.empty())
            return size_t(at);
        return size_t(std::lower_bound(units.begin(), units.end(), at) - units.begin());
    }

    void makeLexer()
    {
        switch (dialect)
        {
            case toScriptSplit::Oracle:
            {
                auto made = std::make_unique<PlSqlLexer>(input.get());
                made->toraScript = true;
                lexer = std::move(made);
                break;
            }
            case toScriptSplit::MySql:
            {
                auto made = std::make_unique<toMySqlGrammar::MySQLLexer>(input.get());
                // as the client reads a script: no version decides what is code
                made->serverVersion = 80400;
                made->supportMle = false;
                made->toraScript = true;
                mysql = made.get();
                lexer = std::move(made);
                applyModes();
                break;
            }
            case toScriptSplit::Postgres:
                lexer = std::make_unique<toPgGrammar::PostgreSQLLexer>(input.get());
                break;
        }
        lexer->removeErrorListeners();
    }

    void applyModes()
    {
        if (!mysql)
            return;
        mysql->sqlModes.clear();
        if (modes & toScriptSplit::AnsiQuotes)
            mysql->sqlModes.insert(toMySqlGrammar::SqlMode::AnsiQuotes);
        if (modes & toScriptSplit::NoBackslashEscapes)
            mysql->sqlModes.insert(toMySqlGrammar::SqlMode::NoBackslashEscapes);
    }

    // the lexer's next token, PostgreSQL's dollar quotes as one
    Token lexed()
    {
        Token token;
        if (ended)
        {
            token.start = token.end = text.size();
            return token;
        }
        std::unique_ptr<antlr4::Token> read = lexer->nextToken();
        if (read->getType() == antlr4::Token::EOF)
        {
            ended = true;
            token.start = token.end = text.size();
            return token;
        }
        token.start = unit(read->getStartIndex());
        token.end = unit(read->getStopIndex() + 1);
        token.kind = read->getType() < kindOf.size() ? kindOf[read->getType()] : Code;
        if (dialect == toScriptSplit::Oracle && token.kind == OpenText && text.mid(token.start, 2) == QLatin1String("/*"))
            token.kind = OpenComment;
        else if (dialect == toScriptSplit::MySql && token.kind == Text && (modes & toScriptSplit::AnsiQuotes) && text.at(token.start) == '"')
            token.kind = Name;
        else if (dialect == toScriptSplit::MySql && token.kind == Code && token.end - token.start > 2 && text.at(token.end - 1) == '\'')
            token.kind = Text; // x'4D79', b'10'
        else if (read->getType() == dollarBegin)
        {
            token.kind = OpenText;
            for (;;)
            {
                read = lexer->nextToken();
                if (read->getType() == antlr4::Token::EOF)
                {
                    ended = true;
                    token.end = text.size();
                    break;
                }
                token.end = unit(read->getStopIndex() + 1);
                if (read->getType() == dollarEnd)
                {
                    token.kind = Text;
                    break;
                }
            }
        }
        return token;
    }
};

toSqlTokens::Reader::Reader(const QString &text, toScriptSplit::Dialect dialect, int textModes)
    : d(new Private(text, dialect, textModes))
{
    d->utf8 = text.toUtf8();
    d->input = std::make_unique<antlr4::ANTLRInputStream>(std::string_view(d->utf8.constData(), size_t(d->utf8.size())));
    bool pairs = false;
    for (qsizetype i = 0; i < text.size() && !pairs; ++i)
        pairs = text.at(i).isSurrogate();
    if (pairs)
    {
        d->units.reserve(size_t(text.size()));
        for (qsizetype i = 0; i < text.size(); ++i)
        {
            d->units.push_back(i);
            if (text.at(i).isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate())
                ++i;
        }
    }
    d->makeLexer();
    d->kindOf = kinds(d->lexer->getVocabulary(), dialect);
    if (dialect == toScriptSplit::Postgres)
    {
        d->dollarBegin = typeNamed(d->lexer->getVocabulary(), "BeginDollarStringConstant");
        d->dollarEnd = typeNamed(d->lexer->getVocabulary(), "EndDollarStringConstant");
    }
}

toSqlTokens::Reader::~Reader() = default;

toSqlTokens::Token toSqlTokens::Reader::next()
{
    Token token;
    if (d->holds)
    {
        token = d->held;
        d->holds = false;
    }
    else
        token = d->lexed();
    // what the lexer passed over without a token: blanks, or characters it does not know
    if (token.start > d->given)
    {
        qsizetype first = d->given, last = token.start;
        while (first < last && d->text.at(first).isSpace())
            ++first;
        while (last > first && d->text.at(last - 1).isSpace())
            --last;
        if (first < last)
        {
            d->held = token;
            d->holds = true;
            token.start = first;
            token.end = last;
            token.kind = Code;
        }
    }
    // a backslash command of psql is given with its line ends
    if (token.kind == Code)
        while (token.end > token.start + 1 && d->text.at(token.end - 1).isSpace())
            --token.end;
    d->given = token.end;
    return token;
}

void toSqlTokens::Reader::seek(qsizetype at)
{
    // a new lexer: the old one may hold tokens it has read ahead, and a state
    d->holds = false;
    d->ended = false;
    d->given = at;
    d->makeLexer();
    d->input->seek(d->codePoint(at));
}

void toSqlTokens::Reader::setModes(int textModes)
{
    d->modes = textModes;
    d->applyModes();
}
