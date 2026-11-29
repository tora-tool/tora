// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

// Reads PL/SQL from standard input and prints what the Outline panel lists for it.
#include "binaryio.h"
#include "docklets/tooutlinewalk.h"
#include "parsing/tsqlparse.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>

#include <iostream>

int main(int argc, char **argv)
{
    useBinaryStandardStreams();
    QCoreApplication application(argc, argv);
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    const QString sql = QString::fromUtf8(input.readAll());
    static const char *kinds[] = { "procedure", "function", "cursor", "type", "exception" };
    try
    {
        std::unique_ptr<SQLParser::Statement> statement = SQLParser::parseStatement("OracleTolerant", sql);
        for (const toOutlineEntry &entry : toOutlineWalk(*statement))
            std::cout << entry.line << ' ' << kinds[entry.kind] << ' ' << entry.name.toStdString() << '\n';
    }
    catch (SQLParser::ParseException const &e)
    {
        std::cerr << e.what() << '\n';
        std::cout << "does not parse\n";
    }
    return 0;
}
