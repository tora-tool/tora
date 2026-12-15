// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportreader.h"

#include <QtCore/QStringList>

struct sqlite3;
struct sqlite3_stmt;

// Read working tables directly on the engine thread through a separate read-only
// SQLite connection. Preserve source sheet row numbers for diagnostics.
class toImportScratchReader : public toImportReader
{
    public:
        toImportScratchReader() = default;
        ~toImportScratchReader() override;
        toImportScratchReader(const toImportScratchReader &) = delete;
        toImportScratchReader &operator=(const toImportScratchReader &) = delete;

        // file: the scratch database; table: the id of the working table
        bool open(const QString &file, const QString &table);
        QStringList headings() const { return Headings; }

        QList<Sheet> sheets() const override;
        bool select(int sheet) override;
        bool next(toImportRow &row) override;
        QString error() const override { return Error; }

    private:
        sqlite3 *Db = nullptr;
        sqlite3_stmt *Rows = nullptr;
        QString Table, Error;
        QStringList Ids, Headings;
};
