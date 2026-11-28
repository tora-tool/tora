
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

// Reads SQL from standard input and prints it laid out by toSqlFormat, in
// the style of Toad and in the modern one. The first line of the text, a
// comment, can set options: "width N", "indent N", "keywords lower",
// "keywords unchanged", "names lower", "names upper". If the text is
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

    bool toad = true, modern = true;
    for (int i = 1; i < argc; ++i)
    {
        // PL/SQL and DDL too, for which there are no layout rules yet
        if (QByteArray(argv[i]) == "--all")
            options.queriesAndDmlOnly = false;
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
