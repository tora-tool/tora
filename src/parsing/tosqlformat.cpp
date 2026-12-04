// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Before any Qt header: ANTLR has members named "emit"
#include "PlSqlLexer.h"
#include "PlSqlParser.h"

#include "parsing/tosqlformatcore.h"

/* How this works
 *
 * 1. The text is parsed with the grammar in extlibs/plsql-grammar.
 * 2. The parse tree is turned into a "document": the tokens, with a note
 *    between them of what may stand there. The notes are few:
 *      - a space, or nothing where tokens belong together: "f(", "a.b";
 *      - a line: a space if what it is part of fits on the line, and a
 *        line break otherwise;
 *      - a group: its lines break all together or not at all;
 *      - a fill: its lines break one by one, only where the line is full;
 *      - a nest: line breaks inside it are followed by more indentation.
 *    What a construct looks like is thus said once, by its rule in the
 *    grammar, and holds wherever it appears and however deep.
 * 3. The printer writes the document out, deciding for each group and
 *    fill whether it fits. This is the method of Wadler's "A prettier
 *    printer", which most formatters of other languages use.
 * 4. The result is read again and compared with the input.
 */
namespace
{
using namespace toSqlFormatCore;

bool isComment(const antlr4::Token *token)
{
    const size_t type = token->getType();
    return type == PlSqlLexer::SINGLE_LINE_COMMENT || type == PlSqlLexer::MULTI_LINE_COMMENT || type == PlSqlLexer::REMARK_COMMENT;
}

/** Turns a parse tree of the PL/SQL grammar into a document */
class Builder : public BuilderBase
{
    public:
        Builder(antlr4::CommonTokenStream &tokens, const std::vector<std::string> &ruleNames, const toSqlFormatOptions &options)
            : BuilderBase(tokens, options)
        {
            // The rules whose opening parenthesis follows a name without a
            // space: calls, the arguments of built-in functions, the
            // precision of a type. All others get one: "emp (empno)".
            static const char *const callLike[] = {
                "function", "argument", "element_part", "datatype", "precision", "type_spec", "outer_join", "cursor_loop",
                "open_statement", "constant", "collection_expression", "xml", "json", "cast", "pragma"
            };
            for (size_t i = 0; i < ruleNames.size(); ++i)
                for (const char *part : callLike)
                    if (ruleNames[i].find(part) != std::string::npos)
                        m_callRules.insert(i);
            // The declarations of procedures, functions and methods: their
            // parameter list is the one parenthesis directly in the rule
            static const char *const declarations[] = {
                "create_procedure_body", "create_function_body", "procedure_body", "function_body", "procedure_spec",
                "function_spec", "proc_decl_in_type", "func_decl_in_type", "constructor_declaration", "constructor_spec",
                "type_procedure_spec", "type_function_spec"
            };
            for (size_t i = 0; i < ruleNames.size(); ++i)
                for (const char *name : declarations)
                    if (ruleNames[i] == name)
                        m_declarationRules.insert(i);
            // The rules whose list in parentheses is long by nature and goes
            // on lines of its own in both styles: the partitions of a table
            for (size_t i = 0; i < ruleNames.size(); ++i)
                if (ruleNames[i].find("partitions") != std::string::npos || ruleNames[i].find("subpartition_template") != std::string::npos)
                    m_blockRules.insert(i);
            attachComments();
        }

        DocPtr build(PlSqlParser::Sql_scriptContext *script)
        {
            classify(script);
            return script_(script);
        }

    protected:
        bool commentToken(const antlr4::Token *token) const override
        {
            return isComment(token);
        }
        bool blockComment(const antlr4::Token *token) const override
        {
            return token->getType() == PlSqlLexer::MULTI_LINE_COMMENT;
        }
        int joinedHere(const antlr4::Token *left, const antlr4::Token *right) const override
        {
            const QString l = text(left), r = text(right);
            // %TYPE, %ROWTYPE and their like
            if (r.startsWith('%'))
                return 1;
            // <<label>>
            if ((info(left).rule == PlSqlParser::RuleLabel_declaration && l == "<")
                    || (info(right).rule == PlSqlParser::RuleLabel_declaration && r == ">"))
                return 1;
            // a bind variable :1
            if (l == ":" && right->getType() == PlSqlLexer::UNSIGNED_INTEGER)
                return 1;
            return -1;
        }

    private:
        // Tells keywords from names: a word like NAME or TYPE is a token of
        // its own to the lexer and may still be the name of a column.
        void classify(Node *node)
        {
            if (Terminal *terminal = dynamic_cast<Terminal*>(node))
            {
                static const QSet<size_t> nameRules = {
                    PlSqlParser::RuleRegular_id, PlSqlParser::RuleId_expression,
                    PlSqlParser::RuleNon_reserved_keywords_pre12c, PlSqlParser::RuleNon_reserved_keywords_in_12c,
                    PlSqlParser::RuleNon_reserved_keywords_in_18c,
                    PlSqlParser::RuleTora_extra_names // see extlibs/plsql-grammar/README.md
                };
                const antlr4::Token *token = terminal->getSymbol();
                const size_t index = token->getTokenIndex();
                if (index >= m_info.size())
                    return;
                const Rule *parent = dynamic_cast<Rule*>(terminal->parent);
                m_info[index].rule = parent ? parent->getRuleIndex() : size_t(-1);
                const QString word = text(token);
                bool isWord = !word.isEmpty() && (word[0].isLetter() || word[0] == '_');
                for (const QChar c : word)
                    isWord = isWord && (c.isLetterOrNumber() || c == '_' || c == '$' || c == '#');
                // %TYPE, %ROWTYPE, %FOUND and their like are one token with the percent sign
                if (word.size() > 1 && word[0] == '%' && token->getType() != PlSqlLexer::REGULAR_ID)
                {
                    m_info[index].keyword = true;
                    return;
                }
                m_info[index].keyword = isWord && token->getType() != PlSqlLexer::REGULAR_ID
                                        && !nameRules.contains(m_info[index].rule);
                m_info[index].name = isWord && !m_info[index].keyword;
                return;
            }
            for (Node *child : node->children)
                classify(child);
        }


        // The clauses of a rule, added to the series. False, and nothing
        // added, if the rule is not laid out as clauses. A query gives its
        // clauses to the statement it is in, so that ORDER BY, which the
        // grammar has outside the query, stands in the same river.
        bool seriesOf(Rule *rule, Series &series)
        {
            switch (rule->getRuleIndex())
            {
                case PlSqlParser::RuleFrom_clause:
                case PlSqlParser::RuleWhere_clause:
                case PlSqlParser::RuleHaving_clause:
                case PlSqlParser::RuleOrder_by_clause:
                case PlSqlParser::RuleStart_part:
                case PlSqlParser::RuleUpdate_set_clause:
                case PlSqlParser::RuleInto_clause:
                    series.push_back(clauseOf(items(rule)));
                    return true;

                case PlSqlParser::RuleValues_clause:
                case PlSqlParser::RuleOffset_clause:
                case PlSqlParser::RuleFetch_clause:
                case PlSqlParser::RuleFor_update_clause:
                case PlSqlParser::RuleError_logging_clause:
                case PlSqlParser::RuleModel_clause:
                    // In the river these have their keywords in it. Otherwise
                    // they go on behind them: "VALUES (" and the list below.
                    if (toad())
                        series.push_back(clauseOf(items(rule), 0, items(rule).size(), 2));
                    else
                        series.push_back(wholeClause(sequence(items(rule))));
                    return true;

                case PlSqlParser::RuleStatic_returning_clause:
                {
                    // RETURNING a, b INTO x, y
                    const Items all = items(rule);
                    size_t into = 0;
                    while (into < all.size() && all[into].rule() != PlSqlParser::RuleInto_clause)
                        ++into;
                    if (toad() || into >= all.size())
                    {
                        series.push_back(clauseOf(all));
                        return true;
                    }
                    series.push_back(wholeClause(group(concat({ clause(all, 0, into), leaf(Doc::Line), all[into].doc }))));
                    return true;
                }

                case PlSqlParser::RuleGroup_by_clause:
                case PlSqlParser::RuleHierarchical_query_clause:
                {
                    // Two clauses in one rule: GROUP BY with HAVING, CONNECT BY with START WITH
                    Items run;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        const bool inner = childRule && (childRule->getRuleIndex() == PlSqlParser::RuleHaving_clause
                                                         || childRule->getRuleIndex() == PlSqlParser::RuleStart_part);
                        if (!inner)
                        {
                            Item part = item(child);
                            if (part.doc)
                                run.push_back(std::move(part));
                            continue;
                        }
                        if (!run.empty())
                            series.push_back(clauseOf(run));
                        run.clear();
                        seriesOf(childRule, series);
                    }
                    if (!run.empty())
                        series.push_back(clauseOf(run));
                    return true;
                }

                case PlSqlParser::RuleQuery_block:
                {
                    // SELECT and what is selected are the first clause
                    Items first;
                    size_t i = 0;
                    for (; i < rule->children.size(); ++i)
                    {
                        Item part = item(rule->children[i]);
                        const bool list = part.rule() == PlSqlParser::RuleSelected_list;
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

                case PlSqlParser::RuleSubquery_basic_elements:
                case PlSqlParser::RuleSelect_only_statement:
                {
                    Rule *child = onlyChild(rule);
                    return child && seriesOf(child, series);
                }

                case PlSqlParser::RuleSubquery:
                case PlSqlParser::RuleSubquery_no_with:
                {
                    if (Rule *child = onlyChild(rule))
                        return seriesOf(child, series);
                    // WITH, and the parts of UNION and its like: each starts a line
                    bool hard = false;
                    for (Node *child : rule->children)
                    {
                        const Item part = item(child);
                        if (!part.doc)
                            continue;
                        series.push_back(wholeClause(part.doc, hard || part.rule() == PlSqlParser::RuleSubquery_operation_part));
                        hard = part.rule() == PlSqlParser::RuleWith_clause;
                    }
                    return true;
                }

                case PlSqlParser::RuleSelect_statement:
                    for (Node *child : rule->children)
                        addClauses(child, series);
                    return true;

                case PlSqlParser::RuleUpdate_statement:
                case PlSqlParser::RuleDelete_statement:
                {
                    // UPDATE t, DELETE FROM t: the first clause; the others are rules of their own
                    static const QSet<size_t> clauseRules = {
                        PlSqlParser::RuleUpdate_set_clause, PlSqlParser::RuleWhere_clause,
                        PlSqlParser::RuleStatic_returning_clause, PlSqlParser::RuleError_logging_clause
                    };
                    Items first;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && clauseRules.contains(childRule->getRuleIndex()))
                        {
                            if (!first.empty())
                                series.push_back(clauseOf(first));
                            first.clear();
                            addClauses(child, series);
                            continue;
                        }
                        Item part = item(child);
                        if (part.doc)
                            first.push_back(std::move(part));
                    }
                    if (!first.empty())
                        series.push_back(clauseOf(first));
                    return true;
                }

                case PlSqlParser::RuleInsert_statement:
                {
                    // INSERT INTO t (a, b) / VALUES (...) or a query
                    Rule *single = rule->children.size() == 2 ? dynamic_cast<Rule*>(rule->children[1]) : nullptr;
                    Rule *into = single && single->getRuleIndex() == PlSqlParser::RuleSingle_table_insert && !single->children.empty()
                                 ? dynamic_cast<Rule*>(single->children[0]) : nullptr;
                    if (!into || into->getRuleIndex() != PlSqlParser::RuleInsert_into_clause)
                        return false;
                    const Item insert = item(rule->children[0]);
                    Clause first = clauseOf(items(into), 0, items(into).size(), 1);
                    if (!first.head)
                        return false;
                    first.head = concat({ insert.doc, text(" "), first.head });
                    first.headWidth += int(text(insert.first).size()) + 1;
                    series.push_back(first);
                    for (size_t i = 1; i < single->children.size(); ++i)
                    {
                        // In the river the clauses of a query that is inserted
                        // stand in that of INSERT INTO; otherwise the query is one part.
                        Rule *query = dynamic_cast<Rule*>(single->children[i]);
                        if (!toad() && query && query->getRuleIndex() == PlSqlParser::RuleSelect_statement)
                            series.push_back(wholeClause(item(query).doc));
                        else
                            addClauses(single->children[i], series);
                    }
                    return true;
                }

                case PlSqlParser::RuleMerge_statement:
                {
                    // MERGE INTO a / USING b / ON (...) / WHEN ...
                    const Items all = items(rule);
                    size_t begin = 0;
                    for (size_t i = 0; i <= all.size(); ++i)
                    {
                        const bool branch = i < all.size() && !all[i].isTerminal()
                                            && (all[i].rule() == PlSqlParser::RuleMerge_update_clause
                                                || all[i].rule() == PlSqlParser::RuleMerge_insert_clause
                                                || all[i].rule() == PlSqlParser::RuleError_logging_clause
                                                || all[i].rule() == PlSqlParser::RuleStatic_returning_clause);
                        const bool starts = i < all.size() && all[i].isTerminal() && i > begin
                                            && (isKeyword(all[i].first, "USING") || isKeyword(all[i].first, "ON"));
                        if (i < all.size() && !branch && !starts)
                            continue;
                        if (i > begin)
                            series.push_back(clauseOf(all, begin, i));
                        if (branch)
                        {
                            series.push_back(wholeClause(all[i].doc));
                            begin = i + 1;
                        }
                        else
                            begin = i;
                    }
                    return true;
                }

                default:
                    return false;
            }
        }

        // The clauses of a part of a statement; if it is not laid out as clauses it is one as a whole
        void addClauses(Node *node, Series &series)
        {
            Rule *childRule = dynamic_cast<Rule*>(node);
            if (childRule && (!childRule->getStart() || !childRule->getStop() || childRule->children.empty()
                              || childRule->getStop()->getTokenIndex() < childRule->getStart()->getTokenIndex()))
                return; // matched nothing
            if (childRule && seriesOf(childRule, series))
                return;
            const Item part = item(node);
            if (part.doc)
                series.push_back(wholeClause(part.doc));
        }

        // A line break before a part. An empty line that stood before the part stays.
        void hardLine(std::vector<DocPtr> &parts, const Item &next) const
        {
            parts.push_back(leaf(Doc::HardLine));
            if (info(next.first).blankBefore)
                parts.push_back(leaf(Doc::BlankLine));
        }

        // Statements or declarations: each on a line of its own
        DocPtr statements(Rule *rule)
        {
            const Items all = items(rule);
            std::vector<DocPtr> parts;
            for (size_t i = 0; i < all.size(); ++i)
            {
                if (i > 0 && !all[i].is(";"))
                    hardLine(parts, all[i]);
                parts.push_back(all[i].doc);
            }
            return concat(std::move(parts));
        }

        // A block and what is built like one: a procedure, a package, an
        // object type body and its methods.
        //   PROCEDURE p (a NUMBER) IS      the header, up to IS or AS
        //       n NUMBER;                  what is declared, indented
        //   BEGIN
        //       ...                        the statements, indented
        //   EXCEPTION
        //       WHEN ...                   the handlers, indented
        //   END p;
        DocPtr sectioned(Rule *rule)
        {
            const Items all = items(rule);
            std::vector<DocPtr> parts, inside;
            Items header;
            enum { Header, Inside, Tail } mode = Header;
            const auto flush = [&]
            {
                if (!header.empty())
                    parts.push_back(sequence(header));
                header.clear();
                if (!inside.empty())
                    parts.push_back(nest(concat(std::move(inside))));
                inside.clear();
            };
            const auto ownLine = [&](const Item &part)
            {
                flush();
                if (!parts.empty())
                    hardLine(parts, part);
                parts.push_back(part.doc);
            };
            for (const Item &part : all)
            {
                const bool keyword = part.isTerminal() && info(part.first).keyword;
                if (part.is(";"))
                {
                    flush();
                    parts.push_back(part.doc);
                }
                else if (keyword && mode == Header && (isKeyword(part.first, "IS") || isKeyword(part.first, "AS"))
                         && !(header.size() > 0 && header.back().isTerminal() && isKeyword(header.back().first, "SELF")))
                {   // not the AS of a constructor's RETURN SELF AS RESULT
                    header.push_back(part);
                    flush();
                    mode = Inside;
                }
                else if (keyword && (isKeyword(part.first, "DECLARE") || isKeyword(part.first, "BEGIN") || isKeyword(part.first, "EXCEPTION")))
                {
                    ownLine(part);
                    mode = Inside;
                }
                else if (keyword && isKeyword(part.first, "END"))
                {
                    ownLine(part);
                    mode = Tail;
                }
                else if (part.rule() == PlSqlParser::RuleBody || part.rule() == PlSqlParser::RuleTiming_point_section)
                    ownLine(part); // BEGIN ... END of a procedure: not indented below its header
                else if (mode == Header)
                    header.push_back(part);
                else if (mode == Inside)
                {
                    hardLine(inside, part);
                    inside.push_back(part.doc);
                }
                else
                {
                    parts.push_back(text(" "));
                    parts.push_back(part.doc);
                }
            }
            flush();
            return concat(std::move(parts));
        }

        // A statement with statements inside: IF, a loop, CASE, and their branches.
        //   IF a THEN            the header
        //       ...              the statements, indented
        //   ELSIF b THEN         a branch, built the same way
        //       ...
        //   END IF;
        // The branches of CASE are indented below it.
        DocPtr headed(Rule *rule)
        {
            static const QSet<size_t> branches = {
                PlSqlParser::RuleElsif_part, PlSqlParser::RuleElse_part, PlSqlParser::RuleSimple_case_when_part_statement,
                PlSqlParser::RuleSearched_case_when_part_statement, PlSqlParser::RuleCase_else_part_statement
            };
            const bool isCase = rule->getRuleIndex() == PlSqlParser::RuleSimple_case_statement
                                || rule->getRuleIndex() == PlSqlParser::RuleSearched_case_statement;
            const Items all = items(rule);
            std::vector<DocPtr> parts;
            Items header;
            bool tail = false;
            const auto flush = [&]
            {
                if (!header.empty())
                    parts.push_back(sequence(header));
                header.clear();
            };
            for (const Item &part : all)
            {
                if (part.rule() == PlSqlParser::RuleSeq_of_statements)
                {
                    flush();
                    std::vector<DocPtr> body;
                    hardLine(body, part);
                    body.push_back(part.doc);
                    parts.push_back(nest(concat(std::move(body))));
                }
                else if (branches.contains(part.rule()))
                {
                    flush();
                    std::vector<DocPtr> branch;
                    hardLine(branch, part);
                    branch.push_back(part.doc);
                    parts.push_back(isCase ? nest(concat(std::move(branch))) : concat(std::move(branch)));
                }
                else if (part.isTerminal() && isKeyword(part.first, "END"))
                {
                    flush();
                    parts.push_back(leaf(Doc::HardLine));
                    parts.push_back(part.doc);
                    tail = true;
                }
                else if (tail)
                {
                    parts.push_back(text(" "));
                    parts.push_back(part.doc);
                }
                else
                    header.push_back(part);
            }
            flush();
            return concat(std::move(parts));
        }

        // Conditions joined by AND and OR: on one line, or a line for each
        void logicalOperands(Rule *rule, std::vector<DocPtr> &parts)
        {
            if (rule->getRuleIndex() == PlSqlParser::RuleLogical_expression && rule->children.size() == 3)
            {
                Rule *left = dynamic_cast<Rule*>(rule->children[0]);
                Terminal *op = dynamic_cast<Terminal*>(rule->children[1]);
                Rule *right = dynamic_cast<Rule*>(rule->children[2]);
                if (left && op && right)
                {
                    // "a AND b OR c": the AND is a part of the OR, not one more of its operands
                    Terminal *leftOp = left->getRuleIndex() == PlSqlParser::RuleLogical_expression && left->children.size() == 3
                                       ? dynamic_cast<Terminal*>(left->children[1]) : nullptr;
                    if (leftOp && leftOp->getSymbol()->getType() != op->getSymbol()->getType())
                        parts.push_back(toad() ? align(this->rule(left)) : this->rule(left));
                    else
                        logicalOperands(left, parts);
                    parts.push_back(leaf(Doc::Line));
                    // the right side of AND is never a chain of its own: the grammar nests to the left
                    parts.push_back(concat({ terminal(op), text(" "), this->rule(right) }));
                    return;
                }
            }
            parts.push_back(this->rule(rule));
        }

        DocPtr rule(Rule *rule) override
        {
            switch (rule->getRuleIndex())
            {
                case PlSqlParser::RuleTerminator:
                {
                    // ";" and a "/" on the next line
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleSeq_of_statements:
                case PlSqlParser::RuleSeq_of_declare_specs:
                    return statements(rule);

                case PlSqlParser::RuleAnonymous_block:
                case PlSqlParser::RuleBlock:
                case PlSqlParser::RuleBody:
                case PlSqlParser::RuleTrigger_block:
                case PlSqlParser::RuleTps_block:
                case PlSqlParser::RuleCompound_trigger_block:
                case PlSqlParser::RuleCreate_procedure_body:
                case PlSqlParser::RuleCreate_function_body:
                case PlSqlParser::RuleProcedure_body:
                case PlSqlParser::RuleFunction_body:
                case PlSqlParser::RuleCreate_package:
                case PlSqlParser::RuleCreate_package_body:
                case PlSqlParser::RuleType_body:
                case PlSqlParser::RuleProc_decl_in_type:
                case PlSqlParser::RuleFunc_decl_in_type:
                case PlSqlParser::RuleConstructor_declaration:
                    return sectioned(rule);

                case PlSqlParser::RuleIf_statement:
                case PlSqlParser::RuleElsif_part:
                case PlSqlParser::RuleElse_part:
                case PlSqlParser::RuleLoop_statement:
                case PlSqlParser::RuleSimple_case_statement:
                case PlSqlParser::RuleSearched_case_statement:
                case PlSqlParser::RuleSimple_case_when_part_statement:
                case PlSqlParser::RuleSearched_case_when_part_statement:
                case PlSqlParser::RuleCase_else_part_statement:
                case PlSqlParser::RuleException_handler:
                    return headed(rule);

                case PlSqlParser::RuleCursor_declaration:
                case PlSqlParser::RuleForall_statement:
                case PlSqlParser::RuleCreate_view:
                case PlSqlParser::RuleCreate_trigger:
                {
                    // A header and a statement: CURSOR c IS / SELECT ..., on
                    // one line if they fit. The body of a trigger always
                    // starts a line.
                    static const QSet<size_t> statementRules = {
                        PlSqlParser::RuleSelect_statement, PlSqlParser::RuleSelect_only_statement,
                        PlSqlParser::RuleData_manipulation_language_statements, PlSqlParser::RuleExecute_immediate,
                        PlSqlParser::RuleTrigger_body
                    };
                    const Items all = items(rule);
                    size_t at = 0;
                    while (at < all.size() && !statementRules.contains(all[at].rule()))
                        ++at;
                    if (at == 0 || at >= all.size())
                        break;
                    DocPtr tail = at + 1 < all.size() ? sequence(all, at + 1, all.size()) : nullptr;
                    const bool glued = at + 1 < all.size() && joined(all[at].last, all[at + 1].first);
                    if (all[at].rule() == PlSqlParser::RuleTrigger_body)
                        return concat({ sequence(all, 0, at), leaf(Doc::HardLine), all[at].doc, tail && !glued ? text(" ") : nullptr, tail });
                    return group(concat({ sequence(all, 0, at), nest(concat({ leaf(Doc::Line), all[at].doc })),
                                          tail && !glued ? leaf(Doc::Line) : nullptr, tail }));
                }

                case PlSqlParser::RuleCreate_table:
                {
                    // CREATE TABLE t (            Toad: the parenthesis on a line of its own
                    //     a NUMBER,
                    //     b DATE
                    // )
                    // TABLESPACE users
                    const Items all = items(rule);
                    size_t table = 0;
                    while (table < all.size() && all[table].rule() != PlSqlParser::RuleRelational_table)
                        ++table;
                    if (table == 0 || table >= all.size() || !all[table].first || text(all[table].first) != "(")
                        break;
                    std::vector<DocPtr> parts { sequence(all, 0, table), toad() ? leaf(Doc::HardLine) : text(" "), all[table].doc };
                    for (size_t i = table + 1; i < all.size(); ++i)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleRelational_table_properties:
                case PlSqlParser::RulePhysical_properties:
                {
                    // TABLESPACE ..., PARTITION BY ... and their like: a line each
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleRelational_table:
                {
                    // The columns and constraints: always a line each
                    const Items all = items(rule);
                    size_t close = 0;
                    for (int depth = 0; close < all.size(); ++close)
                    {
                        if (all[close].is("("))
                            ++depth;
                        else if (all[close].is(")") && --depth == 0)
                            break;
                    }
                    if (all.empty() || !all[0].is("(") || close >= all.size())
                        break;
                    std::vector<DocPtr> inside;
                    size_t begin = 1;
                    for (size_t i = 1; i <= close; ++i)
                    {
                        if (i < close && !all[i].is(","))
                            continue;
                        inside.push_back(leaf(Doc::HardLine));
                        inside.push_back(sequence(all, begin, i));
                        if (i < close)
                            inside.push_back(all[i].doc);
                        begin = i + 1;
                    }
                    std::vector<DocPtr> parts { all[0].doc, nest(concat(std::move(inside))), leaf(Doc::HardLine), all[close].doc };
                    for (size_t i = close + 1; i < all.size(); ++i)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleLogical_expression:
                    if (rule->children.size() == 3)
                    {
                        std::vector<DocPtr> parts;
                        logicalOperands(rule, parts);
                        if (toad())
                        {
                            // Toad:  WHERE     a = 1
                            //              AND b = 2
                            Terminal *op = dynamic_cast<Terminal*>(rule->children[1]);
                            if (op)
                                parts.insert(parts.begin(), ifBreak(QString(text(op->getSymbol()).size() + 1, ' ')));
                            return group(align(concat(std::move(parts))));
                        }
                        return group(concat(std::move(parts)));
                    }
                    break;

                case PlSqlParser::RuleSubquery_operation_part:
                {
                    // UNION ALL on a line of its own
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(all[i].isTerminal() ? text(" ") : leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleTable_ref:
                {
                    // A table and its joins. Two joins or more get a line each.
                    const Items all = items(rule);
                    int joins = 0;
                    for (const Item &part : all)
                        joins += part.rule() == PlSqlParser::RuleJoin_clause;
                    return lines(all, joins > 1 ? QSet<size_t> { PlSqlParser::RuleJoin_clause } : QSet<size_t>());
                }

                case PlSqlParser::RuleMulti_table_insert:
                    // ALL / INTO a ... / INTO b ... / SELECT ...
                    return lines(items(rule));

                case PlSqlParser::RuleUpdate_statement:
                case PlSqlParser::RuleDelete_statement:
                case PlSqlParser::RuleInsert_statement:
                case PlSqlParser::RuleMerge_statement:
                {
                    Series series;
                    if (seriesOf(rule, series))
                        return finalize(series, true);
                    break;
                }

                case PlSqlParser::RuleWith_clause:
                case PlSqlParser::RuleQuery_partition_clause:
                {
                    const Items all = items(rule);
                    return clause(all, 0, all.size());
                }

                case PlSqlParser::RuleMerge_update_clause:
                case PlSqlParser::RuleMerge_insert_clause:
                {
                    // WHEN MATCHED THEN UPDATE SET a = 1, b = 2
                    //     WHERE ...
                    static const QSet<size_t> inner = { PlSqlParser::RuleWhere_clause, PlSqlParser::RuleMerge_update_delete_part };
                    const Items all = items(rule);
                    size_t first = 0;
                    while (first < all.size() && !inner.contains(all[first].rule()))
                        ++first;
                    size_t body = 0;
                    while (body < first && all[body].isTerminal() && info(all[body].first).keyword)
                        ++body;
                    std::vector<DocPtr> head;
                    for (size_t i = 0; i < body; ++i)
                    {
                        if (i > 0)
                            head.push_back(text(" "));
                        head.push_back(all[i].doc);
                    }
                    std::vector<DocPtr> parts;
                    parts.push_back(body < first
                                    ? group(concat({ concat(std::move(head)), nest(concat({ leaf(Doc::Line), sequence(all, body, first) })) }))
                                    : concat(std::move(head)));
                    for (size_t i = first; i < all.size(); ++i)
                        parts.push_back(nest(concat({ leaf(Doc::Line), all[i].doc })));
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleOver_clause:
                {
                    // OVER (PARTITION BY ... / ORDER BY ... / ROWS ...)
                    const Items all = items(rule);
                    std::vector<DocPtr> head, inner;
                    DocPtr close;
                    for (const Item &part : all)
                    {
                        if (part.is(")"))
                            close = part.doc;
                        else if (part.is("("))
                            head.push_back(concat({ text(" "), part.doc }));
                        else if (head.size() < 2)
                            head.push_back(part.doc); // OVER
                        else
                        {
                            inner.push_back(leaf(inner.empty() ? Doc::SoftLine : Doc::Line));
                            inner.push_back(part.doc);
                        }
                    }
                    if (!close || head.size() != 2)
                        break;
                    if (toad())
                    {
                        if (!inner.empty())
                            inner.erase(inner.begin());
                        return group(concat({ concat(std::move(head)), align(concat(std::move(inner))), close }));
                    }
                    return group(concat({ concat(std::move(head)), nest(concat(std::move(inner))), leaf(Doc::SoftLine), close }));
                }

                case PlSqlParser::RuleSearched_case_expression:
                case PlSqlParser::RuleSimple_case_expression:
                {
                    // CASE ... END on one line, or WHEN and ELSE on a line each
                    const Items all = items(rule);
                    std::vector<DocPtr> head, body, tail;
                    for (const Item &part : all)
                    {
                        if (part.isTerminal() && isKeyword(part.first, "END"))
                            tail.push_back(part.doc);
                        else if (!tail.empty())
                        {
                            tail.push_back(text(" "));
                            tail.push_back(part.doc);
                        }
                        else if (part.isTerminal() || part.rule() == PlSqlParser::RuleExpression)
                        {
                            if (!head.empty())
                                head.push_back(text(" "));
                            head.push_back(part.doc);
                        }
                        else
                        {
                            body.push_back(leaf(Doc::Line));
                            body.push_back(part.doc);
                        }
                    }
                    DocPtr all_ = concat({ concat(std::move(head)), nest(concat(std::move(body))), leaf(Doc::Line), concat(std::move(tail)) });
                    return group(toad() ? align(all_) : all_);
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
        DocPtr script_(PlSqlParser::Sql_scriptContext *script)
        {
            std::vector<DocPtr> parts;
            const antlr4::Token *last = nullptr;
            for (Node *child : script->children)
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
                if (last && !(text(part.first) == ";"))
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

};


/** The tokens of a text, for the comparison of the text before and after */
struct Lexed
{
    struct Token
    {
        size_t type;
        QString text;
        size_t index; // in the stream
        size_t start, stop; // in the text
    };
    QList<Token> tokens;
    QStringList comments;

    explicit Lexed(const QString &sql)
    {
        const QByteArray utf8 = sql.toUtf8();
        antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
        PlSqlLexer lexer(&input);
        lexer.removeErrorListeners();
        antlr4::CommonTokenStream stream(&lexer);
        stream.fill();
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
        }
    }
};

}

toSqlFormatResult toSqlFormat(const QString &sql, const toSqlFormatOptions &options)
{
    if (options.dialect == toSqlFormatOptions::MySql)
        return toSqlFormatMySql(sql, options);
    if (options.dialect == toSqlFormatOptions::Postgres)
        return toSqlFormatPostgres(sql, options);

    toSqlFormatResult result;
    result.text = sql;

    const bool windowsLineEnds = sql.contains("\r\n");
    QString source = sql;
    if (windowsLineEnds)
        source.replace("\r\n", "\n");

    const QByteArray utf8 = source.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    ErrorListener errors;
    PlSqlLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();

    PlSqlParser parser(&tokens);
    parser.removeErrorListeners();
    // As in the statement parser: the fast prediction first, the full one if that fails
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
    if (!errors.first.isEmpty())
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: its syntax is not understood at %1").arg(errors.first);
        return result;
    }

    Builder builder(tokens, parser.getRuleNames(), options);
    QString laidOut = Printer(options.lineWidth, options.indentWidth).print(builder.build(tree));
    if (source.endsWith('\n'))
        laidOut += '\n';

    // Only white space and the case of keywords and names may have changed
    const Lexed before(source), after(laidOut);
    bool same = before.tokens.size() == after.tokens.size() && before.comments == after.comments;
    for (qsizetype i = 0; same && i < before.tokens.size(); ++i)
    {
        const Lexed::Token &was = before.tokens[i], &is = after.tokens[i];
        same = was.type == is.type
               && (was.text == is.text
                   || (builder.caseMayChange(was.index) && was.text.compare(is.text, Qt::CaseInsensitive) == 0));
        // The grammar reads some operators as several tokens, "<<" for
        // one. A space between them would make them something else.
        if (same && i > 0 && before.tokens[i - 1].stop + 1 == was.start
                && isOperatorPart(before.tokens[i - 1].text) && isOperatorPart(was.text))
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
