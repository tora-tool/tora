// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Before any Qt header: ANTLR has members named "emit"
#include "parsing/tomysqlparse.h"
#include "parsing/tosqlformatcore.h"

/* The formatter for MySQL
 *
 * It works as the one for Oracle (see the top of tosqlformat.cpp) and shares
 * its document, printer and builder core (tosqlformatcore.h); what differs
 * is the grammar, extlibs/mysql-grammar, and the layouts of its rules:
 *  - queries, UPDATE, DELETE, INSERT and REPLACE as clauses, in the river of
 *    the Toad style or the indented clauses of the modern one;
 *  - AND and OR, joins, CASE, UNION and WITH as in Oracle's SQL;
 *  - CREATE TABLE with a column a line, as SHOW CREATE TABLE writes it;
 *  - the bodies of procedures, functions, triggers and events: BEGIN ... END,
 *    IF, CASE and the loops with their statements indented.
 * Two things are MySQL's own:
 *  - names are never changed in case: the names of tables and schemas
 *    depend on it where the server's files do (lower_case_table_names);
 *  - a text with version comments, /*!80000 ... * /, is refused: what is
 *    between the markers is code to the parser, and the markers, which the
 *    layout would lose, decide whether it runs.
 * The grammar takes statements ended by a semicolon. A text without one at
 * its end is given one to be read and laid out, and it is taken off again.
 */
using toMySqlParse::MySQLLexer;
using toMySqlParse::MySQLParser;

namespace
{

using namespace toSqlFormatCore;
typedef MySQLParser P;

bool isComment(const antlr4::Token *token)
{
    const size_t type = token->getType();
    return type == MySQLLexer::BLOCK_COMMENT || type == MySQLLexer::POUND_COMMENT || type == MySQLLexer::DASHDASH_COMMENT;
}

// The markers of a version comment, /*!80000 and its end, and a comment
// that is not closed: hidden tokens that are not comments to be kept
bool isMarker(const antlr4::Token *token)
{
    const size_t type = token->getType();
    return type == MySQLLexer::VERSION_COMMENT_START || type == MySQLLexer::MYSQL_COMMENT_START
           || type == MySQLLexer::VERSION_COMMENT_END || type == MySQLLexer::INVALID_BLOCK_COMMENT;
}

/** Turns a parse tree of the MySQL grammar into a document */
class MySqlBuilder : public BuilderBase
{
    public:
        MySqlBuilder(antlr4::CommonTokenStream &tokens, const P &parser, const toSqlFormatOptions &options)
            : BuilderBase(tokens, options)
            , m_vocabulary(parser.getVocabulary())
        {
            const std::vector<std::string> &ruleNames = parser.getRuleNames();
            // The rules whose opening parenthesis follows a word without a
            // space: calls of functions, the length and precision of a type
            static const char *const callLike[] = {
                "unctionCall", "sumExpr", "jsonFunction", "fieldLength", "precision", "Precision", "floatOptions",
                "FloatOptions", "castType", "dataType", "groupingOperation", "FunctionParameters", "jsonValue"
            };
            for (size_t i = 0; i < ruleNames.size(); ++i)
                for (const char *part : callLike)
                    if (ruleNames[i].find(part) != std::string::npos)
                        m_callRules.insert(i);
            // A keyword that is a name where it stands: in these rules
            for (size_t i = 0; i < ruleNames.size(); ++i)
                if (ruleNames[i].find("Keyword") != std::string::npos)
                    m_nameRules.insert(i);
            m_nameRules << P::RuleIdentifier << P::RulePureIdentifier << P::RuleLabelIdentifier;
            m_declarationRules << P::RuleCreateProcedure << P::RuleCreateFunction;
            attachComments();
        }

        DocPtr build(P::QueriesContext *tree)
        {
            classify(tree);
            return script(tree);
        }

    protected:
        bool commentToken(const antlr4::Token *token) const override
        {
            return isComment(token);
        }
        bool blockComment(const antlr4::Token *token) const override
        {
            return token->getType() == MySQLLexer::BLOCK_COMMENT;
        }
        bool isOperator(const QString &word) const override
        {
            static const QSet<QString> operators = {
                "&&", "%", "<=>", "->", "->>", "<<", ">>", "&", "!"
            };
            return operators.contains(word) || BuilderBase::isOperator(word);
        }
        int joinedHere(const antlr4::Token *left, const antlr4::Token *right) const override
        {
            const QString l = text(left), r = text(right);
            // The lexer takes these words for functions only when "(" follows
            // them at once, as the server does: a space would make them names
            static const QSet<size_t> functions = {
                MySQLLexer::ADDDATE_SYMBOL, MySQLLexer::BIT_AND_SYMBOL, MySQLLexer::BIT_OR_SYMBOL, MySQLLexer::BIT_XOR_SYMBOL,
                MySQLLexer::CAST_SYMBOL, MySQLLexer::COUNT_SYMBOL, MySQLLexer::CURDATE_SYMBOL, MySQLLexer::CURTIME_SYMBOL,
                MySQLLexer::DATE_ADD_SYMBOL, MySQLLexer::DATE_SUB_SYMBOL, MySQLLexer::EXTRACT_SYMBOL, MySQLLexer::GROUP_CONCAT_SYMBOL,
                MySQLLexer::MAX_SYMBOL, MySQLLexer::MIN_SYMBOL, MySQLLexer::NOW_SYMBOL, MySQLLexer::POSITION_SYMBOL,
                MySQLLexer::STDDEV_SAMP_SYMBOL, MySQLLexer::STD_SYMBOL, MySQLLexer::SUBDATE_SYMBOL, MySQLLexer::SUBSTRING_SYMBOL,
                MySQLLexer::SUM_SYMBOL, MySQLLexer::SYSDATE_SYMBOL, MySQLLexer::TRIM_SYMBOL, MySQLLexer::USER_SYMBOL,
                MySQLLexer::VARIANCE_SYMBOL, MySQLLexer::VAR_SAMP_SYMBOL
            };
            if (r == "(" && functions.contains(left->getType()))
                return 1;
            // a character set before a string: _utf8mb4'text'
            if (left->getType() == MySQLLexer::UNDERSCORE_CHARSET)
                return 1;
            // @@global.x, @var
            if (l == "@@" || l == "@")
                return 1;
            // a label: "loop1: LOOP"
            if (r == ":" && info(right).rule == P::RuleLabel)
                return 1;
            if (r == "(")
            {
                // the name of a function, and the parenthesis of the
                // expression it takes: VALUES(b), ENUM('a', 'b'), ROW_NUMBER()
                if (m_callRules.contains(info(left).rule) && !isOperator(l) && (info(right).rule == P::RuleExprWithParentheses || info(right).rule == P::RuleStringList
                                                                                   || info(right).rule == P::RuleParentheses))
                    return 1;
                // a call: COUNT(*), NOW(), IF(a, b, c), whatever the word
                // before it, unless that is an operator
                if (m_callRules.contains(info(right).rule) && !isOperator(l) && !m_declarationRules.contains(info(right).rule))
                    return 1;
                // CAST(...), CONVERT(...), DEFAULT(a), VALUES(a), ROW(1, 2)
                static const QSet<QString> calls = { "CAST", "CONVERT", "DEFAULT", "VALUES", "ROW", "CHAR" };
                if (info(right).rule == P::RuleSimpleExpr && info(left).keyword && calls.contains(l.toUpper()))
                    return 1;
            }
            return -1;
        }

    private:
        // Keywords are the tokens the grammar calls *_SYMBOL, except where
        // they stand as a name. A name is never changed in case: MySQL's
        // names of tables and schemas may depend on it.
        void classify(Node *node)
        {
            if (Terminal *terminal = dynamic_cast<Terminal*>(node))
            {
                const antlr4::Token *token = terminal->getSymbol();
                const size_t index = token->getTokenIndex();
                if (index >= m_info.size())
                    return;
                const Rule *parent = dynamic_cast<Rule*>(terminal->parent);
                m_info[index].rule = parent ? parent->getRuleIndex() : size_t(-1);
                const QString word = text(token);
                bool isWord = !word.isEmpty() && (word[0].isLetter() || word[0] == '_');
                for (const QChar c : word)
                    isWord = isWord && (c.isLetterOrNumber() || c == '_' || c == '$');
                const std::string symbol(m_vocabulary.getSymbolicName(token->getType()));
                const bool keywordToken = symbol.size() > 7 && symbol.compare(symbol.size() - 7, 7, "_SYMBOL") == 0;
                m_info[index].keyword = isWord && keywordToken && !m_nameRules.contains(m_info[index].rule);
                m_info[index].name = false;
                return;
            }
            for (Node *child : node->children)
                classify(child);
        }

        void addClauses(Node *node, Series &series, bool hard = false)
        {
            Rule *childRule = dynamic_cast<Rule*>(node);
            if (childRule && (!childRule->getStart() || !childRule->getStop() || childRule->children.empty()
                              || childRule->getStop()->getTokenIndex() < childRule->getStart()->getTokenIndex()))
                return; // matched nothing
            const size_t before = series.size();
            if (childRule && seriesOf(childRule, series))
            {
                if (hard && series.size() > before)
                    series[before].hard = true;
                return;
            }
            const Item part = item(node);
            if (part.doc)
                series.push_back(wholeClause(part.doc, hard));
        }

        // The parts of UNION, EXCEPT and INTERSECT, which the grammar nests to the right
        void setOperands(Rule *body, Items &parts)
        {
            for (Node *child : body->children)
            {
                Rule *childRule = dynamic_cast<Rule*>(child);
                if (childRule && childRule->getRuleIndex() == P::RuleQueryExpressionBody)
                    setOperands(childRule, parts);
                else
                {
                    Item part = item(child);
                    if (part.doc)
                        parts.push_back(std::move(part));
                }
            }
        }

        // The clauses of a rule, added to the series. False, and nothing
        // added, if the rule is not laid out as clauses. A query gives its
        // clauses to the statement it is in, so that ORDER BY and LIMIT,
        // which the grammar has outside the query, stand in the same river.
        bool seriesOf(Rule *rule, Series &series)
        {
            switch (rule->getRuleIndex())
            {
                case P::RuleFromClause:
                case P::RuleWhereClause:
                case P::RuleGroupByClause:
                case P::RuleHavingClause:
                case P::RuleOrderClause:
                case P::RuleLimitClause:
                case P::RuleSimpleLimitClause:
                case P::RuleWindowClause:
                case P::RuleQualifyClause:
                case P::RuleIntoClause:
                case P::RuleLockingClause:
                case P::RuleInsertUpdateList:
                case P::RuleInsertValues:
                {
                    const Items all = items(rule);
                    series.push_back(clauseOf(all));
                    return true;
                }

                case P::RuleSelectStatement:
                case P::RuleQueryExpressionWithOptLockingClauses:
                case P::RuleLockingClauseList:
                case P::RuleQueryPrimary:
                    for (Node *child : rule->children)
                        addClauses(child, series);
                    return true;

                case P::RuleQueryExpression:
                {
                    // WITH ..., and the query below it on a line of its own,
                    // laid out as one: its clauses break only if it does not fit
                    Series query;
                    bool with = false;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && childRule->getRuleIndex() == P::RuleWithClause)
                        {
                            const Item part = item(child);
                            if (part.doc)
                                series.push_back(wholeClause(part.doc));
                            with = true;
                            continue;
                        }
                        addClauses(child, with ? query : series);
                    }
                    if (with && !query.empty())
                        series.push_back(wholeClause(finalize(query), true));
                    return true;
                }

                case P::RuleQueryExpressionBody:
                {
                    Items parts;
                    setOperands(rule, parts);
                    if (parts.size() == 1 && rule->children.size() == 1)
                    {
                        addClauses(rule->children[0], series);
                        return true;
                    }
                    // UNION and its like: each query, and each operator, on lines of their own
                    std::vector<DocPtr> keywords;
                    for (size_t i = 0; i < parts.size(); ++i)
                    {
                        if (parts[i].isTerminal() || parts[i].rule() == P::RuleUnionOption)
                        {
                            if (!keywords.empty())
                                keywords.push_back(text(" "));
                            keywords.push_back(parts[i].doc);
                            continue;
                        }
                        if (!keywords.empty())
                        {
                            series.push_back(wholeClause(concat(std::move(keywords)), true));
                            keywords.clear();
                        }
                        series.push_back(wholeClause(parts[i].doc, i > 0));
                    }
                    return true;
                }

                case P::RuleQuerySpecification:
                {
                    // SELECT, its options and what is selected are the first clause
                    Items first;
                    size_t i = 0;
                    for (; i < rule->children.size(); ++i)
                    {
                        Item part = item(rule->children[i]);
                        const bool list = part.rule() == P::RuleSelectItemList;
                        if (part.doc)
                            first.push_back(std::move(part));
                        if (list)
                            break;
                    }
                    if (toad() && first.size() > 2)
                    {
                        // SELECT DISTINCT a,
                        //                 b
                        Clause select = clauseOf(first, 0, 1);
                        std::vector<DocPtr> body;
                        for (size_t k = 1; k + 1 < first.size(); ++k)
                        {
                            body.push_back(first[k].doc);
                            body.push_back(text(" "));
                        }
                        body.push_back(align(first.back().doc));
                        select.body = concat(std::move(body));
                        series.push_back(select);
                    }
                    else
                        series.push_back(clauseOf(first));
                    for (++i; i < rule->children.size(); ++i)
                        addClauses(rule->children[i], series);
                    return true;
                }

                case P::RuleUpdateStatement:
                case P::RuleDeleteStatement:
                {
                    // UPDATE t / SET ... / WHERE ..., DELETE FROM t / WHERE ...;
                    // the multi-table forms start a clause at USING and FROM too
                    static const QSet<QString> starts = { "SET", "USING", "FROM" };
                    Items current;
                    bool hard = false;
                    const auto flush = [&]()
                    {
                        if (current.empty())
                            return;
                        Clause part = clauseOf(current);
                        part.hard = hard;
                        hard = false;
                        series.push_back(part);
                        current.clear();
                    };
                    for (Node *child : rule->children)
                    {
                        Item part = item(child);
                        if (!part.doc)
                            continue;
                        const size_t index = part.rule();
                        if (index == P::RuleWithClause)
                        {
                            series.push_back(wholeClause(part.doc));
                            hard = true;
                            continue;
                        }
                        if (index == P::RuleWhereClause || index == P::RuleOrderClause || index == P::RuleSimpleLimitClause)
                        {
                            flush();
                            addClauses(child, series);
                            continue;
                        }
                        // DELETE FROM t: FROM belongs to the first clause
                        if (part.isTerminal() && info(part.first).keyword && starts.contains(text(part.first).toUpper())
                                && !current.empty() && !(current.back().isTerminal() && info(current.back().first).keyword))
                            flush();
                        current.push_back(std::move(part));
                    }
                    flush();
                    return true;
                }

                case P::RuleInsertStatement:
                case P::RuleReplaceStatement:
                {
                    // INSERT INTO t (a, b) / VALUES (1, 2) / ON DUPLICATE KEY UPDATE ...
                    Items current;
                    const auto flush = [&]()
                    {
                        if (!current.empty())
                            series.push_back(clauseOf(current));
                        current.clear();
                    };
                    std::function<void(Node*)> add = [&](Node *child)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        const size_t index = childRule ? childRule->getRuleIndex() : size_t(-1);
                        if (index == P::RuleInsertFromConstructor || index == P::RuleInsertQueryExpression)
                        {
                            for (Node *grandChild : childRule->children)
                                add(grandChild);
                            return;
                        }
                        Item part = item(child);
                        if (!part.doc)
                            return;
                        if (index == P::RuleInsertValues || index == P::RuleInsertUpdateList || index == P::RuleValuesReference)
                        {
                            flush();
                            series.push_back(clauseOf(items(childRule)));
                            return;
                        }
                        if (index == P::RuleQueryExpression || index == P::RuleQueryExpressionParens
                                || index == P::RuleQueryExpressionWithOptLockingClauses)
                        {
                            // INSERT ... SELECT: in the river of Toad the
                            // clauses of the query stand in that of INSERT INTO;
                            // otherwise the query is one part
                            flush();
                            if (toad())
                                addClauses(child, series);
                            else
                                series.push_back(wholeClause(part.doc));
                            return;
                        }
                        if (part.isTerminal() && isKeyword(part.first, "SET"))
                            flush();
                        current.push_back(std::move(part));
                    };
                    for (Node *child : rule->children)
                        add(child);
                    flush();
                    return true;
                }

                default:
                    return false;
            }
        }

        // AND, OR and XOR: one operand a line if they do not fit on one
        static Terminal *logicalOperator(Rule *rule)
        {
            if (!(dynamic_cast<P::ExprAndContext*>(rule) || dynamic_cast<P::ExprOrContext*>(rule) || dynamic_cast<P::ExprXorContext*>(rule))
                    || rule->children.size() != 3)
                return nullptr;
            return dynamic_cast<Terminal*>(rule->children[1]);
        }

        void logicalOperands(Rule *rule, std::vector<DocPtr> &parts)
        {
            Terminal *op = logicalOperator(rule);
            Rule *left = op ? dynamic_cast<Rule*>(rule->children[0]) : nullptr;
            Rule *right = op ? dynamic_cast<Rule*>(rule->children[2]) : nullptr;
            if (!left || !right)
            {
                parts.push_back(this->rule(rule));
                return;
            }
            // "a AND b OR c": the AND is a part of the OR, not one more of its operands
            Terminal *leftOp = logicalOperator(left);
            if (leftOp && leftOp->getSymbol()->getType() != op->getSymbol()->getType())
                parts.push_back(toad() ? align(this->rule(left)) : this->rule(left));
            else
                logicalOperands(left, parts);
            parts.push_back(leaf(Doc::Line));
            parts.push_back(concat({ terminal(op), text(" "), this->rule(right) }));
        }

        // Statements or declarations of a body: each on a line of its own
        DocPtr statements(Rule *rule)
        {
            const Items all = items(rule);
            std::vector<DocPtr> parts;
            for (size_t i = 0; i < all.size(); ++i)
            {
                if (i > 0 && !all[i].is(";"))
                {
                    parts.push_back(leaf(Doc::HardLine));
                    if (info(all[i].first).blankBefore)
                        parts.push_back(leaf(Doc::BlankLine));
                }
                parts.push_back(all[i].doc);
            }
            return concat(std::move(parts));
        }

        // The parts of a block, with what the grammar nests in rules of
        // their own taken out: IF a THEN ... ELSEIF b THEN ... ELSE ... END IF
        void blockParts(Rule *rule, Items &parts)
        {
            for (Node *child : rule->children)
            {
                Rule *childRule = dynamic_cast<Rule*>(child);
                const size_t index = childRule ? childRule->getRuleIndex() : size_t(-1);
                if (index == P::RuleIfBody || index == P::RuleThenStatement || index == P::RuleElseStatement || index == P::RuleBeginEndBlock
                        || index == P::RuleUnlabeledControl || index == P::RuleLoopBlock || index == P::RuleWhileDoBlock
                        || index == P::RuleRepeatUntilBlock)
                {
                    blockParts(childRule, parts);
                    continue;
                }
                Item part = item(child);
                if (part.doc)
                    parts.push_back(std::move(part));
            }
        }

        // BEGIN ... END, IF, the loops and CASE: the keywords and conditions
        // on lines of their own, the statements between them indented.
        //   IF a > 1 THEN
        //       SET b = 1;
        //   ELSE
        //       SET b = 2;
        //   END IF
        DocPtr block(Rule *rule)
        {
            Items all;
            blockParts(rule, all);
            const bool isCase = rule->getRuleIndex() == P::RuleCaseStatement;
            std::vector<DocPtr> parts;
            Items line;
            int level = 0; // CASE: its WHEN and ELSE one level in
            const auto flushLine = [&]()
            {
                if (line.empty())
                    return;
                DocPtr doc = sequence(line);
                if (parts.empty())
                    parts.push_back(doc);
                else
                    parts.push_back(level > 0 ? nest(concat({ leaf(Doc::HardLine), doc })) : concat({ leaf(Doc::HardLine), doc }));
                line.clear();
            };
            for (size_t i = 0; i < all.size(); ++i)
            {
                const size_t index = all[i].rule();
                if (index == P::RuleCompoundStatementList || index == P::RuleSpDeclarations)
                {
                    flushLine();
                    DocPtr body = nest(concat({ leaf(Doc::HardLine), all[i].doc }));
                    parts.push_back(level > 0 ? nest(body) : body);
                    continue;
                }
                if (isCase && (index == P::RuleWhenExpression || (all[i].isTerminal() && isKeyword(all[i].first, "ELSE"))))
                {
                    flushLine();
                    level = 1;
                }
                if (isCase && all[i].isTerminal() && isKeyword(all[i].first, "END"))
                {
                    flushLine();
                    level = 0;
                }
                // the end of a block after its statements starts a line
                if (all[i].isTerminal() && (isKeyword(all[i].first, "END") || isKeyword(all[i].first, "UNTIL")
                                            || isKeyword(all[i].first, "ELSE") || isKeyword(all[i].first, "ELSEIF"))
                        && line.empty() == false && i > 0 && all[i - 1].rule() == P::RuleCompoundStatementList)
                    flushLine();
                if (i > 0 && (all[i - 1].rule() == P::RuleCompoundStatementList || all[i - 1].rule() == P::RuleSpDeclarations))
                    flushLine();
                line.push_back(all[i]);
            }
            flushLine();
            return concat(std::move(parts));
        }

        // CREATE PROCEDURE p (a INT) / BEGIN ... END: the body starts a line
        DocPtr routine(Rule *rule, size_t bodyRule)
        {
            const Items all = items(rule);
            size_t body = 0;
            while (body < all.size() && all[body].rule() != bodyRule)
                ++body;
            if (body == 0 || body >= all.size())
                return sequence(all);
            return concat({ sequence(all, 0, body), leaf(Doc::HardLine), all[body].doc });
        }

        DocPtr rule(Rule *rule) override
        {
            switch (rule->getRuleIndex())
            {
                case P::RuleCompoundStatementList:
                case P::RuleSpDeclarations:
                    return statements(rule);

                case P::RuleBeginEndBlock:
                case P::RuleIfStatement:
                case P::RuleLoopBlock:
                case P::RuleWhileDoBlock:
                case P::RuleRepeatUntilBlock:
                case P::RuleCaseStatement:
                    return block(rule);

                case P::RuleCreateProcedure:
                case P::RuleCreateFunction:
                    return routine(rule, P::RuleStoredRoutineBody);
                case P::RuleCreateTrigger:
                case P::RuleCreateEvent:
                    return routine(rule, P::RuleCompoundStatement);

                case P::RuleCreateStatement:
                {
                    // CREATE and what is created: a table, a procedure, ... laid out by its own rule
                    const Items all = items(rule);
                    if (all.size() == 2 && all[0].isTerminal())
                        return concat({ all[0].doc, text(" "), all[1].doc });
                    break;
                }

                case P::RuleCreateTable:
                {
                    // TABLE t (                    as SHOW CREATE TABLE writes it
                    //     a INT,
                    //     b VARCHAR(10)
                    // ) ENGINE = InnoDB
                    const Items all = items(rule);
                    size_t open = 0;
                    while (open < all.size() && !all[open].is("("))
                        ++open;
                    if (open == 0 || open + 2 >= all.size() || all[open + 1].rule() != P::RuleTableElementList || !all[open + 2].is(")"))
                        break;
                    const Items elements = items(dynamic_cast<Rule*>(all[open + 1].node));
                    std::vector<DocPtr> inside;
                    size_t begin = 0;
                    for (size_t i = 0; i <= elements.size(); ++i)
                    {
                        if (i < elements.size() && !elements[i].is(","))
                            continue;
                        inside.push_back(leaf(Doc::HardLine));
                        inside.push_back(sequence(elements, begin, i));
                        if (i < elements.size())
                            inside.push_back(elements[i].doc);
                        begin = i + 1;
                    }
                    std::vector<DocPtr> parts { sequence(all, 0, open), text(" "), all[open].doc, nest(concat(std::move(inside))),
                                                leaf(Doc::HardLine), all[open + 2].doc };
                    if (open + 3 < all.size())
                    {
                        parts.push_back(text(" "));
                        parts.push_back(sequence(all, open + 3, all.size()));
                    }
                    return concat(std::move(parts));
                }

                case P::RuleCreateView:
                case P::RuleCursorDeclaration:
                case P::RuleHandlerDeclaration:
                {
                    // A header and a statement: VIEW v AS / SELECT ..., DECLARE
                    // c CURSOR FOR / SELECT ..., on one line if they fit
                    Items all;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && childRule->getRuleIndex() == P::RuleViewTail)
                        {
                            for (Item &part : items(childRule))
                                all.push_back(std::move(part));
                            continue;
                        }
                        Item part = item(child);
                        if (part.doc)
                            all.push_back(std::move(part));
                    }
                    static const QSet<size_t> statementRules = { P::RuleViewQueryBlock, P::RuleSelectStatement, P::RuleCompoundStatement };
                    size_t at = 0;
                    while (at < all.size() && !statementRules.contains(all[at].rule()))
                        ++at;
                    if (at == 0 || at + 1 != all.size())
                        return sequence(all);
                    return group(concat({ sequence(all, 0, at), nest(concat({ leaf(Doc::Line), all[at].doc })) }));
                }

                case P::RuleExpr:
                    if (Terminal *op = logicalOperator(rule))
                    {
                        std::vector<DocPtr> parts;
                        logicalOperands(rule, parts);
                        if (toad())
                        {
                            // Toad:  WHERE     a = 1
                            //              AND b = 2
                            parts.insert(parts.begin(), ifBreak(QString(text(op->getSymbol()).size() + 1, ' ')));
                            return group(align(concat(std::move(parts))));
                        }
                        return group(concat(std::move(parts)));
                    }
                    break;

                case P::RuleTableReference:
                {
                    // A table and its joins. Two joins or more get a line each.
                    const Items all = items(rule);
                    int joins = 0;
                    for (const Item &part : all)
                        joins += part.rule() == P::RuleJoinedTable;
                    return lines(all, joins > 1 ? QSet<size_t> { P::RuleJoinedTable } : QSet<size_t>());
                }

                case P::RuleWithClause:
                {
                    const Items all = items(rule);
                    return clause(all, 0, all.size());
                }

                case P::RuleSimpleExpr:
                    if (dynamic_cast<P::SimpleExprCaseContext*>(rule))
                    {
                        // CASE ... END on one line, or WHEN and ELSE on a line each
                        const Items all = items(rule);
                        std::vector<DocPtr> head, body, tail;
                        for (size_t i = 0; i < all.size(); ++i)
                        {
                            const Item &part = all[i];
                            if (part.isTerminal() && isKeyword(part.first, "END"))
                                tail.push_back(part.doc);
                            else if (part.rule() == P::RuleWhenExpression || part.rule() == P::RuleElseExpression)
                            {
                                body.push_back(leaf(Doc::Line));
                                body.push_back(part.doc);
                            }
                            else if (part.rule() == P::RuleThenExpression)
                            {
                                body.push_back(text(" "));
                                body.push_back(part.doc);
                            }
                            else
                            {
                                if (!head.empty())
                                    head.push_back(text(" "));
                                head.push_back(part.doc);
                            }
                        }
                        DocPtr whole = concat({ concat(std::move(head)), nest(concat(std::move(body))), leaf(Doc::Line), concat(std::move(tail)) });
                        return group(toad() ? align(whole) : whole);
                    }
                    break;

                case P::RuleUpdateStatement:
                case P::RuleDeleteStatement:
                case P::RuleInsertStatement:
                case P::RuleReplaceStatement:
                {
                    Series series;
                    if (seriesOf(rule, series))
                        return finalize(series, true);
                    break;
                }

                default:
                {
                    Series series;
                    if (seriesOf(rule, series))
                        return finalize(series);
                    break;
                }
            }
            return sequence(items(rule));
        }

        // The statements of a script, each starting a line. An empty line
        // between two of them stays.
        DocPtr script(P::QueriesContext *tree)
        {
            std::vector<DocPtr> parts;
            const antlr4::Token *last = nullptr;
            for (Node *child : tree->children)
            {
                Terminal *leafNode = dynamic_cast<Terminal*>(child);
                if (leafNode && leafNode->getSymbol()->getType() == antlr4::Token::EOF)
                {
                    // comments after the last statement
                    const TokenInfo &about = info(leafNode->getSymbol());
                    if (!about.leading.isEmpty() && last)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        if (about.blankBefore)
                            parts.push_back(leaf(Doc::BlankLine));
                    }
                    for (qsizetype i = 0; i < about.leading.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(about.leading[i].isEmpty() || about.leading[i - 1].isEmpty() ? Doc::BlankLine : Doc::HardLine));
                        if (!about.leading[i].isEmpty())
                            parts.push_back(text(about.leading[i]));
                    }
                    continue;
                }
                const Item part = item(child);
                if (!part.doc)
                    continue;
                if (last)
                {
                    parts.push_back(leaf(Doc::HardLine));
                    if (info(part.first).blankBefore)
                        parts.push_back(leaf(Doc::BlankLine));
                }
                parts.push_back(part.doc);
                last = part.last;
            }
            return concat(std::move(parts));
        }

        const antlr4::dfa::Vocabulary &m_vocabulary;
        QSet<size_t> m_nameRules;
};

/** The tokens of a text, for the comparison of the text before and after */
struct Lexed
{
    struct Token
    {
        size_t type;
        QString text;
        size_t index;       // in the stream
        size_t start, stop; // in the text, in code points
    };
    QList<Token> tokens;
    QStringList comments;
    bool markers = false; // version comments, or a comment not closed

    Lexed(const QString &sql, const toSqlFormatOptions &options)
    {
        const QByteArray utf8 = sql.toUtf8();
        antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
        MySQLLexer lexer(&input);
        lexer.removeErrorListeners();
        toMySqlParse::setUp(lexer, nullptr, options.serverVersion, options.ansiQuotes);
        antlr4::CommonTokenStream stream(&lexer);
        stream.fill();
        toMySqlParse::prepare(stream, options.ansiQuotes);
        for (const antlr4::Token *token : stream.getTokens())
        {
            if (token->getType() == antlr4::Token::EOF)
                continue;
            QString string = toSqlFormatCore::text(token);
            if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                tokens << Token { token->getType(), string, token->getTokenIndex(), token->getStartIndex(), token->getStopIndex() };
            else if (isComment(token))
            {
                while (!string.isEmpty() && string.back().isSpace())
                    string.chop(1);
                comments << string;
            }
            else if (isMarker(token))
                markers = true;
        }
    }
};

// The text with a character put in or taken out at a place counted in code points, as ANTLR counts
QString insertAt(const QString &text, size_t at, const QString &what)
{
    QList<uint> points = text.toUcs4();
    const QList<uint> inserted = what.toUcs4();
    for (qsizetype i = 0; i < inserted.size(); ++i)
        points.insert(qsizetype(at) + i, inserted[i]);
    return QString::fromUcs4(reinterpret_cast<const char32_t*>(points.constData()), points.size());
}

QString removeAt(const QString &text, size_t at)
{
    QList<uint> points = text.toUcs4();
    points.remove(qsizetype(at));
    return QString::fromUcs4(reinterpret_cast<const char32_t*>(points.constData()), points.size());
}

}

toSqlFormatResult toSqlFormatMySql(const QString &sql, const toSqlFormatOptions &options)
{
    toSqlFormatResult result;
    result.text = sql;

    const bool windowsLineEnds = sql.contains("\r\n");
    QString source = sql;
    if (windowsLineEnds)
        source.replace("\r\n", "\n");

    const Lexed original(source, options);
    if (original.markers)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: it has a version comment (/*! ... */) "
                                                   "or a comment that is not closed, which are left as they are.");
        return result;
    }
    if (original.tokens.isEmpty())
    {
        result.ok = true;
        return result;
    }
    // The grammar wants a semicolon at the end: one is put in to read the
    // text, right behind its last token, and taken out of the result
    const bool added = original.tokens.last().text != ";";
    if (added)
        source = insertAt(source, original.tokens.last().stop + 1, ";");

    const QByteArray utf8 = source.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    ErrorListener errors;
    MySQLLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    MySQLParser parser(&tokens);
    toMySqlParse::setUp(lexer, &parser, options.serverVersion, options.ansiQuotes);
    tokens.fill();
    toMySqlParse::prepare(tokens, options.ansiQuotes);

    parser.removeErrorListeners();
    // As for Oracle: the fast prediction first, the full one if that fails
    P::QueriesContext *tree = nullptr;
    parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
    parser.setErrorHandler(std::make_shared<antlr4::BailErrorStrategy>());
    try
    {
        tree = parser.queries();
    }
    catch (antlr4::ParseCancellationException const &)
    {
        tokens.seek(0);
        parser.reset();
        parser.addErrorListener(&errors);
        parser.setErrorHandler(std::make_shared<antlr4::DefaultErrorStrategy>());
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL);
        tree = parser.queries();
    }
    if (!errors.first.isEmpty())
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: its syntax is not understood at %1").arg(errors.first);
        return result;
    }

    MySqlBuilder builder(tokens, parser, options);
    QString laidOut = Printer(options.lineWidth, options.indentWidth).print(builder.build(tree));
    if (source.endsWith('\n'))
        laidOut += '\n';

    // Only white space and the case of keywords may have changed
    const Lexed before(source, options), after(laidOut, options);
    bool same = before.tokens.size() == after.tokens.size() && before.comments == after.comments && !after.markers;
    for (qsizetype i = 0; same && i < before.tokens.size(); ++i)
    {
        const Lexed::Token &was = before.tokens[i], &is = after.tokens[i];
        same = was.type == is.type
               && (was.text == is.text
                   || (builder.caseMayChange(was.index) && was.text.compare(is.text, Qt::CaseInsensitive) == 0));
        // operators of several characters that were written together stay so
        if (same && i > 0 && before.tokens[i - 1].stop + 1 == was.start
                && isOperatorPart(before.tokens[i - 1].text) && isOperatorPart(was.text))
            same = after.tokens[i - 1].stop + 1 == is.start;
    }
    if (!same)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: the result would not have been the same statement.");
        return result;
    }
    // the semicolon that was put in goes again: the last token of the result
    if (added)
        laidOut = removeAt(laidOut, after.tokens.last().start);

    if (windowsLineEnds)
        laidOut.replace("\n", "\r\n");
    result.ok = true;
    result.text = laidOut;
    return result;
}
