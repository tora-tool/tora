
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


// Reads Graphviz output in the xdot format from standard input and prints the
// graph that libermodel builds from it: what the QueryModel panel would draw.
//
// When the first line is "@renderop", "@reals" or "@color", every following
// line is instead given to the parser of drawing operations, of number lists
// or of colors, and the result printed. After "@quoted" every line is
// printed as the quoted string that is written for it into a graph for the
// layout program, with what reading that string gives back.
#include "binaryio.h"
#include "dotgrammar.h"
#include "dotgraph.h"
#include "DotGraphParsingHelper.h"
#include "graphedge.h"
#include "graphnode.h"
#include "graphsubgraph.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>

#include <iostream>

extern DotGraphParsingHelper* phelper;

namespace
{

QString escaped(QString text)
{
    return text.replace('\\', "\\\\").replace('\n', "\\n").replace('\r', "\\r");
}

// Only the operations that carry text have one; see parse_renderop
bool hasText(const QString &op)
{
    return op == "T" || op == "C" || op == "c" || op == "S" || op == "F";
}

void printOps(const char *title, const DotRenderOpVec &ops)
{
    for (const DotRenderOp &op : ops)
    {
        std::cout << "    " << title << " " << op.renderop.toStdString();
        for (int i : op.integers)
            std::cout << " " << i;
        if (hasText(op.renderop))
            std::cout << " '" << escaped(op.str).toStdString() << "'";
        std::cout << "\n";
    }
}

void printElement(const GraphElement &element)
{
    std::cout << " z=" << element.z() << "\n";
    const QMap<QString, QString> &attributes = element.attributes();
    for (auto it = attributes.begin(); it != attributes.end(); ++it)
        std::cout << "    " << it.key().toStdString() << " = '" << escaped(it.value()).toStdString() << "'\n";
    printOps("op", element.renderOperations());
}

int dumpGraph(const QByteArray &text)
{
    // as DotGraph does with what the layout program wrote
    QByteArray xdot = text;
    xdot.replace("\\\n", "");

    DotGraph graph;
    phelper = new DotGraphParsingHelper;
    phelper->graph = &graph;
    phelper->z = 1;
    phelper->maxZ = 1;
    phelper->uniq = 0;
    const bool parsed = parse(std::string(xdot.constData(), xdot.size()));
    delete phelper;
    phelper = nullptr;

    std::cout << (parsed ? "PARSED" : "NOT PARSED") << "\n";
    std::cout << "GRAPH " << escaped(graph.id()).toStdString()
              << (graph.strict() ? " strict" : "")
              << (graph.directed() ? " directed" : " undirected")
              << " width=" << graph.width() << " height=" << graph.height();
    printElement(graph);

    for (auto it = graph.subgraphs().begin(); it != graph.subgraphs().end(); ++it)
    {
        std::cout << "SUBGRAPH " << escaped(it.key()).toStdString();
        printElement(**it);
        for (const GraphElement *member : (*it)->content())
            std::cout << "    member " << escaped(member->id()).toStdString() << "\n";
    }
    for (auto it = graph.nodes().begin(); it != graph.nodes().end(); ++it)
    {
        std::cout << "NODE " << escaped(it.key()).toStdString();
        printElement(**it);
    }
    for (auto it = graph.subgraphs().begin(); it != graph.subgraphs().end(); ++it)
        for (const GraphElement *member : (*it)->content())
        {
            std::cout << "NODE " << escaped(member->id()).toStdString() << " in " << escaped(it.key()).toStdString();
            printElement(*member);
        }

    // An edge without an id gets a random one, so the edges are put in
    // the order of what is printed for them.
    QStringList edges;
    for (auto it = graph.edges().begin(); it != graph.edges().end(); ++it)
    {
        const GraphEdge &edge = **it;
        QString line = "EDGE " + escaped(edge.fromNode()->id()) + " -> " + escaped(edge.toNode()->id())
                       + " z=" + QString::number(edge.z()) + "\n";
        const QMap<QString, QString> &attributes = edge.attributes();
        static const QRegularExpression generated("[0-9a-f]{32}$");
        for (auto a = attributes.begin(); a != attributes.end(); ++a)
            if (a.key() != "id" || !generated.match(a.value()).hasMatch())
                line += "    " + a.key() + " = '" + escaped(a.value()) + "'\n";
        for (const auto *ops : { &edge.renderOperations(), &edge.arrowheads() })
            for (const DotRenderOp &op : *ops)
            {
                line += QString("    ") + (ops == &edge.arrowheads() ? "arrowhead " : "op ") + op.renderop;
                for (int i : op.integers)
                    line += " " + QString::number(i);
                if (hasText(op.renderop))
                    line += " '" + escaped(op.str) + "'";
                line += "\n";
            }
        edges << line;
    }
    edges.sort();
    for (const QString &edge : edges)
        std::cout << edge.toStdString();
    return 0;
}

}

int main()
{
    useBinaryStandardStreams();
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    QByteArray text = input.readAll();
    text.replace("\r\n", "\n");
    if (!text.startsWith('@'))
        return dumpGraph(text);

    QList<QByteArray> lines = text.split('\n');
    const QByteArray mode = lines.takeFirst();
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    for (const QByteArray &line : lines)
    {
        std::cout << "'" << line.constData() << "'";
        if (mode == "@renderop")
        {
            DotRenderOpVec ops;
            const bool parsed = parse_renderop(line.toStdString(), ops);
            std::cout << (parsed ? "" : " NOT PARSED") << "\n";
            printOps("op", ops);
        }
        else if (mode == "@reals")
        {
            std::vector<double> values;
            const bool parsed = parse_reals(line.constData(), values);
            std::cout << (parsed ? "" : " NOT PARSED");
            for (double value : values)
                std::cout << " " << value;
            std::cout << "\n";
        }
        else if (mode == "@quoted")
        {
            const QString quoted = dotQuoted(QString::fromUtf8(line));
            DotGraph graph;
            phelper = new DotGraphParsingHelper;
            phelper->graph = &graph;
            phelper->z = 1;
            phelper->maxZ = 1;
            const bool parsed = parse(("graph " + quoted + " { }").toStdString());
            delete phelper;
            phelper = nullptr;
            std::cout << " " << quoted.toStdString() << " '" << graph.id().toStdString() << "'"
                      << (parsed && graph.id().toUtf8() == line ? "" : " DIFFERENT") << "\n";
        }
        else if (mode == "@color")
        {
            QColor color;
            if (parse_numeric_color(line.constData(), color))
                std::cout << " " << color.name(QColor::HexArgb).toStdString() << "\n";
            else
                std::cout << " NOT PARSED\n";
        }
        else
            return 2;
    }
    return 0;
}
