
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


#include "PlSqlLexer.h"
#include "PlSqlParser.h"

#include "parsing/tsqlparse.h"

#include <QtCore/QHash>

#include <memory>

/* Oracle SQL and PL/SQL statements, parsed with the ANTLR 4 grammar in
 * extlibs/plsql-grammar.
 *
 * ANTLR 4 produces a parse tree with one node per grammar rule. The rest of
 * TOra works on a tree of SQLParser::Token, whose shape goes back to the AST
 * of the ANTLR 3 parser:
 *
 * - A keyword or operator that governs a clause is the node of that clause
 *   and what it governs are its children: SELECT, FROM, WHERE, WITH, UNION,
 *   a comparison operator.
 * - Conditions joined by AND and OR are a sequence: the first condition is
 *   followed by one AND/OR node per further condition, holding it.
 * - A table reference and a plain dotted identifier are nodes without text
 *   whose children are the name parts. The dots are spacers of the parts.
 * - Rules that only pass a single element on leave no trace.
 * - White space and comments are spacers of the token they follow.
 *
 * Everything else becomes a node without text holding its elements in
 * source order, so Token::toStringRecursive() gives back the statement.
 */
namespace SQLParser
{

namespace
{
    /** Counts the syntax errors of a lexer or parser */
    class ErrorCounter : public antlr4::BaseErrorListener
    {
        public:
            void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t line, size_t column, const std::string &message, std::exception_ptr) override
            {
                if (!count)
                    first = "line " + std::to_string(line) + ":" + std::to_string(column + 1) + " " + message;
                ++count;
            }
            unsigned count = 0;
            // The first error, the one the others usually follow from
            std::string first;
    };

    QString text(antlr4::Token const *token)
    {
        const std::string utf8 = token->getText();
        return QString::fromUtf8(utf8.data(), utf8.size());
    }

    Position position(antlr4::Token const *token)
    {
        return Position(token->getLine(), token->getCharPositionInLine());
    }
}

class OracleStatement : public Statement
{
    public:
        /** @param tolerant build a tree from text with syntax errors too, see OracleTolerantStatement */
        OracleStatement(const QString &statement, const QString &name, bool tolerant = false);
        ~OracleStatement() override;

        /** Nothing to do: tables and aliases are resolved while the tree is built */
        void scanTree() override {}

    private:
        typedef antlr4::tree::ParseTree Node;
        typedef antlr4::tree::TerminalNode Terminal;
        typedef antlr4::ParserRuleContext Rule;

        void parse();
        void attachHiddenTokens(antlr4::CommonTokenStream &tokens);
        void classify(Rule *unit);

        /* Each of these creates the tokens for a part of the parse tree with
           the given parent and returns them; the caller appends them. */
        QList<Token*> shape(Node *node, Token *parent, Token::TokenType leafType = Token::X_UNASSIGNED);
        QList<Token*> shapeChildren(Rule *rule, Token *parent, size_t from = 0);
        QList<Token*> shapeGroup(Rule *rule, Token *parent, Token::TokenType type);
        QList<Token*> shapeHoisted(Rule *rule, Token *parent, Token::TokenType type);
        QList<Token*> shapeList(Rule *rule, Token *parent, Token::TokenType type);
        QList<Token*> shapeJoin(Rule *rule, Token *parent);
        bool isKeywordLedClause(Rule *rule) const;
        QList<Token*> shapeLogical(Rule *rule, Token *parent);
        QList<Token*> shapeComparison(Rule *rule, Token *parent);
        QList<Token*> shapeQueryBlock(Rule *rule, Token *parent);
        QList<Token*> shapeFactoring(Rule *rule, Token *parent);
        QList<Token*> shapeTableName(Rule *rule, Token *parent);
        QList<Token*> shapeTableRefAux(Rule *rule, Token *parent);
        QList<Token*> shapeGeneralElement(Rule *rule, Token *parent);
        QList<Token*> shapeDeclaration(Rule *rule, Token *parent, Token::TokenType nameType);

        /** One token for the node: its own if it has just one, else a node without text holding them */
        Token* shapeOne(Node *node, Token *parent);

        Token* leaf(Terminal *terminal, Token *parent, Token::TokenType type);
        Token* operatorOfSeveral(QList<Terminal*> const &parts, Token *parent, Token::TokenType type);
        Token* own(Token *token, const char *name);
        Token* nodeWithoutText(Token *parent, Token::TokenType type, const char *name);
        void appendAll(Token *parent, QList<Token*> const &children);
        void addAsSpacer(Terminal *terminal, Token *owner);

        static Rule* asRule(Node *node);
        static Terminal* asTerminal(Node *node);
        static Terminal* onlyTerminal(Node *node);
        static bool isIdentifierTerminal(Terminal *terminal);
        static Token* firstOfType(Token *root, Token::TokenType type1, Token::TokenType type2);

        TokenSubquery* scope() const
        {
            return m_scopes.last();
        }

        // The (sub)queries enclosing the part being shaped, the root first
        QList<TokenSubquery*> m_scopes;
        // The next query block belongs to the scope of the factoring clause it defines
        bool m_queryBlockSharesScope = false;
        // Number of statements seen so far, and how many of them are queries or DML
        unsigned m_units = 0, m_queryOrDmlUnits = 0;
        // The parser, while parse() runs: for the names of rules and tokens
        PlSqlParser *m_parser = nullptr;
        const bool m_tolerant;
        // Token of the tree by index of the parser token it stands for
        QHash<size_t, Token*> m_tokenByIndex;
};

OracleStatement::OracleStatement(const QString &statement, const QString &name, bool tolerant)
    : Statement(statement, name)
    , m_tolerant(tolerant)
{
    parse();
}

OracleStatement::~OracleStatement()
{
    // Every token is a QObject child of its parent token
    delete _mAST.data();
}

void OracleStatement::parse()
{
    _mState = P_INIT;
    const QByteArray utf8 = _mStatement.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), utf8.size()));

    ErrorCounter errors;
    PlSqlLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();
    _mState = P_LEXER;

    PlSqlParser parser(&tokens);
    parser.removeErrorListeners();
    m_parser = &parser;

    // SLL prediction is much faster and enough for nearly all statements. It can
    // reject a valid one, so a failure is confirmed with full LL prediction.
    PlSqlParser::Sql_scriptContext *tree = nullptr;
    parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
    parser.setErrorHandler(std::make_shared<antlr4::BailErrorStrategy>());
    try
    {
        tree = parser.sql_script();
    }
    catch (antlr4::ParseCancellationException const &)
    {
        tokens.seek(0);
        parser.reset();
        parser.addErrorListener(&errors);
        parser.setErrorHandler(std::make_shared<antlr4::DefaultErrorStrategy>());
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL);
        tree = parser.sql_script();
    }
    _mSyntaxError = errors.first;
    if (errors.count && !m_tolerant)
    {
        _mState = P_ERROR;
        throw ParseException(errors.first);
    }
    _mState = P_PARSER;

    TokenSubquery *root = new TokenSubquery(NULL, Position(0, 0), "", Token::X_ROOT);
    root->setTokenATypeName("ROOT");
    _mAST = root;
    m_scopes.append(root);
    appendAll(root, shape(tree, root));
    attachHiddenTokens(tokens);
    _mQueryOrDML = m_units > 0 && m_units == m_queryOrDmlUnits;

    // The end of the statement. Statement::end() is the last leaf, which iterating excludes.
    antlr4::Token const *last = tokens.get(tokens.size() - 1);
    Token *eof = own(new Token(root, Position(last->getLine() + 1, 0), "", Token::X_EOF), "EOF");
    root->appendChild(eof);
    m_parser = nullptr;
}

void OracleStatement::attachHiddenTokens(antlr4::CommonTokenStream &tokens)
{
    // White space and comments belong to the token they follow, and those
    // before the first token to that one.
    Token *owner = nullptr;
    QList<antlr4::Token*> leading;
    for (antlr4::Token *token : tokens.getTokens())
    {
        if (token->getType() == antlr4::Token::EOF)
            break;
        if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
        {
            Token *t = m_tokenByIndex.value(token->getTokenIndex());
            if (!t)
                continue;
            owner = t;
            for (antlr4::Token *hidden : leading)
                owner->addSpacer(own(new Token(owner, position(hidden), text(hidden), Token::X_COMMENT), "HIDDEN"));
            leading.clear();
        }
        else if (owner)
            owner->addSpacer(own(new Token(owner, position(token), text(token), Token::X_COMMENT), "HIDDEN"));
        else
            leading.append(token);
    }
}

/** Note what kind of statement a unit of the script is */
void OracleStatement::classify(Rule *unit)
{
    StatementType type = S_OTHER;
    bool queryOrDml = false;

    Rule *statement = unit->children.empty() ? nullptr : asRule(unit->children[0]);
    if (statement && statement->getRuleIndex() == PlSqlParser::RuleData_manipulation_language_statements)
    {
        Rule *dml = statement->children.empty() ? nullptr : asRule(statement->children[0]);
        switch (dml ? dml->getRuleIndex() : size_t(-1))
        {
            case PlSqlParser::RuleSelect_statement:
                type = S_SELECT;
                queryOrDml = true;
                break;
            case PlSqlParser::RuleInsert_statement:
                type = S_INSERT;
                queryOrDml = true;
                break;
            case PlSqlParser::RuleUpdate_statement:
                type = S_UPDATE;
                queryOrDml = true;
                break;
            case PlSqlParser::RuleDelete_statement:
                type = S_DELETE;
                queryOrDml = true;
                break;
            case PlSqlParser::RuleMerge_statement:
                type = S_MERGE;
                queryOrDml = true;
                break;
            default:
                break;
        }
    }
    else if (statement)
    {
        const std::string &name = m_parser->getRuleNames()[statement->getRuleIndex()];
        if (statement->getRuleIndex() == PlSqlParser::RuleAnonymous_block)
        {
            Terminal *first = onlyTerminal(statement->children.empty() ? nullptr : statement->children[0]);
            type = first && first->getSymbol()->getType() == PlSqlParser::DECLARE ? S_DECLARE : S_BEGIN;
        }
        else if (name.compare(0, 7, "create_") == 0)
            type = S_CREATE;
        else if (name.compare(0, 6, "alter_") == 0)
            type = S_ALTER;
        else if (name.compare(0, 5, "drop_") == 0)
            type = S_DROP;
    }

    if (m_units++ == 0)
        _mStatementType = type;
    if (queryOrDml)
        ++m_queryOrDmlUnits;
}

OracleStatement::Rule* OracleStatement::asRule(Node *node)
{
    return dynamic_cast<Rule*>(node);
}

OracleStatement::Terminal* OracleStatement::asTerminal(Node *node)
{
    return dynamic_cast<Terminal*>(node);
}

/** The terminal a node consists of, through any number of rules passing it on */
OracleStatement::Terminal* OracleStatement::onlyTerminal(Node *node)
{
    while (node)
    {
        if (Terminal *terminal = asTerminal(node))
            return terminal;
        if (node->children.size() != 1)
            return nullptr;
        node = node->children[0];
    }
    return nullptr;
}

/** Many keywords are also allowed as identifiers; the grammar says so by the rule the terminal is in */
bool OracleStatement::isIdentifierTerminal(Terminal *terminal)
{
    Rule *rule = asRule(terminal->parent);
    if (!rule)
        return false;
    switch (rule->getRuleIndex())
    {
        case PlSqlParser::RuleRegular_id:
        case PlSqlParser::RuleId_expression:
        case PlSqlParser::RuleNon_reserved_keywords_pre12c:
        case PlSqlParser::RuleNon_reserved_keywords_in_12c:
        case PlSqlParser::RuleNon_reserved_keywords_in_18c:
        case PlSqlParser::RuleTora_extra_names: // see extlibs/plsql-grammar/README.md
            return true;
        default:
            return false;
    }
}

Token* OracleStatement::own(Token *token, const char *name)
{
    token->setParent(token->parent());   // the QObject parent, for deletion
    token->setTokenATypeName(QString::fromLatin1(name));
    return token;
}

Token* OracleStatement::leaf(Terminal *terminal, Token *parent, Token::TokenType type)
{
    antlr4::Token *symbol = terminal->getSymbol();
    const QString word = text(symbol);
    if (type == Token::X_UNASSIGNED && !isIdentifierTerminal(terminal) && !word.isEmpty() && word.at(0).isLetter()
            && symbol->getType() != PlSqlParser::REGULAR_ID)
        type = Token::L_RESERVED;

    Token *token = new Token(parent, position(symbol), word, type);
    own(token, std::string(m_parser->getVocabulary().getSymbolicName(symbol->getType())).c_str());
    m_tokenByIndex.insert(symbol->getTokenIndex(), token);
    return token;
}

Token* OracleStatement::nodeWithoutText(Token *parent, Token::TokenType type, const char *name)
{
    return own(new Token(parent, Position(0, 0), "", type), name);
}

void OracleStatement::appendAll(Token *parent, QList<Token*> const &children)
{
    for (Token *child : children)
        parent->appendChild(child);
}

void OracleStatement::addAsSpacer(Terminal *terminal, Token *owner)
{
    antlr4::Token *symbol = terminal->getSymbol();
    Token *spacer = own(new Token(owner, position(symbol), text(symbol), Token::X_COMMENT), "SPACER");
    owner->addSpacer(spacer);
    // Hidden tokens after it stay behind it: they become later spacers of the same owner
    m_tokenByIndex.insert(symbol->getTokenIndex(), owner);
}

Token* OracleStatement::firstOfType(Token *root, Token::TokenType type1, Token::TokenType type2)
{
    if (root->getTokenType() == type1 || root->getTokenType() == type2)
        return root;
    for (QPointer<Token> const &child : root->getChildren())
        if (Token *found = firstOfType(child, type1, type2))
            return found;
    return nullptr;
}

Token* OracleStatement::shapeOne(Node *node, Token *parent)
{
    QList<Token*> tokens = shape(node, parent);
    if (tokens.size() == 1)
        return tokens.first();
    // Several tokens are held by a node without text, which shows neither in
    // the statement text nor in the indentation
    Token *holder = nodeWithoutText(parent, Token::X_UNASSIGNED, "OPERAND");
    for (Token *token : tokens)
        holder->adoptChild(token);
    return holder;
}

/** One token for an operator the grammar reads as several terminals: "|" "|", "<" "=" */
Token* OracleStatement::operatorOfSeveral(QList<Terminal*> const &parts, Token *parent, Token::TokenType type)
{
    QString word;
    for (Terminal *part : parts)
        word += text(part->getSymbol());
    Token *token = own(new Token(parent, position(parts.first()->getSymbol()), word, type), "OPERATOR");
    for (Terminal *part : parts)
        m_tokenByIndex.insert(part->getSymbol()->getTokenIndex(), token);
    return token;
}

QList<Token*> OracleStatement::shapeChildren(Rule *rule, Token *parent, size_t from)
{
    static const QString OPERATOR_CHARACTERS = QString::fromLatin1("|<>!=^~");

    QList<Token*> retval;
    for (size_t i = from; i < rule->children.size(); ++i)
    {
        // Terminals of operator characters written without a gap are one operator
        QList<Terminal*> run;
        for (size_t j = i; j < rule->children.size(); ++j)
        {
            Terminal *terminal = asTerminal(rule->children[j]);
            if (!terminal)
                break;
            antlr4::Token *symbol = terminal->getSymbol();
            const QString word = text(symbol);
            if (word.size() != 1 || !OPERATOR_CHARACTERS.contains(word.at(0)))
                break;
            if (!run.isEmpty() && run.last()->getSymbol()->getStopIndex() + 1 != symbol->getStartIndex())
                break;
            run.append(terminal);
        }
        if (run.size() > 1)
        {
            retval.append(operatorOfSeveral(run, parent, Token::X_UNASSIGNED));
            i += run.size() - 1;
            continue;
        }

        // ( ... ): the opening parenthesis is a node holding what is inside and
        // the closing one, so that the contents are indented below it
        Terminal *terminal = asTerminal(rule->children[i]);
        if (terminal && terminal->getSymbol()->getType() == PlSqlParser::LEFT_PAREN)
        {
            size_t close = i + 1;
            for (int depth = 1; close < rule->children.size(); ++close)
                if (Terminal *other = asTerminal(rule->children[close]))
                {
                    if (other->getSymbol()->getType() == PlSqlParser::LEFT_PAREN)
                        ++depth;
                    else if (other->getSymbol()->getType() == PlSqlParser::RIGHT_PAREN && --depth == 0)
                        break;
                }
            if (close < rule->children.size())
            {
                Token *paren = leaf(terminal, parent, Token::X_UNASSIGNED);
                for (size_t j = i + 1; j <= close; ++j)
                    appendAll(paren, shape(rule->children[j], paren));
                retval.append(paren);
                i = close;
                continue;
            }
        }
        retval.append(shape(rule->children[i], parent));
    }
    return retval;
}

/** A node without text holding the elements of the rule */
QList<Token*> OracleStatement::shapeGroup(Rule *rule, Token *parent, Token::TokenType type)
{
    Token *node = nodeWithoutText(parent, type, m_parser->getRuleNames()[rule->getRuleIndex()].c_str());
    appendAll(node, shapeChildren(rule, node));
    return { node };
}

/** The first element of the rule, a keyword, is the node and the others are its children */
QList<Token*> OracleStatement::shapeHoisted(Rule *rule, Token *parent, Token::TokenType type)
{
    Terminal *head = rule->children.empty() ? nullptr : asTerminal(rule->children[0]);
    if (!head)
        return shapeGroup(rule, parent, type);
    Token *node = leaf(head, parent, type);
    appendAll(node, shapeChildren(rule, node, 1));
    return { node };
}

/** element, element, ...: every comma is a node holding the element after it */
QList<Token*> OracleStatement::shapeList(Rule *rule, Token *parent, Token::TokenType type)
{
    Token *node = nodeWithoutText(parent, type, m_parser->getRuleNames()[rule->getRuleIndex()].c_str());
    Token *comma = nullptr;
    for (Node *child : rule->children)
    {
        Terminal *terminal = asTerminal(child);
        if (terminal && terminal->getSymbol()->getType() == PlSqlParser::COMMA)
        {
            comma = leaf(terminal, node, Token::X_UNASSIGNED);
            node->appendChild(comma);
        }
        else if (comma)
            appendAll(comma, shape(child, comma));
        else
            appendAll(node, shape(child, node));
    }
    return { node };
}

/** [INNER | LEFT OUTER ...] JOIN table ON condition: the JOIN is the node */
QList<Token*> OracleStatement::shapeJoin(Rule *rule, Token *parent)
{
    size_t joinIndex = rule->children.size();
    for (size_t i = 0; i < rule->children.size() && joinIndex == rule->children.size(); ++i)
        if (Terminal *terminal = asTerminal(rule->children[i]))
            if (terminal->getSymbol()->getType() == PlSqlParser::JOIN || terminal->getSymbol()->getType() == PlSqlParser::APPLY)
                joinIndex = i;
    if (joinIndex == rule->children.size())
        return shapeGroup(rule, parent, Token::L_JOINING_CLAUSE);

    Token *node = leaf(asTerminal(rule->children[joinIndex]), parent, Token::L_JOINING_CLAUSE);
    for (size_t i = 0; i < rule->children.size(); ++i)
        if (i != joinIndex)
            appendAll(node, shape(rule->children[i], node));
    return { node };
}

/** A rule named ..._clause or ..._part that starts with a keyword: ORDER BY ..., ON ..., HAVING ... */
bool OracleStatement::isKeywordLedClause(Rule *rule) const
{
    const std::string &name = m_parser->getRuleNames()[rule->getRuleIndex()];
    const bool clause = (name.size() > 7 && name.compare(name.size() - 7, 7, "_clause") == 0)
                        || (name.size() > 5 && name.compare(name.size() - 5, 5, "_part") == 0);
    if (!clause || rule->children.size() < 2)
        return false;
    Terminal *head = asTerminal(rule->children[0]);
    if (!head)
        return false;
    const QString word = text(head->getSymbol());
    return !word.isEmpty() && word.at(0).isLetter();
}

/** condition AND condition: the left condition, then the AND holding the right one */
QList<Token*> OracleStatement::shapeLogical(Rule *rule, Token *parent)
{
    Terminal *op = rule->children.size() == 3 ? asTerminal(rule->children[1]) : nullptr;
    if (!op)
        return shapeGroup(rule, parent, Token::X_UNASSIGNED);

    QList<Token*> retval = shape(rule->children[0], parent);
    const bool isAnd = op->getSymbol()->getType() == PlSqlParser::AND;
    Token *node = leaf(op, parent, isAnd ? Token::S_COND_AND : Token::S_COND_OR);
    appendAll(node, shape(rule->children[2], node));
    retval.append(node);
    return retval;
}

/** left operator right: the operator is the node, with exactly the two operands as children */
QList<Token*> OracleStatement::shapeComparison(Rule *rule, Token *parent)
{
    const size_t count = rule->children.size();
    Token::TokenType type = Token::X_UNASSIGNED;
    size_t opIndex = 0;

    if (count == 3 && asRule(rule->children[1]) && asRule(rule->children[1])->getRuleIndex() == PlSqlParser::RuleRelational_operator)
    {
        type = Token::S_OPERATOR_BINARY;
        opIndex = 1;
    }
    else
    {
        // left [NOT] IN elements, left [NOT] LIKE pattern [ESCAPE character]
        for (size_t i = 1; i < count && !opIndex; ++i)
            if (Terminal *terminal = asTerminal(rule->children[i]))
                switch (terminal->getSymbol()->getType())
                {
                    case PlSqlParser::IN:
                        type = Token::S_COND_IN;
                        opIndex = i;
                        break;
                    case PlSqlParser::LIKE:
                    case PlSqlParser::LIKEC:
                    case PlSqlParser::LIKE2:
                    case PlSqlParser::LIKE4:
                        type = Token::S_OPERATOR_BINARY;
                        opIndex = i;
                        break;
                    default:
                        break;
                }
    }
    if (!opIndex)
        return shapeGroup(rule, parent, Token::X_UNASSIGNED);

    // An operator can be written as two terminals: "<" "=", "!" "="
    Node *opNode = rule->children[opIndex];
    Token *node = nullptr;
    if (Terminal *terminal = onlyTerminal(opNode))
        node = leaf(terminal, parent, type);
    else
    {
        QList<Terminal*> parts;
        for (Node *part : opNode->children)
            if (Terminal *terminal = asTerminal(part))
                parts.append(terminal);
        if (parts.isEmpty())
            return shapeGroup(rule, parent, Token::X_UNASSIGNED);
        node = operatorOfSeveral(parts, parent, type);
    }

    for (size_t i = 0; i < count; ++i)
        if (i != opIndex)
            node->appendChild(shapeOne(rule->children[i], node));
    return { node };
}

/** SELECT ... : the SELECT is the node, and a scope of table names and aliases */
QList<Token*> OracleStatement::shapeQueryBlock(Rule *rule, Token *parent)
{
    Terminal *head = rule->children.empty() ? nullptr : asTerminal(rule->children[0]);
    if (!head)
        return shapeGroup(rule, parent, Token::X_UNASSIGNED);

    const bool shares = m_queryBlockSharesScope;
    m_queryBlockSharesScope = false;

    // ORDER BY and what follows it sort and cut the result of the query; they
    // stand beside the SELECT, not below it
    size_t end = rule->children.size();
    for (size_t i = 1; i < rule->children.size() && end == rule->children.size(); ++i)
        if (Rule *clause = asRule(rule->children[i]))
            switch (clause->getRuleIndex())
            {
                case PlSqlParser::RuleOrder_by_clause:
                case PlSqlParser::RuleOffset_clause:
                case PlSqlParser::RuleFetch_clause:
                    end = i;
                    break;
                default:
                    break;
            }
    auto shapeBody = [&](Token *owner)
    {
        for (size_t i = 1; i < end; ++i)
            appendAll(owner, shape(rule->children[i], owner));
    };

    antlr4::Token *symbol = head->getSymbol();
    Token *node = nullptr;
    if (shares)
    {
        // The query of a factoring clause uses the scope of the clause
        node = leaf(head, parent, Token::L_RESERVED);
        shapeBody(node);
    }
    else
    {
        // A query at the top is a root, of which there are several after UNION
        const Token::TokenType type = m_scopes.size() == 1 ? Token::X_ROOT : Token::S_SUBQUERY_NESTED;
        TokenSubquery *query = new TokenSubquery(parent, position(symbol), text(symbol), type);
        own(query, "SELECT");
        m_tokenByIndex.insert(symbol->getTokenIndex(), query);
        m_scopes.append(query);
        shapeBody(query);
        m_scopes.removeLast();
        node = query;
    }

    QList<Token*> retval { node };
    for (size_t i = end; i < rule->children.size(); ++i)
        retval.append(shape(rule->children[i], parent));
    return retval;
}

/** name AS (SELECT ...) of a WITH clause: a scope known by its name in the enclosing one */
QList<Token*> OracleStatement::shapeFactoring(Rule *rule, Token *parent)
{
    TokenSubquery *query = new TokenSubquery(parent, Position(0, 0), "", Token::S_SUBQUERY_FACTORED);
    own(query, "FACTORING");

    TokenSubquery *enclosing = scope();
    m_scopes.append(query);
    for (Node *child : rule->children)
    {
        Rule *childRule = asRule(child);
        if (childRule && childRule->getRuleIndex() == PlSqlParser::RuleQuery_name)
        {
            Terminal *name = onlyTerminal(child);
            if (name)
            {
                Token *alias = leaf(name, query, Token::L_SUBQUERY_ALIAS);
                query->appendChild(alias);
                query->setNodeAlias(alias);
                enclosing->aliasTranslation().insert(alias->toString().toUpper(), query);
                continue;
            }
        }
        m_queryBlockSharesScope = true;
        appendAll(query, shape(child, query));
    }
    m_queryBlockSharesScope = false;
    m_scopes.removeLast();
    return { query };
}

/** [schema.]table: the name parts are the children, the last one is the table name */
QList<Token*> OracleStatement::shapeTableName(Rule *rule, Token *parent)
{
    // Find the name parts: identifier ('.' id_expression)?
    size_t lastName = 0;
    bool plain = !rule->children.empty();
    for (size_t i = 0; i < rule->children.size(); ++i)
    {
        Rule *part = asRule(rule->children[i]);
        if (part && (part->getRuleIndex() == PlSqlParser::RuleIdentifier || part->getRuleIndex() == PlSqlParser::RuleId_expression))
        {
            if (!onlyTerminal(part))
                plain = false;
            lastName = i;
        }
        else if (i == 0)
            plain = false;
    }
    if (!plain)
        return shapeGroup(rule, parent, Token::X_UNASSIGNED);

    TokenTable *table = new TokenTable(Token(parent, Position(0, 0), "", Token::S_TABLE_REF));
    own(table, "TABLEVIEW_NAME");
    Token *previous = nullptr;
    for (size_t i = 0; i < rule->children.size(); ++i)
    {
        Node *child = rule->children[i];
        Terminal *terminal = asTerminal(child);
        if (terminal && terminal->getSymbol()->getType() == PlSqlParser::PERIOD && previous && i < lastName)
        {
            addAsSpacer(terminal, previous);
            continue;
        }
        if (i <= lastName)
        {
            previous = leaf(onlyTerminal(child), table, i == lastName ? Token::L_TABLENAME : Token::X_UNASSIGNED);
            table->appendChild(previous);
        }
        else
            appendAll(table, shape(child, table));
    }

    scope()->nodeTables().insert(table->toStringRecursive(false).toUpper(), table);
    _mTablesList.append(table);
    return { table };
}

/** table [alias] or (SELECT ...) [alias] of a FROM clause */
QList<Token*> OracleStatement::shapeTableRefAux(Rule *rule, Token *parent)
{
    Token *node = nodeWithoutText(parent, Token::X_UNASSIGNED, "table_ref_aux");
    appendAll(node, shapeChildren(rule, node));

    Token *alias = nullptr;
    for (QPointer<Token> const &child : node->getChildren())
        if (child->getTokenType() == Token::L_TABLEALIAS)
            alias = child;
    if (alias)
    {
        // What the alias stands for is the first table or subquery before it
        Token *target = nullptr;
        for (QPointer<Token> const &child : node->getChildren())
        {
            if (child == alias)
                break;
            target = firstOfType(child, Token::S_TABLE_REF, Token::S_SUBQUERY_NESTED);
            if (target)
                break;
        }
        if (TokenTable *table = dynamic_cast<TokenTable*>(target))
            table->setNodeAlias(alias);
        else if (TokenSubquery *query = dynamic_cast<TokenSubquery*>(target))
            query->setNodeAlias(alias);
        if (target)
            scope()->aliasTranslation().insert(alias->toString().toUpper(), target);
    }
    return { node };
}

/** a.b.c: an identifier node whose children are the parts. Anything with arguments is not one. */
QList<Token*> OracleStatement::shapeGeneralElement(Rule *rule, Token *parent)
{
    // The rule is left recursive: ((a . b) . c)
    QList<Node*> flat;
    bool plain = true;
    std::function<void(Rule*)> flatten = [&](Rule *r)
    {
        for (Node *child : r->children)
        {
            Rule *childRule = asRule(child);
            if (childRule && childRule->getRuleIndex() == PlSqlParser::RuleGeneral_element)
                flatten(childRule);
            else
            {
                if (childRule && !onlyTerminal(childRule))
                    plain = false;
                if (Terminal *terminal = asTerminal(child))
                    if (terminal->getSymbol()->getType() != PlSqlParser::PERIOD)
                        plain = false;
                flat.append(child);
            }
        }
    };
    flatten(rule);
    if (!plain)
        return shapeGroup(rule, parent, Token::X_UNASSIGNED);

    TokenIdentifier *identifier = new TokenIdentifier(Token(parent, Position(0, 0), "", Token::S_IDENTIFIER));
    own(identifier, "ANY_ELEMENT");
    Token *previous = nullptr;
    for (Node *part : flat)
    {
        Terminal *terminal = asTerminal(part);
        if (terminal && previous)
            addAsSpacer(terminal, previous);
        else
        {
            previous = leaf(onlyTerminal(part), identifier, Token::X_UNASSIGNED);
            identifier->appendChild(previous);
        }
    }
    return { identifier };
}

/** PROCEDURE name ..., CURSOR name ..., name EXCEPTION: the name is recorded as a declaration */
QList<Token*> OracleStatement::shapeDeclaration(Rule *rule, Token *parent, Token::TokenType nameType)
{
    Token *node = nodeWithoutText(parent, Token::X_UNASSIGNED, m_parser->getRuleNames()[rule->getRuleIndex()].c_str());
    bool named = false;
    for (Node *child : rule->children)
    {
        Rule *childRule = asRule(child);
        const bool isName = childRule && (childRule->getRuleIndex() == PlSqlParser::RuleIdentifier
                                          || childRule->getRuleIndex() == PlSqlParser::RuleProcedure_name
                                          || childRule->getRuleIndex() == PlSqlParser::RuleFunction_name);
        if (isName && !named)
        {
            named = true;
            if (Terminal *terminal = onlyTerminal(child))
            {
                Token *name = leaf(terminal, node, nameType);
                name->setTokenUsageType(Token::Declaration);
                node->appendChild(name);
                _mDeclarations.insert(name->toString(), name);
                continue;
            }
            // schema.name: the last part is the name
            QList<Token*> parts = shape(child, node);
            appendAll(node, parts);
            continue;
        }
        appendAll(node, shape(child, node));
    }
    return { node };
}

QList<Token*> OracleStatement::shape(Node *node, Token *parent, Token::TokenType leafType)
{
    if (Terminal *terminal = asTerminal(node))
    {
        if (terminal->getSymbol()->getType() == antlr4::Token::EOF)
            return {};
        return { leaf(terminal, parent, leafType) };
    }

    Rule *rule = asRule(node);
    if (!rule || rule->children.empty())
        return {};

    switch (rule->getRuleIndex())
    {
        case PlSqlParser::RuleSql_unit:
        case PlSqlParser::RulePlsql_unit:
        case PlSqlParser::RuleSql_plus_command:
            classify(rule);
            break;
        case PlSqlParser::RuleQuery_block:
            return shapeQueryBlock(rule, parent);
        case PlSqlParser::RuleSubquery_factoring_clause:
            return shapeFactoring(rule, parent);
        case PlSqlParser::RuleWith_clause:
            return shapeHoisted(rule, parent, Token::S_WITH);
        case PlSqlParser::RuleFrom_clause:
            return shapeHoisted(rule, parent, Token::S_FROM);
        case PlSqlParser::RuleWhere_clause:
            return shapeHoisted(rule, parent, Token::S_WHERE);
        case PlSqlParser::RuleSubquery_operation_part:
        {
            Terminal *head = asTerminal(rule->children[0]);
            Token::TokenType type = Token::S_UNION;
            if (head && head->getSymbol()->getType() == PlSqlParser::INTERSECT)
                type = Token::S_INTERSECT;
            else if (head && head->getSymbol()->getType() == PlSqlParser::MINUS)
                type = Token::S_MINUS;
            return shapeHoisted(rule, parent, type);
        }
        case PlSqlParser::RuleSelected_list:
            return shapeList(rule, parent, Token::S_COLUMN_LIST);
        case PlSqlParser::RuleTable_ref_list:
            return shapeList(rule, parent, Token::X_UNASSIGNED);
        case PlSqlParser::RuleGroup_by_clause:
        {
            // A node of its own type, holding the GROUP that holds the rest
            Token *group = nodeWithoutText(parent, Token::S_GROUP, "group_by_clause");
            appendAll(group, shapeHoisted(rule, group, Token::L_RESERVED));
            return { group };
        }
        case PlSqlParser::RuleJoin_clause:
            return shapeJoin(rule, parent);
        case PlSqlParser::RuleTableview_name:
            return shapeTableName(rule, parent);
        case PlSqlParser::RuleTable_ref_aux:
            return shapeTableRefAux(rule, parent);
        case PlSqlParser::RuleTable_alias:
            if (Terminal *terminal = onlyTerminal(rule))
                return { leaf(terminal, parent, Token::L_TABLEALIAS) };
            break;
        case PlSqlParser::RuleGeneral_element:
            return shapeGeneralElement(rule, parent);
        case PlSqlParser::RuleLogical_expression:
            if (rule->children.size() == 3)
                return shapeLogical(rule, parent);
            break;
        case PlSqlParser::RuleRelational_expression:
        case PlSqlParser::RuleCompound_expression:
            if (rule->children.size() >= 3)
                return shapeComparison(rule, parent);
            break;
        case PlSqlParser::RuleProcedure_spec:
        case PlSqlParser::RuleProcedure_body:
        case PlSqlParser::RuleCreate_procedure_body:
            return shapeDeclaration(rule, parent, Token::L_PROCEDURENAME);
        case PlSqlParser::RuleFunction_spec:
        case PlSqlParser::RuleFunction_body:
        case PlSqlParser::RuleCreate_function_body:
            return shapeDeclaration(rule, parent, Token::L_FUNCTIONNAME);
        case PlSqlParser::RuleCursor_declaration:
            return shapeDeclaration(rule, parent, Token::L_CURSORNAME);
        case PlSqlParser::RuleType_declaration:
        case PlSqlParser::RuleSubtype_declaration:
            return shapeDeclaration(rule, parent, Token::L_DATATYPE);
        case PlSqlParser::RuleException_declaration:
            return shapeDeclaration(rule, parent, Token::L_EXCEPTIONNAME);
        case PlSqlParser::RuleVariable_declaration:
            return shapeDeclaration(rule, parent, Token::L_VARIABLE);
        default:
            break;
    }

    // A rule passing a single element on leaves no trace
    if (rule->children.size() == 1)
        return shape(rule->children[0], parent, leafType);
    if (isKeywordLedClause(rule))
        return shapeHoisted(rule, parent, Token::L_RESERVED);
    return shapeGroup(rule, parent, Token::X_UNASSIGNED);
}

/** Parses like OracleStatement, but does not give up on a syntax error: the
 * parser skips or supplies tokens and carries on, and the tree holds what it
 * could make of the text. For features where part of an answer is better
 * than none, like the Outline of a package that uses something the grammar
 * does not know. Indenting and anything else that writes the text back must
 * not use it. */
class OracleTolerantStatement : public OracleStatement
{
    public:
        OracleTolerantStatement(const QString &statement, const QString &name)
            : OracleStatement(statement, name, true)
        {}
};

}; // namespace SQLParser

// The grammar covers SQL and PL/SQL, the two names are historical
toRegisterInFactory<SQLParser::OracleStatement, StatementFactTwoParmSing> regOracleDMLStatement("OracleDML");
toRegisterInFactory<SQLParser::OracleStatement, StatementFactTwoParmSing> regOraclePLSQLStatement("OraclePLSQL");
toRegisterInFactory<SQLParser::OracleTolerantStatement, StatementFactTwoParmSing> regOracleTolerantStatement("OracleTolerant");
