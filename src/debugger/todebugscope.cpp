// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The grammar's headers first: Qt's emit macro would break the lexer's
#include "PlSqlLexer.h"
#include "PlSqlParser.h"

#include "debugger/todebugscope.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include <functional>

namespace
{
class Errors : public antlr4::BaseErrorListener
{
public:
    void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t, size_t, const std::string &, std::exception_ptr) override
    {
        ++count;
    }
    unsigned count = 0;
};

using Tree = antlr4::tree::ParseTree;
using Rule = antlr4::ParserRuleContext;

class Walk
{
public:
    Walk(antlr4::CommonTokenStream &tokens, int line)
        : m_tokens(tokens)
        , m_line(line)
    {
    }

    void visit(Tree *node, bool packageLevel);

    toDebugScope scope;

private:
    QString text(Rule *rule) const
    {
        if (!rule)
            return QString();
        // with the white space and comments between, as written; then on one line
        QString written = QString::fromStdString(m_tokens.getText(rule->getSourceInterval()));
        written.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
        return written.trimmed();
    }

    static int first(Rule *rule)
    {
        return rule && rule->getStart() ? int(rule->getStart()->getLine()) : 0;
    }
    static int last(Rule *rule)
    {
        return rule && rule->getStop() ? int(rule->getStop()->getLine()) : 0;
    }
    bool holds(Rule *rule) const
    {
        return first(rule) <= m_line && m_line <= last(rule);
    }

    void add(QList<toDebugDeclared> &to, toDebugDeclared::Kind kind, Rule *name, Rule *type)
    {
        if (!name)
            return;
        toDebugDeclared declared;
        declared.kind = kind;
        declared.name = toDebugNormalName(text(name));
        declared.type = text(type);
        declared.line = first(name);
        to.append(declared);
    }

    void parameters(const std::vector<PlSqlParser::ParameterContext *> &list)
    {
        for (PlSqlParser::ParameterContext *parameter : list)
            add(scope.locals, toDebugDeclared::Parameter, parameter->parameter_name(), parameter->type_spec());
    }
    void parameters(const std::vector<PlSqlParser::Type_elements_parameterContext *> &list)
    {
        for (PlSqlParser::Type_elements_parameterContext *parameter : list)
            add(scope.locals, toDebugDeclared::Parameter, parameter->parameter_name(), parameter->type_spec());
    }

    /** A declaration of a block, a routine or a package */
    void declaration(Tree *node, QList<toDebugDeclared> &to);
    void type(PlSqlParser::Type_declarationContext *declaration);

    /** A routine that holds the line. What an enclosing routine declares is
     * visible in it, but lives in that routine's frame: DBMS_DEBUG reads it
     * there, so the list starts again.
     */
    void routine(Rule *name)
    {
        scope.routine = toDebugNormalName(text(name));
        scope.locals.clear();
    }
    /** Only the types of what does not hold the line */
    void types(Tree *node);

    antlr4::CommonTokenStream &m_tokens;
    int m_line;
};

void Walk::type(PlSqlParser::Type_declarationContext *declaration)
{
    toDebugDeclaredType type;
    type.name = toDebugNormalName(text(declaration->identifier()));
    if (auto *record = declaration->record_type_def())
    {
        type.kind = toDebugDeclaredType::Record;
        for (PlSqlParser::Field_specContext *field : record->field_spec())
            type.fields.append({toDebugNormalName(text(field->column_name())), text(field->type_spec())});
    }
    else if (auto *table = declaration->table_type_def())
    {
        type.kind = table->table_indexed_by_part() ? toDebugDeclaredType::IndexBy : toDebugDeclaredType::NestedTable;
        type.element = text(table->type_spec());
    }
    else if (auto *varray = declaration->varray_type_def())
    {
        type.kind = toDebugDeclaredType::Varray;
        type.element = text(varray->type_spec());
    }
    else if (declaration->ref_cursor_type_def())
        type.kind = toDebugDeclaredType::RefCursor;
    if (!type.name.isEmpty())
        scope.types.insert(type.name, type);
}

void Walk::declaration(Tree *node, QList<toDebugDeclared> &to)
{
    if (auto *variable = dynamic_cast<PlSqlParser::Variable_declarationContext *>(node))
        add(to, variable->CONSTANT() ? toDebugDeclared::Constant : toDebugDeclared::Variable, variable->identifier(), variable->type_spec());
    else if (auto *cursor = dynamic_cast<PlSqlParser::Cursor_declarationContext *>(node))
        add(to, toDebugDeclared::Cursor, cursor->identifier(), cursor->type_spec());
}

void Walk::types(Tree *node)
{
    auto *rule = dynamic_cast<Rule *>(node);
    if (!rule)
        return;
    if (auto *declaration = dynamic_cast<PlSqlParser::Type_declarationContext *>(rule))
    {
        type(declaration);
        return;
    }
    for (Tree *child : rule->children)
        types(child);
}

void Walk::visit(Tree *node, bool packageLevel)
{
    auto *rule = dynamic_cast<Rule *>(node);
    if (!rule)
        return;

    if (auto *declaration = dynamic_cast<PlSqlParser::Type_declarationContext *>(rule))
    {
        type(declaration);
        return;
    }
    // Reached only in a scope that holds the line, or at the level of a package
    if (dynamic_cast<PlSqlParser::Variable_declarationContext *>(rule) || dynamic_cast<PlSqlParser::Cursor_declarationContext *>(rule))
    {
        declaration(rule, packageLevel ? scope.globals : scope.locals);
        return;
    }

    const bool scopeRule = dynamic_cast<PlSqlParser::Create_procedure_bodyContext *>(rule) || dynamic_cast<PlSqlParser::Create_function_bodyContext *>(rule) ||
                           dynamic_cast<PlSqlParser::Procedure_bodyContext *>(rule) || dynamic_cast<PlSqlParser::Function_bodyContext *>(rule) ||
                           dynamic_cast<PlSqlParser::Proc_decl_in_typeContext *>(rule) || dynamic_cast<PlSqlParser::Func_decl_in_typeContext *>(rule) ||
                           dynamic_cast<PlSqlParser::Constructor_declarationContext *>(rule) || dynamic_cast<PlSqlParser::Anonymous_blockContext *>(rule) ||
                           dynamic_cast<PlSqlParser::BlockContext *>(rule) || dynamic_cast<PlSqlParser::Trigger_blockContext *>(rule) ||
                           dynamic_cast<PlSqlParser::Tps_blockContext *>(rule) || dynamic_cast<PlSqlParser::Loop_statementContext *>(rule);
    if (scopeRule && !holds(rule))
    {
        // What it declares is not visible at the line; its types are still wanted
        types(rule);
        return;
    }

    if (auto *create = dynamic_cast<PlSqlParser::Create_procedure_bodyContext *>(rule))
    {
        routine(create->procedure_name());
        parameters(create->parameter());
    }
    else if (auto *create = dynamic_cast<PlSqlParser::Create_function_bodyContext *>(rule))
    {
        routine(create->function_name());
        parameters(create->parameter());
    }
    else if (auto *body = dynamic_cast<PlSqlParser::Procedure_bodyContext *>(rule))
    {
        routine(body->identifier());
        parameters(body->parameter());
    }
    else if (auto *body = dynamic_cast<PlSqlParser::Function_bodyContext *>(rule))
    {
        routine(body->identifier());
        parameters(body->parameter());
    }
    else if (auto *member = dynamic_cast<PlSqlParser::Proc_decl_in_typeContext *>(rule))
    {
        routine(member->procedure_name());
        parameters(member->type_elements_parameter());
    }
    else if (auto *member = dynamic_cast<PlSqlParser::Func_decl_in_typeContext *>(rule))
    {
        routine(member->function_name());
        parameters(member->type_elements_parameter());
    }
    else if (auto *member = dynamic_cast<PlSqlParser::Constructor_declarationContext *>(rule))
    {
        routine(member->function_name());
        parameters(member->type_elements_parameter());
    }
    else if (auto *loop = dynamic_cast<PlSqlParser::Loop_statementContext *>(rule))
    {
        if (auto *parameter = loop->cursor_loop_param())
        {
            if (parameter->index_name())
                add(scope.locals, toDebugDeclared::LoopIndex, parameter->index_name(), nullptr);
            else if (parameter->record_name())
                add(scope.locals, toDebugDeclared::LoopRecord, parameter->record_name(), nullptr);
        }
    }

    // What this node holds is at the level of a package if the node is a
    // package (or a compound trigger, whose declarations live as long as the
    // statement), and inside a routine or block if it is one; else as its parent
    const bool package = dynamic_cast<PlSqlParser::Create_package_bodyContext *>(rule) || dynamic_cast<PlSqlParser::Create_packageContext *>(rule) ||
                         dynamic_cast<PlSqlParser::Compound_trigger_blockContext *>(rule);
    const bool inner = package ? true : scopeRule ? false : packageLevel;
    for (Tree *child : rule->children)
        visit(child, inner);
}
}

QString toDebugNormalName(const QString &written)
{
    const QString name = written.trimmed();
    if (name.size() >= 2 && name.startsWith(QLatin1Char('"')) && name.endsWith(QLatin1Char('"')))
        return name.mid(1, name.size() - 2);
    return name.toUpper();
}

toDebugScope toDebugScopeAt(const QString &source, int line)
{
    toDebugScope result;

    // ALL_SOURCE leaves out CREATE OR REPLACE; written on the same line, the
    // numbers of the lines stay those of the source
    QString text = source;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    static const QRegularExpression unit(QStringLiteral("^\\s*(PROCEDURE|FUNCTION|PACKAGE|TRIGGER|TYPE)\\b"), QRegularExpression::CaseInsensitiveOption);
    if (unit.match(text).hasMatch())
        text.prepend(QLatin1String("CREATE OR REPLACE "));
    // A unit of ALL_SOURCE does not end with the slash of SQL*Plus; one statement is wanted
    if (!text.trimmed().endsWith(QLatin1Char(';')))
        text.append(QLatin1Char(';'));

    const QByteArray utf8 = text.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    Errors errors;
    PlSqlLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();
    PlSqlParser parser(&tokens);
    parser.removeErrorListeners();
    parser.addErrorListener(&errors);
    PlSqlParser::Sql_scriptContext *tree = parser.sql_script();
    result.complete = errors.count == 0;

    Walk walk(tokens, line);
    walk.visit(tree, false);
    walk.scope.complete = result.complete;
    return walk.scope;
}

namespace
{
/** The source parsed as one statement, given to use: the tree lives only
 * as long as the call */
template <typename Use>
bool parsed(const QString &source, Use use)
{
    QString text = source;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    static const QRegularExpression unit(QStringLiteral("^\\s*(PROCEDURE|FUNCTION|PACKAGE|TRIGGER|TYPE)\\b"), QRegularExpression::CaseInsensitiveOption);
    if (unit.match(text).hasMatch())
        text.prepend(QLatin1String("CREATE OR REPLACE "));
    if (!text.trimmed().endsWith(QLatin1Char(';')))
        text.append(QLatin1Char(';'));
    const QByteArray utf8 = text.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    Errors errors;
    PlSqlLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();
    PlSqlParser parser(&tokens);
    parser.removeErrorListeners();
    parser.addErrorListener(&errors);
    use(parser.sql_script());
    return errors.count == 0;
}

QString named(antlr4::tree::ParseTree *node)
{
    return node ? toDebugNormalName(QString::fromStdString(node->getText())) : QString();
}

class Calls
{
public:
    QSet<QString> declared;
    QList<QStringList> called;

    void visit(antlr4::tree::ParseTree *node)
    {
        auto *rule = dynamic_cast<Rule *>(node);
        if (!rule)
            return;
        if (auto *d = dynamic_cast<PlSqlParser::Variable_declarationContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Procedure_bodyContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Function_bodyContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Procedure_specContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Function_specContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Cursor_declarationContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Exception_declarationContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Type_declarationContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Subtype_declarationContext *>(rule))
            declared.insert(named(d->identifier()));
        else if (auto *d = dynamic_cast<PlSqlParser::Parameter_nameContext *>(rule))
            declared.insert(named(d));
        else if (auto *d = dynamic_cast<PlSqlParser::Cursor_loop_paramContext *>(rule))
        {
            if (d->index_name())
                declared.insert(named(d->index_name()));
            if (d->record_name())
                declared.insert(named(d->record_name()));
        }
        else if (auto *call = dynamic_cast<PlSqlParser::Call_statementContext *>(rule))
        {
            if (!call->routine_name().empty())
            {
                PlSqlParser::Routine_nameContext *name = call->routine_name(0);
                if (!name->link_name())
                {
                    QStringList parts{named(name->identifier())};
                    for (auto *part : name->id_expression())
                        parts.append(named(part));
                    add(parts);
                }
            }
        }
        else if (auto *element = dynamic_cast<PlSqlParser::General_elementContext *>(rule))
        {
            // The outermost element of a.b.c(...): its parts up to the first called one
            QList<PlSqlParser::General_element_partContext *> parts;
            flatten(element, parts);
            QStringList names;
            bool usable = !parts.isEmpty();
            for (PlSqlParser::General_element_partContext *part : parts)
            {
                if (part->link_name() || part->INTRODUCER())
                {
                    usable = false;
                    break;
                }
                names.append(named(part->id_expression()));
                if (!part->function_argument().empty())
                    break;
            }
            if (usable)
                add(names);
            // the arguments hold calls of their own
            for (PlSqlParser::General_element_partContext *part : parts)
                for (auto *argument : part->function_argument())
                    visit(argument);
            return;
        }
        for (antlr4::tree::ParseTree *child : rule->children)
            visit(child);
    }

private:
    void add(const QStringList &parts)
    {
        if (parts.isEmpty() || parts.contains(QString()) || called.contains(parts))
            return;
        called.append(parts);
    }

    static void flatten(PlSqlParser::General_elementContext *element, QList<PlSqlParser::General_element_partContext *> &parts)
    {
        if (auto *inner = element->general_element())
            flatten(inner, parts);
        for (auto *part : element->general_element_part())
            parts.append(part);
    }
};
}

QList<QStringList> toDebugCalledNames(const QString &block, bool *complete)
{
    Calls calls;
    const bool whole = parsed(block, [&](antlr4::tree::ParseTree *tree) { calls.visit(tree); });
    if (complete)
        *complete = whole;
    QList<QStringList> result;
    for (const QStringList &parts : std::as_const(calls.called))
        if (!calls.declared.contains(parts.first()))
            result.append(parts);
    return result;
}

QList<int> toDebugRoutineHeaders(const QString &bodySource, const QString &routine, bool *complete)
{
    QList<int> lines;
    const QString wanted = toDebugNormalName(routine);
    std::function<void(antlr4::tree::ParseTree *)> find = [&](antlr4::tree::ParseTree *node) {
        auto *rule = dynamic_cast<Rule *>(node);
        if (!rule)
            return;
        if (auto *body = dynamic_cast<PlSqlParser::Create_package_bodyContext *>(rule))
        {
            // Only the package's own level: what a routine nests is not looked at
            for (auto *item : body->package_obj_body())
            {
                antlr4::ParserRuleContext *routineRule = item->procedure_body();
                antlr4::tree::ParseTree *name = item->procedure_body() ? item->procedure_body()->identifier() : nullptr;
                if (!routineRule)
                {
                    routineRule = item->function_body();
                    name = item->function_body() ? item->function_body()->identifier() : nullptr;
                }
                if (routineRule && named(name) == wanted && routineRule->getStart())
                    lines.append(int(routineRule->getStart()->getLine()));
            }
            return;
        }
        for (antlr4::tree::ParseTree *child : rule->children)
            find(child);
    };
    const bool whole = parsed(bodySource, [&](antlr4::tree::ParseTree *tree) { find(tree); });
    if (complete)
        *complete = whole;
    return lines;
}
