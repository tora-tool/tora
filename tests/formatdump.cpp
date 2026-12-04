// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Reads SQL from standard input and prints it laid out by toSqlFormat, in
// the style of Toad and in the modern one. The first line of the text, a
// comment, can set options: "width N", "indent N", "keywords lower",
// "keywords unchanged", "names lower", "names upper", "mysql" (the text is MySQL),
// "postgres" (the text is PostgreSQL),
// "ansi_quotes". If the text is
// refused, the reason is printed after "REFUSED: ". If laying the result out
// again changes it, that is printed after "NOT STABLE".
#include "binaryio.h"
#include "parsing/tosqlformat.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>

#include <iostream>

namespace
{

void layOut(const QString &sql, const toSqlFormatOptions &options)
{
    const toSqlFormatResult result = toSqlFormat(sql, options);
    if (!result.ok)
    {
        std::cout << "REFUSED: " << result.error.toStdString() << "\n";
        return;
    }
    std::cout << result.text.toStdString();

    // laying out what is laid out must change nothing
    const toSqlFormatResult again = toSqlFormat(result.text, options);
    if (!again.ok || again.text != result.text)
        std::cout << "\nNOT STABLE: laid out a second time it becomes\n" << again.text.toStdString() << again.error.toStdString() << "\n";
}

}

int main(int argc, char **argv)
{
    useBinaryStandardStreams();
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    const QString sql = QString::fromUtf8(input.readAll());

    // what the first line asks for
    const QString first = sql.section('\n', 0, 0);
    toSqlFormatOptions options;
    const QRegularExpressionMatch width = QRegularExpression("\\bwidth (\\d+)").match(first);
    if (width.hasMatch())
        options.lineWidth = width.captured(1).toInt();
    const QRegularExpressionMatch indent = QRegularExpression("\\bindent (\\d+)").match(first);
    if (indent.hasMatch())
        options.indentWidth = indent.captured(1).toInt();
    if (first.contains("keywords lower"))
        options.keywordCase = toSqlFormatOptions::Lower;
    if (first.contains("keywords unchanged"))
        options.keywordCase = toSqlFormatOptions::Unchanged;
    if (first.contains("names lower"))
        options.identifierCase = toSqlFormatOptions::Lower;
    if (first.contains("names upper"))
        options.identifierCase = toSqlFormatOptions::Upper;
    if (QRegularExpression("\\bmysql\\b").match(first).hasMatch())
        options.dialect = toSqlFormatOptions::MySql;
    if (QRegularExpression("\\bpostgres\\b").match(first).hasMatch())
        options.dialect = toSqlFormatOptions::Postgres;
    if (first.contains("ansi_quotes"))
        options.ansiQuotes = true;

    bool toad = true, modern = true;
    for (int i = 1; i < argc; ++i)
    {
        if (QByteArray(argv[i]) == "--toad")
            modern = false;
        if (QByteArray(argv[i]) == "--modern")
            toad = false;
    }

    if (toad)
    {
        if (modern)
            std::cout << "==== Toad ====\n";
        options.style = toSqlFormatOptions::Toad;
        layOut(sql, options);
    }
    if (modern)
    {
        if (toad)
            std::cout << "==== Modern ====\n";
        options.style = toSqlFormatOptions::Modern;
        layOut(sql, options);
    }
    return 0;
}
