// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// antlr before Qt: Qt's "emit" is a name in antlr's headers
#include "PlSqlLexer.h"
#include "PlSqlParser.h"
#include "pggrammar/PostgreSQLLexer.h"
#include "pggrammar/PostgreSQLParser.h"
#include "parsing/tomysqlparse.h"

#include "parsing/tostatementends.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include <chrono>
#include <map>
#include <tuple>

namespace
{
    using Clock = std::chrono::steady_clock;

    // thrown out of a parse whose time is over
    struct Late
    {
    };

    // The tokens of a parse, which ends when the time does: the parser
    // comes through consume() for every token, in its predictions too
    class TimedTokens : public antlr4::CommonTokenStream
    {
    public:
        TimedTokens(antlr4::TokenSource *source, const Clock::time_point &until, const std::atomic<bool> *canceled)
            : antlr4::CommonTokenStream(source), Until(until), Canceled(canceled)
        {
        }

        void consume() override
        {
            if ((++Seen & 31) == 0 && (Clock::now() > Until || (Canceled && Canceled->load(std::memory_order_relaxed))))
                throw Late();
            antlr4::CommonTokenStream::consume();
        }

    private:
        const Clock::time_point &Until;
        const std::atomic<bool> *Canceled;
        unsigned Seen = 0;
    };

    struct LexerErrors : antlr4::BaseErrorListener
    {
        int count = 0;

        void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t, size_t, const std::string &, std::exception_ptr) override { ++count; }
    };

    // Ends a parse at its first error, and keeps whether that was where the
    // text ends. Nothing is recovered: a text with an error is not complete,
    // and reading on through it is most of the time such a parse takes.
    class FirstError : public antlr4::BailErrorStrategy
    {
    public:
        bool atEnd = false;

        void recover(antlr4::Parser *recognizer, std::exception_ptr e) override
        {
            try
            {
                std::rethrow_exception(e);
            }
            catch (const antlr4::RecognitionException &error)
            {
                atEnd = error.getOffendingToken() && error.getOffendingToken()->getType() == antlr4::Token::EOF;
            }
            catch (...)
            {
            }
            antlr4::BailErrorStrategy::recover(recognizer, e);
        }

        antlr4::Token *recoverInline(antlr4::Parser *recognizer) override
        {
            atEnd = recognizer->getCurrentToken()->getType() == antlr4::Token::EOF;
            return antlr4::BailErrorStrategy::recoverInline(recognizer);
        }
    };

    struct Parsed
    {
        // no error of the lexer
        bool lexed = false;
        // accepted whole, with no error and no recovery
        bool clean = false;
        // accepted, or refused only where the text ends: a hint, no more
        bool prefix = false;
        // the token asked about was read as a name
        bool asName = false;
        bool late = false;
        // statements in it
        int units = 0;

        bool one() const { return clean && units == 1; }
    };

    // The three grammars, each with its lexer, its parser and how a text is parsed as a script
    struct OracleGrammar
    {
        using Lexer = PlSqlLexer;
        using Parser = PlSqlParser;
        static void setUp(Lexer &, Parser *, int) {}
        static void prepare(antlr4::CommonTokenStream &, int) {}
        static const char *closer() { return ""; }
        static int run(Parser &parser, antlr4::ParserRuleContext *&root)
        {
            auto *tree = parser.sql_script();
            root = tree;
            // a command of SQL*Plus is no statement
            return int(tree->script_unit().size()) + 100 * int(tree->sql_plus_command().size());
        }
        static const char *names()
        {
            return "regular_id|id_expression|table_alias|column_alias|non_reserved_keywords_.*";
        }
    };

    struct MySqlGrammar
    {
        using Lexer = toMySqlParse::MySQLLexer;
        using Parser = toMySqlParse::MySQLParser;
        static void setUp(Lexer &lexer, Parser *parser, int modes)
        {
            toMySqlParse::setUp(lexer, parser, 0, modes & toScriptSplit::AnsiQuotes, modes & toScriptSplit::NoBackslashEscapes);
        }
        static void prepare(antlr4::CommonTokenStream &tokens, int modes) { toMySqlParse::prepare(tokens, modes & toScriptSplit::AnsiQuotes); }
        // the grammar's script is statements with their semicolons
        static const char *closer() { return ";"; }
        static int run(Parser &parser, antlr4::ParserRuleContext *&root)
        {
            auto *tree = parser.queries();
            root = tree;
            return int(tree->query().size());
        }
        static const char *names()
        {
            return "pureidentifier|identifier|identifierkeyword.*|tablealias|selectalias|textoridentifier|labelkeyword|rolekeyword|lvaluekeyword"
                   "|rolepridentifier";
        }
    };

    struct PostgresGrammar
    {
        using Lexer = toPgGrammar::PostgreSQLLexer;
        using Parser = toPgGrammar::PostgreSQLParser;
        static void setUp(Lexer &, Parser *, int) {}
        static void prepare(antlr4::CommonTokenStream &, int) {}
        static const char *closer() { return ""; }
        static int run(Parser &parser, antlr4::ParserRuleContext *&root)
        {
            auto *tree = parser.root();
            root = tree;
            return int(tree->stmtblock()->stmtmulti()->stmt().size());
        }
        static const char *names()
        {
            return "colid|collabel|barecollabel|type_function_name|nonreservedword|identifier|unreserved_keyword|col_name_keyword"
                   "|type_func_name_keyword|bare_label_keyword|plsql_unreserved_keyword|name|attr_name";
        }
    };

    // The rules of a grammar through which a word is read as a name
    template <class Grammar>
    const std::vector<bool> &nameRules(typename Grammar::Parser &parser)
    {
        static const std::vector<bool> rules = [&]()
        {
            const QRegularExpression name(QString("^(?:%1)$").arg(Grammar::names()), QRegularExpression::CaseInsensitiveOption);
            std::vector<bool> all;
            for (const std::string &rule : parser.getRuleNames())
                all.push_back(name.match(QString::fromStdString(rule)).hasMatch());
            return all;
        }();
        return rules;
    }

    // Whether the token that begins at this place stands where a name does:
    // under a rule for names that holds nothing but this token
    bool readAsName(antlr4::tree::ParseTree *node, size_t at, const std::vector<bool> &names)
    {
        if (auto *terminal = dynamic_cast<antlr4::tree::TerminalNode *>(node))
        {
            if (terminal->getSymbol()->getStartIndex() != at)
                return false;
            for (antlr4::tree::ParseTree *above = node->parent; above; above = above->parent)
            {
                auto *rule = dynamic_cast<antlr4::ParserRuleContext *>(above);
                if (!rule || rule->getStart() != rule->getStop())
                    break;
                if (rule->getRuleIndex() < names.size() && names[rule->getRuleIndex()])
                    return true;
            }
            return false;
        }
        auto *rule = dynamic_cast<antlr4::ParserRuleContext *>(node);
        if (!rule)
            return false;
        // only the branch that holds the place
        if (rule->getStart() && rule->getStop() && (rule->getStart()->getStartIndex() > at || rule->getStop()->getStopIndex() < at))
            return false;
        for (antlr4::tree::ParseTree *child : rule->children)
            if (readAsName(child, at, names))
                return true;
        return false;
    }

    // A token of the whole text that the parser sees
    struct Word
    {
        size_t start = 0, stop = 0; // code points, stop is its last one
        size_t line = 0;
        QString upper;
    };

    const QSet<QString> &starters(toScriptSplit::Dialect dialect)
    {
        // what a statement of the dialect begins with, units of PL/SQL left out: those end at their slash
        static const QSet<QString> oracle { "SELECT", "WITH", "INSERT", "UPDATE", "DELETE", "MERGE", "CREATE", "ALTER", "DROP", "GRANT", "REVOKE",
                                            "COMMIT", "ROLLBACK", "SAVEPOINT", "TRUNCATE", "COMMENT", "EXPLAIN", "CALL", "LOCK", "RENAME", "ANALYZE",
                                            "AUDIT", "NOAUDIT", "PURGE", "FLASHBACK", "SET", "ASSOCIATE", "DISASSOCIATE" };
        static const QSet<QString> mysql { "SELECT", "WITH", "INSERT", "UPDATE", "DELETE", "REPLACE", "CREATE", "ALTER", "DROP", "GRANT", "REVOKE",
                                           "COMMIT", "ROLLBACK", "SAVEPOINT", "RELEASE", "TRUNCATE", "EXPLAIN", "DESCRIBE", "DESC", "CALL", "LOCK",
                                           "UNLOCK", "RENAME", "ANALYZE", "SET", "SHOW", "USE", "START", "BEGIN", "PREPARE", "EXECUTE", "DEALLOCATE",
                                           "VALUES", "TABLE", "DO", "LOAD", "HANDLER", "OPTIMIZE", "REPAIR", "CHECK", "CHECKSUM", "FLUSH", "KILL",
                                           "INSTALL", "UNINSTALL", "CHANGE", "STOP", "RESET", "PURGE", "XA", "IMPORT", "SIGNAL", "RESIGNAL", "GET" };
        static const QSet<QString> postgres { "SELECT", "WITH", "INSERT", "UPDATE", "DELETE", "MERGE", "CREATE", "ALTER", "DROP", "GRANT", "REVOKE",
                                              "COMMIT", "ROLLBACK", "SAVEPOINT", "RELEASE", "TRUNCATE", "COMMENT", "EXPLAIN", "CALL", "LOCK", "ANALYZE",
                                              "SET", "SHOW", "RESET", "START", "BEGIN", "END", "ABORT", "VACUUM", "REINDEX", "CLUSTER", "COPY", "DO",
                                              "LISTEN", "UNLISTEN", "NOTIFY", "PREPARE", "EXECUTE", "DEALLOCATE", "DECLARE", "FETCH", "CLOSE", "MOVE",
                                              "VALUES", "TABLE", "REFRESH", "SECURITY", "IMPORT", "DISCARD", "CHECKPOINT", "LOAD", "REASSIGN" };
        return dialect == toScriptSplit::Oracle ? oracle : dialect == toScriptSplit::MySql ? mysql : postgres;
    }

    template <class Grammar>
    class Reading
    {
    public:
        Reading(const QString &script, const QList<toStatementEnds::Piece> &pieces, toScriptSplit::Dialect dialect, int modes,
                const toStatementEnds::Limits &limits, bool words)
            : Dialect(dialect), Modes(modes), Limits(limits)
        {
            // In code points, as the lexers count: only the text the pieces
            // span. The pieces follow each other, so one pass counts them.
            const qsizetype base = pieces.first().start;
            const QStringView all = QStringView(script).mid(base, pieces.last().end - base);
            Text = all.toString().toStdU32String();
            qsizetype unit = 0;
            size_t point = 0;
            const auto codePoint = [&](qsizetype to)
            {
                to = qBound(unit, to - base, all.size());
                for (; unit < to; ++point)
                    unit += all.at(unit).isHighSurrogate() && unit + 1 < all.size() && all.at(unit + 1).isLowSurrogate() ? 2 : 1;
                return point;
            };
            for (const toStatementEnds::Piece &piece : pieces)
            {
                Start.push_back(codePoint(piece.start));
                End.push_back(codePoint(piece.end));
                Unit.push_back(piece.unit);
            }
            if (words)
                readWords();
        }

        toStatementEnds::Decision decide()
        {
            toStatementEnds::Decision decision;
            const size_t gaps = Start.size() - 1;
            // the piece the statement being read begins with, and the blank
            // lines since that were no ends, by the piece behind them
            size_t from = 0;
            std::vector<size_t> rejected;
            bool stopped = false;
            for (size_t gap = 0; gap < gaps; ++gap)
            {
                bool end = false;
                if (!stopped && !(Limits.canceled && Limits.canceled->load(std::memory_order_relaxed)))
                {
                    Until = Clock::now() + std::chrono::milliseconds(Limits.milliseconds);
                    Ran = false;
                    end = isEnd(from, gap, rejected, stopped);
                    if (Ran)
                    {
                        decision.late << int(gap);
                        end = false;
                    }
                }
                decision.ends << end;
                if (end)
                {
                    from = gap + 1;
                    rejected.clear();
                    // nothing is parsed from before the end again
                    Known.erase(Known.begin(), Known.lower_bound(std::make_tuple(Start[from], size_t(0), size_t(0), false)));
                }
                else
                    rejected.push_back(gap + 1);
            }
            decision.parses = Parses;
            return decision;
        }

        bool whole()
        {
            Until = Clock::now() + std::chrono::milliseconds(Limits.milliseconds);
            return parse(Start.front(), End.back(), true).one();
        }

        bool readsOn(bool *late)
        {
            Until = Clock::now() + std::chrono::milliseconds(Limits.milliseconds);
            const Parsed all = parse(Start.front(), End.back(), false);
            if (late)
                *late = all.late;
            return !all.late && (all.clean ? all.one() : all.prefix);
        }

    private:
        // The tokens of the whole text and where the first of each piece is
        void readWords()
        {
            const std::string utf8 = QString::fromStdU32String(Text).toUtf8().toStdString();
            antlr4::ANTLRInputStream input(utf8);
            typename Grammar::Lexer lexer(&input);
            lexer.removeErrorListeners();
            Grammar::setUp(lexer, nullptr, Modes);
            antlr4::CommonTokenStream tokens(&lexer);
            tokens.fill();
            size_t line = 0, counted = 0;
            for (antlr4::Token *token : tokens.getTokens())
            {
                if (token->getChannel() != antlr4::Token::DEFAULT_CHANNEL || token->getType() == antlr4::Token::EOF)
                    continue;
                Word word;
                word.start = token->getStartIndex();
                word.stop = token->getStopIndex();
                for (; counted < word.start && counted < Text.size(); ++counted)
                    if (Text[counted] == U'\n')
                        ++line;
                word.line = line;
                word.upper = QString::fromStdString(token->getText()).toUpper();
                Words.push_back(word);
            }
            size_t at = 0;
            for (size_t piece = 0; piece < Start.size(); ++piece)
            {
                while (at < Words.size() && Words[at].start < Start[piece])
                    ++at;
                FirstWord.push_back(at);
            }
            FirstWord.push_back(Words.size());
        }

        // the first token of a piece that is no comment; none: nothing
        const Word *firstOf(size_t piece) const
        {
            const size_t at = FirstWord[piece];
            return at < FirstWord[piece + 1] ? &Words[at] : nullptr;
        }

        const Word *lastOf(size_t piece) const
        {
            return FirstWord[piece] < FirstWord[piece + 1] ? &Words[FirstWord[piece + 1] - 1] : nullptr;
        }

        bool starts(const Word &word) const { return starters(Dialect).contains(word.upper); }

        // Rule A's second half: a token a statement can end with
        static bool canEnd(const Word &last)
        {
            if (last.upper.isEmpty() || last.upper == QLatin1String("EXPLAIN"))
                return false;
            const QChar c = last.upper.at(last.upper.size() - 1);
            return c.isLetterOrNumber() || c == '_' || c == '$' || c == '#' || c == ')' || c == ']' || c == '\'' || c == '"' || c == '`';
        }

        // the text from a place to the end of a piece, parsed; probe: a
        // place in it whose token is asked about
        Parsed parse(size_t start, size_t end, bool close, size_t probe = std::string::npos)
        {
            const auto key = std::make_tuple(start, end, probe, close);
            const auto known = Known.find(key);
            if (known != Known.end())
                return known->second;
            Parsed parsed;
            if (Ran || qsizetype(end - start) > Limits.longest || Clock::now() > Until)
            {
                Ran = true;
                parsed.late = true;
                return parsed;
            }
            ++Parses;
            std::string utf8 = QString::fromUcs4(Text.data() + start, qsizetype(end - start)).toUtf8().toStdString();
            if (close)
                utf8 += Grammar::closer();
            antlr4::ANTLRInputStream input(utf8);
            LexerErrors errors;
            typename Grammar::Lexer lexer(&input);
            lexer.removeErrorListeners();
            lexer.addErrorListener(&errors);
            TimedTokens tokens(&lexer, Until, Limits.canceled);
            typename Grammar::Parser parser(&tokens);
            Grammar::setUp(lexer, &parser, Modes);
            try
            {
                tokens.fill();
                Grammar::prepare(tokens, Modes);
                parsed.lexed = !errors.count;
                if (parsed.lexed)
                {
                    antlr4::ParserRuleContext *root = nullptr;
                    parser.removeErrorListeners();
                    // the quick prediction first; the full one only for a text it refuses
                    parser.template getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
                    parser.setErrorHandler(std::make_shared<antlr4::BailErrorStrategy>());
                    try
                    {
                        parsed.units = Grammar::run(parser, root);
                        parsed.clean = true;
                    }
                    catch (const antlr4::ParseCancellationException &)
                    {
                        tokens.seek(0);
                        parser.reset();
                        const auto first = std::make_shared<FirstError>();
                        parser.setErrorHandler(first);
                        parser.template getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL);
                        root = nullptr;
                        try
                        {
                            parsed.units = Grammar::run(parser, root);
                            parsed.clean = true;
                        }
                        catch (const antlr4::ParseCancellationException &)
                        {
                            parsed.units = 0;
                            parsed.prefix = first->atEnd;
                        }
                    }
                    if (parsed.clean)
                        parsed.prefix = true;
                    if (parsed.clean && probe != std::string::npos && root)
                        parsed.asName = readAsName(root, probe - start, nameRules<Grammar>(parser));
                }
            }
            catch (const Late &)
            {
                Ran = true;
                parsed = Parsed();
                parsed.late = true;
                return parsed;
            }
            catch (const std::exception &)
            {
                // what the parser cannot read is no statement that is known to be complete
                parsed = Parsed();
            }
            Known.emplace(key, parsed);
            return parsed;
        }

        // Rule C: a run from this place over the blank line that is one
        // statement, the word behind the line read as a word of it.
        // asName: such a run exists only with that word read as a name.
        bool reads(size_t start, size_t gap, bool *asName, bool *ranOut)
        {
            const Word *word = firstOf(gap + 1);
            if (!word)
                return true;
            const size_t pieces = Start.size();
            size_t to = gap + 1;
            for (int looked = 0; to < pieces && looked < Limits.window; ++to, ++looked)
            {
                const Parsed run = parse(start, End[to], true, word->start);
                if (run.late)
                    return true;
                if (run.one())
                {
                    if (!run.asName)
                        return true;
                    if (asName)
                        *asName = true;
                }
            }
            if (ranOut)
                *ranOut = to < pieces;
            return false;
        }

        bool isEnd(size_t from, size_t gap, const std::vector<size_t> &rejected, bool &stopped)
        {
            const Word *last = lastOf(gap), *word = firstOf(gap + 1);
            if (!last || !word)
                return false;
            // A: a complete statement stands before the line
            if (!canEnd(*last) || !parse(Start[from], End[gap], true).one())
                return false;
            // B: a statement begins behind it
            const bool unit = Unit[gap + 1];
            if (!unit && (!starts(*word) || !parse(Start[gap + 1], End[gap + 1], false).prefix))
                return false;
            // C: nothing reads over it, from where the statement began
            bool asName = false, ranOut = false;
            if (reads(Start[from], gap, &asName, &ranOut))
                return false;
            if (!asName)
            {
                if (parse(Start[from], End[gap + 1], false).prefix)
                    return false;
            }
            else
            {
                // D: two readings. The line is the end when what follows is a statement by itself
                bool whole = unit;
                size_t to = gap + 1;
                for (int looked = 0; to < Start.size() && looked < Limits.window && !whole; ++to, ++looked)
                    whole = parse(Start[gap + 1], End[to], true).one();
                if (Ran)
                    return false;
                if (!whole)
                {
                    // not to be told within the window: no guessing further into the same text
                    if (ranOut)
                        stopped = true;
                    return false;
                }
            }
            // C, from the other places a statement may have begun: the blank
            // lines passed over, and the last lines that begin with a statement's word
            std::vector<size_t> places;
            for (size_t i = rejected.size(); i > 0 && rejected.size() - i < size_t(Limits.window); --i)
                places.push_back(Start[rejected[i - 1]]);
            int lines = 0;
            for (size_t at = FirstWord[gap + 1]; at > FirstWord[from] + 1 && lines < 4; --at)
            {
                const Word &here = Words[at - 1];
                if (at - 1 > FirstWord[from] && Words[at - 2].line == here.line)
                    continue;
                ++lines;
                if (starts(here))
                    places.push_back(here.start);
            }
            for (size_t place : places)
                if (place > Start[from] && reads(place, gap, nullptr, nullptr))
                    return false;
            return !Ran;
        }

        toScriptSplit::Dialect Dialect;
        int Modes;
        const toStatementEnds::Limits &Limits;
        std::u32string Text;
        std::vector<size_t> Start, End;
        std::vector<bool> Unit;
        std::vector<Word> Words;
        // for each piece the index of its first word, and one behind the last piece
        std::vector<size_t> FirstWord;
        std::map<std::tuple<size_t, size_t, size_t, bool>, Parsed> Known;
        Clock::time_point Until;
        // the time for the blank line being decided is over
        bool Ran = false;
        int Parses = 0;
    };
}

toStatementEnds::Decision toStatementEnds::decide(const QString &script, const QList<Piece> &pieces, toScriptSplit::Dialect dialect, int textModes,
                                                  const Limits &limits)
{
    if (pieces.size() < 2)
        return Decision();
    switch (dialect)
    {
        case toScriptSplit::MySql:
            return Reading<MySqlGrammar>(script, pieces, dialect, textModes, limits, true).decide();
        case toScriptSplit::Postgres:
            return Reading<PostgresGrammar>(script, pieces, dialect, textModes, limits, true).decide();
        default:
            return Reading<OracleGrammar>(script, pieces, dialect, textModes, limits, true).decide();
    }
}

bool toStatementEnds::complete(const QString &sql, toScriptSplit::Dialect dialect, int textModes)
{
    Limits limits;
    limits.milliseconds = 5000;
    limits.longest = sql.size();
    return complete(sql, dialect, textModes, limits);
}

bool toStatementEnds::complete(const QString &sql, toScriptSplit::Dialect dialect, int textModes, const Limits &limits)
{
    const QList<Piece> all { Piece { 0, sql.size() } };
    switch (dialect)
    {
        case toScriptSplit::MySql:
            return Reading<MySqlGrammar>(sql, all, dialect, textModes, limits, false).whole();
        case toScriptSplit::Postgres:
            return Reading<PostgresGrammar>(sql, all, dialect, textModes, limits, false).whole();
        default:
            return Reading<OracleGrammar>(sql, all, dialect, textModes, limits, false).whole();
    }
}

bool toStatementEnds::readsOn(const QString &script, const QList<Piece> &pieces, toScriptSplit::Dialect dialect, int textModes, const Limits &limits,
                              bool *late)
{
    if (late)
        *late = false;
    if (pieces.isEmpty())
        return false;
    switch (dialect)
    {
        case toScriptSplit::MySql:
            return Reading<MySqlGrammar>(script, pieces, dialect, textModes, limits, false).readsOn(late);
        case toScriptSplit::Postgres:
            return Reading<PostgresGrammar>(script, pieces, dialect, textModes, limits, false).readsOn(late);
        default:
            return Reading<OracleGrammar>(script, pieces, dialect, textModes, limits, false).readsOn(late);
    }
}
