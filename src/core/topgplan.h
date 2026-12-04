// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QStringList>

/** The plan of a PostgreSQL statement, EXPLAIN (FORMAT JSON), as the rows
 * of an Oracle plan table: what the plan tree of the SQL Editor shows. */
namespace toPgPlan
{
    /** The columns of a row, in the order of the plan table query of the
     * explain plan (toResultPlan:ViewPlan), and the startup cost after them */
    enum Column
    {
        Id, ParentId, Operation, Options, Object, Optimizer, Cost, IoCost, Bytes, Cardinality,
        PartitionStart, PartitionStop, TempSpace, Time, AccessPredicates, FilterPredicates, StartupCost, ColumnCount
    };

    /** A row for each node, a parent before its children (the root's
     * parent is itself, "0"), as PostgreSQL's own text shows it: the node
     * type as the operation; join type, strategy, direction, the index used
     * and the sort or group keys as options; the table (and its alias) or
     * what else is scanned as the object; "Parallel" or the workers planned
     * as the mode; the total and the startup cost, the rows, the bytes
     * (rows times width); index, hash and merge conditions as access
     * predicates, filters as filter predicates. Empty if the text is not a
     * plan; then *error says why. */
    QList<QStringList> rows(const QByteArray &json, QString *error = nullptr);
}
