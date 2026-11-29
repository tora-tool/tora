// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

/* Parses the statement on standard input and prints the graph the QueryModel
 * panel would draw for it: one line per table (NODE), subquery (SUBGRAPH) and
 * join (EDGE). Used by the regression tests, see tests/CMakeLists.txt.
 */
#include "binaryio.h"
#include "docklets/toastwalk.h"
#include "dotgraph.h"
#include "parsing/tsqlparse.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>

#include <iostream>
#include <sstream>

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
        std::unique_ptr<SQLParser::Statement> statement = SQLParser::parseStatement("OracleDML", sql);
        // toASTWalk also traces to standard output; keep only what the graph received
        std::ostringstream graph, trace;
        DotGraph target;
        target.out = &graph;
        std::streambuf *console = std::cout.rdbuf(trace.rdbuf());
        toASTWalk(statement.get(), &target);
        std::cout.rdbuf(console);
        std::cout << graph.str();
    }
    catch (SQLParser::ParseException const &)
    {
        std::cout << "does not parse\n";
    }
    return 0;
}
