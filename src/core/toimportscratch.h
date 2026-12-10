// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QLockFile>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>
#include <memory>
#include <optional>

struct sqlite3;
struct sqlite3_stmt;

// The scratch database of one assisted import (docs/RECIPE-FORMAT.md, 4):
// a SQLite file of its own that holds the rows of the sources as text and
// the working tables the recipe's steps shape. It is the user's data: the
// file is for the user only, lives in a folder of TOra's and is removed
// when the import ends; what a crash leaves is removed at the next start.
//
// SQLite's own C API, not Qt's driver: the query of a combine step runs
// under an authorizer, which Qt does not reach.
//
// Not for the UI thread, and one thread at a time.
class toImportScratch
{
        Q_DECLARE_TR_FUNCTIONS(toImportScratch)
    public:
        toImportScratch();
        ~toImportScratch();
        toImportScratch(const toImportScratch &) = delete;
        toImportScratch &operator=(const toImportScratch &) = delete;

        // Removes the scratch files in the folder that no running TOra
        // holds. @return how many
        static int sweep(const QString &folder);

        // A new, empty database in the folder (made if need be, for the
        // user only). false: error() says why
        bool create(const QString &folder);
        // Closes it and removes its file
        void close();
        bool isOpen() const { return Db != nullptr; }
        QString path() const { return Path; }
        QString error() const { return Error; }

        // A value of a row: nothing for an empty cell
        typedef std::optional<QString> Value;

        // One prepared statement
        class Query
        {
            public:
                ~Query();
                Query(const Query &) = delete;
                Query &operator=(const Query &) = delete;
                // from 1
                void bind(int index, const QString &text);
                void bind(int index, qint64 number);
                void bind(int index, const Value &value);
                void bindNull(int index);
                // true while there is a row; false at the end and on an error (error() is then set)
                bool step();
                // runs it to its end; false on an error
                bool run();
                void reset();
                int columns() const;
                QString name(int column) const;
                bool isNull(int column) const;
                QString text(int column) const;
                Value value(int column) const;
                qint64 integer(int column) const;
                QString error() const { return Error; }
            private:
                friend class toImportScratch;
                Query() {}
                sqlite3 *Db = nullptr;
                sqlite3_stmt *Statement = nullptr;
                QString Error;
        };
        // Null on an error in the statement: error() says which
        std::unique_ptr<Query> prepare(const QString &sql);
        bool exec(const QString &sql);
        // rows changed by the last statement
        qint64 changes() const;
        bool begin();
        bool commit();
        void rollback();

        // The letters, digits and "_" a source may be called (docs/RECIPE-FORMAT.md, 3)
        static bool validId(const QString &id);
        // A cell in its fixed form, and what it was: t n d m i b e
        static Value fixedForm(const toImportValue &value, QChar &kind);

        struct Loaded
        {
            QString error;
            bool canceled = false;
            qint64 rows = 0;    // of the sheet, empty ones not counted
            qint64 lastRow = 0; // the number of the last one
            int columns = 0;    // the widest row
        };
        // Reads a whole sheet into src_<id>: every row with something in
        // it, as (_row, c1, k1, c2, k2 ...). The table is written once and
        // never changed after. The reader stands at the sheet's start.
        Loaded loadSource(const QString &id, toImportReader &reader, const std::function<bool()> &canceled = nullptr);
        // w_<id> made again from src_<id>: the rows of the block of data,
        // each with its lineage. lastRow 0 is the end of the sheet.
        bool resetWorking(const QString &id, qint64 headerRow, qint64 firstRow, qint64 lastRow);
        bool hasTable(const QString &table);
        qint64 rowCount(const QString &table);
        // The ids of the value columns of a table (c1, c2 ...), in its order
        QStringList columnIds(const QString &table);
        bool addColumn(const QString &table, const QString &columnId);

        struct Limits
        {
            qint64 rows = 10000000;
            int milliseconds = 60000;
            // count, sum, min, max, avg, total and group_concat too: for a
            // query that checks the work copy. Never for a combine step,
            // whose rows have to be traced to the rows they came from.
            bool aggregates = false;
        };
        // A query that SQLite itself keeps to reading the tables named:
        // on a connection of its own, read-only, under an authorizer that
        // allows a SELECT, the columns of those tables and plain scalar
        // functions, and denies everything else (ATTACH and PRAGMA among
        // it). Each row goes to `row`; false from it ends the query.
        // @return empty, or why it did not run to its end
        QString selectRestricted(const QString &sql, const QStringList &tables, const Limits &limits,
                                 const std::function<bool(const QStringList &names, const QList<Value> &row)> &row);

    private:
        bool fail(const QString &doing);

        sqlite3 *Db = nullptr;
        QString Path, Error;
        std::unique_ptr<QLockFile> Lock;
};
