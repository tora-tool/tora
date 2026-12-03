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

/** The plan of a MySQL statement, EXPLAIN FORMAT=JSON, as the rows of an
 * Oracle plan table: what the plan tree of the SQL Editor shows. */
namespace toMySqlPlan
{
    /** The columns of a row, in the order of the plan table query of the
     * explain plan (toResultPlan:ViewPlan). */
    enum Column
    {
        Id, ParentId, Operation, Options, Object, Optimizer, Cost, IoCost, Bytes, Cardinality,
        PartitionStart, PartitionStop, TempSpace, Time, AccessPredicates, FilterPredicates, ColumnCount
    };

    /** A row for each step, a parent before its children (the root's
     * parent is itself, "0"). A query block shows its cost; a table its
     * access type, key, the rows it gives, its own cost (read + evaluate,
     * the read part as the I/O cost) and the conditions on it. Empty if the
     * text is not a plan; then *error says why. */
    QList<QStringList> rows(const QByteArray &json, QString *error = nullptr);
}
