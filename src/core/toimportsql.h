// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportcheck.h"
#include "core/tosqlliteral.h"

// Generate bound statements for loading or literals for SQL files. Explicit
// numeric and date conversions keep results independent of session formats.
namespace toImport
{
    struct Statement
    {
        QString sql;
        QStringList values;     // of the binds, in their order
        // a second statement of the same row, sent when the first went
        // through (the insert of a merge where the database has no one
        // statement that goes by the ticked key)
        QString then;
        QStringList thenValues;
    };

    class Statements
    {
    public:
        Statements(const Table &table, const Mapping &mapping, Mode mode);

        // The statement of a row, for the values Checker::check gave.
        // Its text depends on which values are null and which are long:
        // rows alike share one text.
        Statement bound(const QList<Converted> &values) const;
        // Batch inserts to reduce round trips. Each statement succeeds or fails
        // as a unit. On Oracle, send rows using column defaults or text over
        // 4,000 bytes separately.
        bool batchable(const QList<Converted> &values) const;
        Statement boundBatch(const QList<QList<Converted>> &rows) const;
        // The same with the values written in, without a ";" after it
        // (two statements have one between them)
        QString literal(const QList<Converted> &values) const;

        // DELETE FROM the table, or TRUNCATE TABLE it (Oracle: DROP STORAGE or REUSE STORAGE)
        /** What a load asks of its session before a row is sent: empty where nothing is asked */
        QString sessionMode() const;
        QString emptyTable(bool truncate, bool reuseStorage) const;
        QString countRows() const;
        // schema.table, quoted
        QString tableName() const;

        // a name as the database reads it back, whatever is in it
        static QString quoted(Dialect dialect, const QString &name);

    private:
        QString build(const QList<Converted> &values, QStringList *binds, QString *then, QStringList *thenBinds) const;
        QString expression(const Column &column, const Converted &value, QStringList *binds, toSqlLiteral::Use use = toSqlLiteral::Store) const;
        QString sequence(const QString &name) const;

        Table T;
        Mapping M;
        Mode Mode_;
    };
}
