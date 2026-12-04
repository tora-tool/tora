// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Before any Qt header: ANTLR has members named "emit"
#include "pggrammar/PostgreSQLLexer.h"
#include "pggrammar/PostgreSQLParser.h"
#include "parsing/tosqlformatcore.h"

/* The formatter for PostgreSQL
 *
 * It works as the ones for Oracle and MySQL (see the top of tosqlformat.cpp)
 * and shares their document, printer and builder core (tosqlformatcore.h);
 * what differs is the grammar, extlibs/postgresql-grammar, and the layouts
 * of its rules:
 *  - queries, UPDATE, DELETE, INSERT and MERGE as clauses, in the river of
 *    the Toad style or the indented clauses of the modern one;
 *  - AND and OR, joins, CASE, UNION and WITH as in Oracle's SQL;
 *  - CREATE TABLE with a column a line, as pg_dump writes it;
 *  - CREATE FUNCTION with each of its options on a line, as
 *    pg_get_functiondef writes it.
 * What is PostgreSQL's own:
 *  - the body of a function, in dollar quotes or in a string, is a string
 *    to the server and stays exactly as written: PL/pgSQL is not laid out;
 *  - names that are not in double quotes may change case, as in Oracle:
 *    the server folds them to lower case. Only ASCII letters change, since
 *    those are all the server folds;
 *  - a string continued on the next line, 'a'
 *    'b', is refused: the line end between the two parts is what makes them
 *    one string, and the layout could take it away.
 */
using toPgGrammar::PostgreSQLLexer;
using toPgGrammar::PostgreSQLParser;

namespace
{

using namespace toSqlFormatCore;
typedef PostgreSQLParser P;
typedef PostgreSQLLexer L;

bool isComment(const antlr4::Token *token)
{
    const size_t type = token->getType();
    return type == L::LineComment || type == L::BlockComment;
}

bool isString(size_t type)
{
    return type == L::StringConstant || type == L::EscapeStringConstant || type == L::UnicodeEscapeStringConstant
           || type == L::BinaryStringConstant || type == L::HexadecimalStringConstant;
}

bool isDollarPart(size_t type)
{
    return type == L::BeginDollarStringConstant || type == L::DollarText || type == L::EndDollarStringConstant;
}

// A character of PostgreSQL's operators (scan.l: op_chars)
bool isOperatorChar(QChar c)
{
    return QStringLiteral("~!@#^&|`?+-*/%<>=").contains(c);
}

/** Turns a parse tree of the PostgreSQL grammar into a document */
class PgBuilder : public BuilderBase
{
    public:
        PgBuilder(antlr4::CommonTokenStream &tokens, const P &parser, const toSqlFormatOptions &options)
            : BuilderBase(tokens, options)
            , m_vocabulary(parser.getVocabulary())
        {
            // The rules whose opening parenthesis follows a word without a
            // space: calls of functions, the length and precision of a type
            m_callRules << P::RuleFunc_application << P::RuleFunc_expr_common_subexpr << P::RuleType_modifiers_
                        << P::RuleBitwithlength << P::RuleCharacter << P::RuleConstcharacter << P::RuleConstdatetime
                        << P::RuleInterval_second << P::RuleFloat_ << P::RuleExplicit_row << P::RuleFunc_args
                        << P::RuleAggr_args << P::RuleSimpletypename;
            m_declarationRules << P::RuleFunc_args_with_defaults;
            // A keyword that is a name where it stands: in these rules
            m_nameRules << P::RuleUnreserved_keyword << P::RuleCol_name_keyword << P::RuleType_func_name_keyword
                        << P::RuleReserved_keyword << P::RuleBare_label_keyword;
            attachComments();
        }

        DocPtr build(P::RootContext *tree)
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
            return token->getType() == L::BlockComment;
        }
        bool isOperator(const QString &word) const override
        {
            if (word.isEmpty())
                return false;
            for (const QChar c : word)
                if (!isOperatorChar(c))
                    return BuilderBase::isOperator(word);
            return true;
        }
        int joinedHere(const antlr4::Token *left, const antlr4::Token *right) const override
        {
            const QString l = text(left), r = text(right);
            // the parts of a string in dollar quotes: $tag$ text $tag$
            if (left->getType() == L::BeginDollarStringConstant || left->getType() == L::DollarText
                    || right->getType() == L::DollarText || right->getType() == L::EndDollarStringConstant)
                return 1;
            // a::int, a[1], int[]
            if (l == "::" || r == "::" || r == "[")
                return 1;
            // Operators that were apart stay apart: written together they
            // would be read as one ("= -1" is not "=-1")
            const bool written = left->getStopIndex() + 1 == right->getStartIndex();
            if (!l.isEmpty() && !r.isEmpty() && isOperatorChar(l.back()) && isOperatorChar(r.front()))
                return written ? 1 : 0;
            // "@" is an operator of its own here, not a mark of a database link
            if (l == "@" || r == "@")
                return 0;
            return -1;
        }

    private:
        // Keywords are the tokens whose text the lexer gives, except where
        // they stand as a name. A name that is not in double quotes may
        // change case if it is written in ASCII: the server folds those
        // letters alone.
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
                bool ascii = !word.isEmpty() && (word[0].isLetter() || word[0] == '_');
                for (const QChar c : word)
                    ascii = ascii && c.unicode() < 128 && (c.isLetterOrNumber() || c == '_' || c == '$');
                const std::string literal(m_vocabulary.getLiteralName(token->getType()));
                const bool keywordToken = ascii && literal.size() > 2 && literal.front() == '\'';
                const bool nameRule = m_nameRules.contains(m_info[index].rule);
                m_info[index].keyword = keywordToken && !nameRule;
                m_info[index].name = ascii && ((keywordToken && nameRule) || token->getType() == L::Identifier);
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

        // UNION and EXCEPT (select_clause), INTERSECT (simple_select_intersect):
        // each query, and each operator, on lines of their own
        void setOperation(Rule *rule, Series &series)
        {
            const Items parts = items(rule);
            std::vector<DocPtr> keywords;
            bool first = true;
            for (const Item &part : parts)
            {
                if (part.isTerminal() || part.rule() == P::RuleAll_or_distinct)
                {
                    if (!keywords.empty())
                        keywords.push_back(text(" "));
                    keywords.push_back(part.doc);
                    continue;
                }
                if (!keywords.empty())
                {
                    series.push_back(wholeClause(concat(std::move(keywords)), true));
                    keywords.clear();
                }
                series.push_back(wholeClause(part.doc, !first));
                first = false;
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
                case P::RuleFrom_clause:
                case P::RuleWhere_clause:
                case P::RuleWhere_or_current_clause:
                case P::RuleGroup_clause:
                case P::RuleHaving_clause:
                case P::RuleSort_clause:
                case P::RuleLimit_clause:
                case P::RuleOffset_clause:
                case P::RuleWindow_clause:
                case P::RuleInto_clause:
                case P::RuleUsing_clause:
                case P::RuleReturning_clause:
                case P::RuleFor_locking_item:
                case P::RuleValues_clause:
                {
                    const Items all = items(rule);
                    series.push_back(clauseOf(all));
                    return true;
                }
                case P::RuleFor_locking_clause:
                    if (onlyChild(rule))
                    {
                        addClauses(rule->children[0], series);
                        return true;
                    }
                    series.push_back(clauseOf(items(rule)));
                    return true;

                case P::RuleSelectstmt:
                case P::RuleSelect_limit:
                case P::RuleSort_clause_:
                case P::RuleSelect_limit_:
                case P::RuleFor_locking_clause_:
                case P::RuleFor_locking_items:
                case P::RulePreparablestmt:
                    for (Node *child : rule->children)
                        addClauses(child, series);
                    return true;

                case P::RuleSelect_no_parens:
                {
                    // WITH ..., and the query below it on a line of its own,
                    // laid out as one: its clauses break only if it does not fit
                    Series query;
                    bool with = false;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && childRule->getRuleIndex() == P::RuleWith_clause)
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

                case P::RuleSelect_clause:
                case P::RuleSimple_select_intersect:
                    if (rule->children.size() == 1)
                    {
                        addClauses(rule->children[0], series);
                        return true;
                    }
                    setOperation(rule, series);
                    return true;

                case P::RuleSimple_select_pramary:
                {
                    if (!rule->children.empty() && dynamic_cast<Rule*>(rule->children[0]))
                    {
                        // VALUES ..., or a query in parentheses
                        addClauses(rule->children[0], series);
                        return true;
                    }
                    // SELECT, its options and what is selected are the first clause
                    static const QSet<size_t> clauses = {
                        P::RuleInto_clause, P::RuleFrom_clause, P::RuleWhere_clause, P::RuleGroup_clause, P::RuleHaving_clause,
                        P::RuleWindow_clause
                    };
                    Items first;
                    size_t i = 0;
                    for (; i < rule->children.size(); ++i)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(rule->children[i]);
                        if (childRule && clauses.contains(childRule->getRuleIndex()))
                            break;
                        Item part = item(rule->children[i]);
                        if (part.doc)
                            first.push_back(std::move(part));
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
                    else if (!first.empty())
                        series.push_back(clauseOf(first));
                    for (; i < rule->children.size(); ++i)
                        addClauses(rule->children[i], series);
                    return true;
                }

                case P::RuleUpdatestmt:
                case P::RuleDeletestmt:
                case P::RuleMergestmt:
                {
                    // UPDATE t / SET ... / FROM ... / WHERE ..., DELETE FROM t /
                    // USING ... / WHERE ..., MERGE INTO t / USING s / ON ... /
                    // WHEN ...: a terminal SET, USING or ON starts a clause
                    static const QSet<QString> starts = { "SET", "USING", "ON" };
                    static const QSet<size_t> clauseRules = {
                        P::RuleFrom_clause, P::RuleUsing_clause, P::RuleWhere_or_current_clause, P::RuleReturning_clause
                    };
                    static const QSet<size_t> whenRules = {
                        P::RuleMerge_insert_clause, P::RuleMerge_update_clause, P::RuleMerge_delete_clause
                    };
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
                        if (index == P::RuleWith_clause_)
                        {
                            series.push_back(wholeClause(part.doc));
                            hard = true;
                            continue;
                        }
                        if (clauseRules.contains(index))
                        {
                            flush();
                            addClauses(child, series);
                            continue;
                        }
                        if (whenRules.contains(index))
                        {
                            flush();
                            series.push_back(wholeClause(part.doc, true));
                            continue;
                        }
                        if (part.isTerminal() && info(part.first).keyword && starts.contains(text(part.first).toUpper()) && !current.empty())
                            flush();
                        current.push_back(std::move(part));
                    }
                    flush();
                    return true;
                }

                case P::RuleInsertstmt:
                {
                    // INSERT INTO t (a, b) / VALUES (1, 2) / ON CONFLICT ... / RETURNING ...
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
                    std::function<void(Node*)> add = [&](Node *child)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        const size_t index = childRule ? childRule->getRuleIndex() : size_t(-1);
                        if (index == P::RuleInsert_rest)
                        {
                            for (Node *grandChild : childRule->children)
                                add(grandChild);
                            return;
                        }
                        Item part = item(child);
                        if (!part.doc)
                            return;
                        if (index == P::RuleWith_clause_)
                        {
                            series.push_back(wholeClause(part.doc));
                            hard = true;
                            return;
                        }
                        if (index == P::RuleSelectstmt)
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
                        if (index == P::RuleOn_conflict_ || index == P::RuleReturning_clause)
                        {
                            flush();
                            series.push_back(clauseOf(items(childRule)));
                            return;
                        }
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

        // AND and OR: one operand a line if they do not fit on one. The
        // grammar has them as lists: a_expr_and (OR a_expr_and)*
        static bool isLogical(Rule *rule)
        {
            return rule && (rule->getRuleIndex() == P::RuleA_expr_or || rule->getRuleIndex() == P::RuleA_expr_and)
                   && rule->children.size() >= 3;
        }

        DocPtr logical(Rule *rule)
        {
            std::vector<DocPtr> parts;
            QString op;
            for (size_t i = 0; i < rule->children.size(); ++i)
            {
                Node *child = rule->children[i];
                if (Terminal *terminal = dynamic_cast<Terminal*>(child))
                {
                    op = text(terminal->getSymbol());
                    parts.push_back(leaf(Doc::Line));
                    parts.push_back(this->terminal(terminal));
                    parts.push_back(text(" "));
                    continue;
                }
                Rule *operand = dynamic_cast<Rule*>(child);
                DocPtr doc = this->rule(operand);
                // "a AND b OR c": the AND is a part of the OR, not one more of its operands
                if (toad() && isLogical(descend(operand)))
                    doc = align(doc);
                parts.push_back(doc);
            }
            if (toad())
            {
                // Toad:  WHERE     a = 1
                //              AND b = 2
                parts.insert(parts.begin(), ifBreak(QString(op.size() + 1, ' ')));
                return group(align(concat(std::move(parts))));
            }
            return group(concat(std::move(parts)));
        }

        // The rule an expression comes down to, through the rules of one child
        static Rule *descend(Rule *rule)
        {
            while (rule && !isLogical(rule))
            {
                Rule *only = onlyChild(rule);
                if (!only)
                    break;
                rule = only;
            }
            return rule;
        }

        DocPtr rule(Rule *rule) override
        {
            switch (rule->getRuleIndex())
            {
                case P::RuleA_expr_or:
                case P::RuleA_expr_and:
                    if (isLogical(rule))
                        return logical(rule);
                    break;

                case P::RuleTable_ref:
                {
                    // A table and its joins. Two joins or more get a line each.
                    const Items all = items(rule);
                    std::vector<size_t> starts { 0 };
                    for (size_t i = 1; i < all.size(); ++i)
                    {
                        const bool joinType = all[i].rule() == P::RuleJoin_type;
                        const bool word = all[i].isTerminal() && (isKeyword(all[i].first, "CROSS") || isKeyword(all[i].first, "NATURAL"));
                        const bool join = all[i].isTerminal() && isKeyword(all[i].first, "JOIN") && all[i - 1].rule() != P::RuleJoin_type
                                          && !(all[i - 1].isTerminal() && (isKeyword(all[i - 1].first, "CROSS") || isKeyword(all[i - 1].first, "NATURAL")));
                        const bool afterNatural = joinType && all[i - 1].isTerminal() && isKeyword(all[i - 1].first, "NATURAL");
                        if ((joinType && !afterNatural) || word || join)
                            starts.push_back(i);
                    }
                    if (starts.size() == 1)
                        break;
                    std::vector<DocPtr> parts;
                    for (size_t k = 0; k < starts.size(); ++k)
                    {
                        const size_t end = k + 1 < starts.size() ? starts[k + 1] : all.size();
                        if (k > 0)
                            parts.push_back(leaf(starts.size() > 2 ? Doc::HardLine : Doc::Line));
                        parts.push_back(sequence(all, starts[k], end));
                    }
                    return group(concat(std::move(parts)));
                }

                case P::RuleWith_clause:
                {
                    const Items all = items(rule);
                    return clause(all, 0, all.size());
                }

                case P::RuleCase_expr:
                {
                    // CASE ... END on one line, or WHEN and ELSE on a line each
                    std::vector<DocPtr> head, body, tail;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && childRule->getRuleIndex() == P::RuleWhen_clause_list)
                        {
                            for (const Item &when : items(childRule))
                            {
                                body.push_back(leaf(Doc::Line));
                                body.push_back(when.doc);
                            }
                            continue;
                        }
                        const Item part = item(child);
                        if (!part.doc)
                            continue;
                        if (part.rule() == P::RuleCase_default)
                        {
                            body.push_back(leaf(Doc::Line));
                            body.push_back(part.doc);
                        }
                        else if (part.isTerminal() && isKeyword(part.first, "END"))
                            tail.push_back(part.doc);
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

                case P::RuleCreatestmt:
                {
                    // CREATE TABLE t (                as pg_dump writes it
                    //     a integer,
                    //     b text
                    // ) PARTITION BY ...
                    const Items all = items(rule);
                    size_t open = 0;
                    while (open < all.size() && !all[open].is("("))
                        ++open;
                    if (open == 0 || open + 2 >= all.size() || all[open + 1].rule() != P::RuleOpttableelementlist || !all[open + 2].is(")"))
                        break;
                    Rule *list = onlyChild(dynamic_cast<Rule*>(all[open + 1].node));
                    if (!list)
                        break;
                    const Items elements = items(list);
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

                case P::RuleViewstmt:
                case P::RuleCreatematviewstmt:
                case P::RuleCreateasstmt:
                case P::RuleDeclarecursorstmt:
                {
                    // A header and a query: VIEW v AS / SELECT ..., on one line if they fit
                    const Items all = items(rule);
                    size_t at = 0;
                    while (at < all.size() && all[at].rule() != P::RuleSelectstmt)
                        ++at;
                    if (at == 0 || at >= all.size())
                        break;
                    std::vector<DocPtr> parts { sequence(all, 0, at), nest(concat({ leaf(Doc::Line), all[at].doc })) };
                    if (at + 1 < all.size())
                    {
                        parts.push_back(leaf(Doc::Line));
                        parts.push_back(sequence(all, at + 1, all.size()));
                    }
                    return group(concat(std::move(parts)));
                }

                case P::RuleDistinct_clause:
                {
                    // DISTINCT ON (a, b) stays on one line
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0 && !joined(all[i - 1].last, all[i].first))
                            parts.push_back(text(" "));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case P::RuleIndexstmt:
                case P::RuleRulestmt:
                {
                    // CREATE INDEX ... / WHERE ...: the condition starts a line if it does not fit
                    const Items all = items(rule);
                    size_t at = 0;
                    while (at < all.size() && all[at].rule() != P::RuleWhere_clause)
                        ++at;
                    if (at == 0 || at >= all.size())
                        break;
                    std::vector<DocPtr> parts { sequence(all, 0, at), nest(concat({ leaf(Doc::Line), all[at].doc })) };
                    if (at + 1 < all.size())
                    {
                        parts.push_back(text(" "));
                        parts.push_back(sequence(all, at + 1, all.size()));
                    }
                    return group(concat(std::move(parts)));
                }

                case P::RuleExplainstmt:
                {
                    // EXPLAIN (COSTS OFF) / the statement, on one line if they fit
                    const Items all = items(rule);
                    if (all.size() < 2 || all.back().rule() != P::RuleExplainablestmt)
                        break;
                    return group(concat({ sequence(all, 0, all.size() - 1), leaf(Doc::Line), all.back().doc }));
                }

                case P::RuleCreatefunctionstmt:
                {
                    // CREATE FUNCTION f (a integer) RETURNS integer
                    // LANGUAGE sql
                    // AS $$ ... $$
                    const Items all = items(rule);
                    size_t options = 0;
                    while (options < all.size() && all[options].rule() != P::RuleCreatefunc_opt_list)
                        ++options;
                    if (options == 0 || options >= all.size())
                        break;
                    std::vector<DocPtr> parts { sequence(all, 0, options) };
                    for (const Item &option : items(dynamic_cast<Rule*>(all[options].node)))
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(option.doc);
                    }
                    for (size_t i = options + 1; i < all.size(); ++i)
                    {
                        parts.push_back(text(" "));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case P::RuleUpdatestmt:
                case P::RuleDeletestmt:
                case P::RuleInsertstmt:
                case P::RuleMergestmt:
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

        // The statements of a script, each starting a line, with its
        // semicolon behind it. An empty line between two of them stays.
        DocPtr script(P::RootContext *tree)
        {
            std::vector<DocPtr> parts;
            const antlr4::Token *last = nullptr;
            const auto add = [&](const Item &part, bool semicolon)
            {
                if (last && !semicolon)
                {
                    parts.push_back(leaf(Doc::HardLine));
                    if (info(part.first).blankBefore)
                        parts.push_back(leaf(Doc::BlankLine));
                }
                parts.push_back(part.doc);
                last = part.last;
            };
            P::StmtmultiContext *statements = tree->stmtblock() ? tree->stmtblock()->stmtmulti() : nullptr;
            if (statements)
            {
                bool afterStatement = false;
                for (Node *child : statements->children)
                {
                    const Item part = item(child);
                    if (!part.doc)
                        continue;
                    const bool semicolon = part.is(";");
                    add(part, semicolon && afterStatement);
                    afterStatement = !semicolon;
                }
            }
            // comments after the last statement
            const antlr4::Token *end = tree->EOF() ? tree->EOF()->getSymbol() : nullptr;
            if (end)
            {
                const TokenInfo &about = info(end);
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
    bool continued = false; // a string continued on the next line
    bool psql = false;      // a command of psql, \d t: the lexer makes it the end of a statement

    explicit Lexed(const QString &sql)
    {
        const QByteArray utf8 = sql.toUtf8();
        antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
        PostgreSQLLexer lexer(&input);
        lexer.removeErrorListeners();
        antlr4::CommonTokenStream stream(&lexer);
        stream.fill();
        for (const antlr4::Token *token : stream.getTokens())
        {
            if (token->getType() == antlr4::Token::EOF)
                continue;
            QString string = toSqlFormatCore::text(token);
            if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
            {
                if (!tokens.isEmpty() && isString(tokens.last().type) && isString(token->getType()))
                    continued = true;
                if (token->getType() == L::SEMI && string != ";")
                    psql = true;
                tokens << Token { token->getType(), string, token->getTokenIndex(), token->getStartIndex(), token->getStopIndex() };
            }
            else if (isComment(token))
            {
                while (!string.isEmpty() && string.back().isSpace())
                    string.chop(1);
                comments << string;
            }
        }
    }
};

}

toSqlFormatResult toSqlFormatPostgres(const QString &sql, const toSqlFormatOptions &options)
{
    toSqlFormatResult result;
    result.text = sql;

    const bool windowsLineEnds = sql.contains("\r\n");
    QString source = sql;
    if (windowsLineEnds)
        source.replace("\r\n", "\n");

    const Lexed original(source);
    if (original.continued)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: it has a string continued on the next line "
                                                   "('a' and 'b' on lines of their own), which is left as it is.");
        return result;
    }
    if (original.psql)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: it has a command of psql (\\d and its like), "
                                                   "which is left as it is.");
        return result;
    }
    if (original.tokens.isEmpty())
    {
        result.ok = true;
        return result;
    }

    const QByteArray utf8 = source.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    ErrorListener errors;
    PostgreSQLLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    PostgreSQLParser parser(&tokens);
    tokens.fill();

    parser.removeErrorListeners();
    // As for Oracle: the fast prediction first, the full one if that fails
    P::RootContext *tree = nullptr;
    parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
    parser.setErrorHandler(std::make_shared<antlr4::BailErrorStrategy>());
    try
    {
        tree = parser.root();
    }
    catch (antlr4::ParseCancellationException const &)
    {
        tokens.seek(0);
        parser.reset();
        parser.addErrorListener(&errors);
        parser.setErrorHandler(std::make_shared<antlr4::DefaultErrorStrategy>());
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL);
        tree = parser.root();
    }
    if (!errors.first.isEmpty())
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: its syntax is not understood at %1").arg(errors.first);
        return result;
    }

    PgBuilder builder(tokens, parser, options);
    QString laidOut = Printer(options.lineWidth, options.indentWidth).print(builder.build(tree));
    if (source.endsWith('\n'))
        laidOut += '\n';

    // Only white space and the case of keywords and names may have changed
    const Lexed after(laidOut);
    bool same = original.tokens.size() == after.tokens.size() && original.comments == after.comments && !after.continued;
    for (qsizetype i = 0; same && i < original.tokens.size(); ++i)
    {
        const Lexed::Token &was = original.tokens[i], &is = after.tokens[i];
        same = was.type == is.type
               && (was.text == is.text
                   || (builder.caseMayChange(was.index) && was.text.compare(is.text, Qt::CaseInsensitive) == 0));
        // operators of several characters that were written together stay so
        if (same && i > 0 && original.tokens[i - 1].stop + 1 == was.start
                && isOperatorPart(original.tokens[i - 1].text) && isOperatorPart(was.text))
            same = after.tokens[i - 1].stop + 1 == is.start;
    }
    if (!same)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: the result would not have been the same statement.");
        return result;
    }

    if (windowsLineEnds)
        laidOut.replace("\n", "\r\n");
    result.ok = true;
    result.text = laidOut;
    return result;
}
