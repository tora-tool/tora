// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Reads a PostgreSQL plan (EXPLAIN (FORMAT JSON)) from standard input and prints
// the rows toPgPlan makes of it, indented under their parents: operation
// [options] object, then the columns that are not empty.
#include "binaryio.h"
#include "core/topgplan.h"

#include <QtCore/QFile>
#include <QtCore/QMap>

#include <iostream>

int main()
{
    useBinaryStandardStreams();
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    QString error;
    const QList<QStringList> rows = toPgPlan::rows(input.readAll(), &error);
    if (rows.isEmpty())
    {
        std::cout << "NO PLAN: " << error.toStdString() << "\n";
        return 0;
    }
    static const char *const names[] = { "id", "parent", "operation", "options", "object", "optimizer", "cost", "io cost",
                                         "bytes", "rows", "partition start", "partition stop", "temp space", "time",
                                         "access", "filter", "startup cost" };
    QMap<QString, int> depth;
    for (const QStringList &row : rows)
    {
        const int level = row[toPgPlan::Id] == row[toPgPlan::ParentId] || !depth.contains(row[toPgPlan::ParentId])
                          ? 0 : depth.value(row[toPgPlan::ParentId]) + 1;
        depth[row[toPgPlan::Id]] = level;
        const std::string indent(size_t(level) * 2, ' ');
        std::cout << indent << row[toPgPlan::Operation].toStdString();
        if (!row[toPgPlan::Options].isEmpty())
            std::cout << " [" << row[toPgPlan::Options].toStdString() << "]";
        if (!row[toPgPlan::Object].isEmpty())
            std::cout << " " << row[toPgPlan::Object].toStdString();
        std::cout << "\n";
        for (int c = toPgPlan::Optimizer; c < toPgPlan::ColumnCount; ++c)
            if (!row[c].isEmpty())
                std::cout << indent << "  " << names[c] << ": " << row[c].toStdString() << "\n";
    }
    return 0;
}
