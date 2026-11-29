// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
