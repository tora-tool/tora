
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

// Reads two texts from standard input, separated by a line "=====", and prints
// their comparison: " " before a common line, "-" removed, "+" added.
#include "binaryio.h"
#include "core/todiff.h"

#include <QtCore/QFile>

#include <iostream>

int main()
{
    useBinaryStandardStreams();
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    const QStringList lines = QString::fromUtf8(input.readAll()).replace("\r\n", "\n").split('\n');
    const qsizetype separator = lines.indexOf("=====");
    if (separator < 0)
        return 2;
    QStringList before = lines.mid(0, separator), after = lines.mid(separator + 1);
    // the file ends with a newline, which is not an empty last line
    if (!after.isEmpty() && after.last().isEmpty())
        after.removeLast();

    const QList<toDiffLine> diff = toDiffLines(before, after);

    // Whatever the test expects, the result has to give back both texts
    QStringList fromBefore, fromAfter;
    for (const toDiffLine &line : diff)
    {
        if (line.kind != toDiffLine::Added)
            fromBefore.append(line.text);
        if (line.kind != toDiffLine::Removed)
            fromAfter.append(line.text);
    }
    if (fromBefore != before || fromAfter != after)
    {
        std::cerr << "the comparison does not reproduce its inputs\n";
        return 3;
    }

    for (const toDiffLine &line : diff)
        std::cout << (line.kind == toDiffLine::Common ? ' ' : line.kind == toDiffLine::Removed ? '-' : '+')
                  << line.text.toStdString() << '\n';
    return 0;
}
