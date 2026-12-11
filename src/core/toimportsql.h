// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportcheck.h"

// The statements of the import of table data: one per row, with the values
// bound (for the database) or written as literals (for a file of SQL).
// Dates and numbers go in one fixed form with the conversion written out,
// so the session's language and formats cannot change what lands in the
// table. Nothing here asks a database (tests/importsqltest.cpp).
namespace toImport
{
    struct Statement
    {
        QString sql;
        QStringList values;     // of the binds, in their order
    };

    class Statements
    {
    public:
        Statements(const Table &table, const Mapping &mapping, Mode mode);

        // The statement of a row, for the values Checker::check gave.
        // Its text depends on which values are null and which are long:
        // rows alike share one text.
        Statement bound(const QList<Converted> &values) const;
        // Many rows in one statement, for the round trips it saves: an
        // INSERT of several rows (Oracle: of a query of them). Insert only.
        // A row that cannot go with others (Oracle: one that takes a
        // column's default, or a text past 4,000 bytes) is not batchable
        // and goes by itself. The statement fails or succeeds as a whole.
        bool batchable(const QList<Converted> &values) const;
        Statement boundBatch(const QList<QList<Converted>> &rows) const;
        // The same with the values written in, without a ";"
        QString literal(const QList<Converted> &values) const;

        // DELETE FROM the table, or TRUNCATE TABLE it (Oracle: DROP STORAGE or REUSE STORAGE)
        QString emptyTable(bool truncate, bool reuseStorage) const;
        QString countRows() const;
        // schema.table, quoted
        QString tableName() const;

        // a name as the database reads it back, whatever is in it
        static QString quoted(Dialect dialect, const QString &name);

    private:
        QString build(const QList<Converted> &values, QStringList *binds) const;
        QString expression(const Column &column, const Converted &value, QStringList *binds) const;
        QString sequence(const QString &name) const;

        Table T;
        Mapping M;
        Mode Mode_;
    };
}
