// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

/* Parses the statement on standard input with the "OracleDML" parser and
 * prints its token tree: one token per line, indented by depth, as
 * TYPE 'text', followed by what the parser resolved for it:
 *   table=NAME alias=NAME   for a table reference
 *   alias=NAME              for a subquery
 *   NAME=>what it stands for, and the tables used, for a query scope
 * The last line says whether the tree gives back the statement text.
 * Used by the parser regression tests, see tests/CMakeLists.txt.
 */
#include "binaryio.h"
#include "parsing/tsqlparse.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QStringList>

#include <iostream>

using namespace SQLParser;

static void dump(Token const *token, int depth)
{
    std::cout << std::string(depth * 2, ' ') << token->getTokenTypeString() << " '" << token->toString().toStdString() << "'";
    if (TokenTable const *table = dynamic_cast<TokenTable const*>(token))
    {
        std::cout << " table=" << table->tableName().toStdString();
        if (table->nodeAlias())
            std::cout << " alias=" << table->nodeAlias()->toString().toStdString();
    }
    if (TokenSubquery const *query = dynamic_cast<TokenSubquery const*>(token))
    {
        if (query->nodeAlias())
            std::cout << " alias=" << query->nodeAlias()->toString().toStdString();
        for (auto i = query->aliasTranslation().begin(); i != query->aliasTranslation().end(); ++i)
            std::cout << " " << i.key().toStdString() << "=>" << i.value()->toStringRecursive(false).toStdString();
        QStringList tables = query->nodeTables().keys();
        if (!tables.isEmpty())
            std::cout << " tables=" << tables.join(',').toStdString();
    }
    std::cout << "\n";
    for (Token const *child : token->getChildren())
        dump(child, depth + 1);
}

int main(int argc, char **argv)
{
    useBinaryStandardStreams();
    QCoreApplication application(argc, argv);
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    const QString sql = QString::fromUtf8(input.readAll());
    try
    {
        std::unique_ptr<Statement> statement = SQLParser::parseStatement("OracleDML", sql);
        dump(statement->root(), 0);
        // What the Outline panel lists: the declared names with their kind
        QStringList declarations;
        const QMultiMap<QString, const Token*> declared = statement->declarations();
        for (auto i = declared.begin(); i != declared.end(); ++i)
            if (i.value()->getTokenUsageType() == Token::Declaration)
                declarations.append(i.key() + '(' + i.value()->getTokenTypeString() + ')');
        if (!declarations.isEmpty())
            std::cout << "declarations: " << declarations.join(',').toStdString() << "\n";
        std::cout << "query or DML: " << (statement->isQueryOrDML() ? "yes" : "no") << "\n";
        std::cout << "gives back the text: " << (statement->root()->toStringRecursive() == sql ? "yes" : "NO") << "\n";
    }
    catch (ParseException const &e)
    {
        std::cerr << e.what() << '\n';
        std::cout << "does not parse\n";
    }
    return 0;
}
