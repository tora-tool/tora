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

#include <memory>

class QIODevice;

// Reads an Excel workbook (.xlsx, .xlsm) for the import of table data: the
// values of a sheet with their types, row by row, as a stream. How it reads
// is at the top of the .cpp.
class toXlsxReader : public toImportReader
{
    Q_DECLARE_TR_FUNCTIONS(toXlsxReader)
public:
    // What a number format makes of a number
    enum FormatKind
    {
        NoDate = 0,
        HasDate = 1,
        HasTime = 2
    };

    toXlsxReader();
    ~toXlsxReader() override;

    // The texts of a workbook are held in memory, since cells name them by
    // number: this many characters of them at most (256 million unless
    // set). Before open().
    void setStringLimit(qint64 characters);

    // Formula results that the workbook does not confirm as calculated are
    // taken as they stand in the file, where they read as errors unless
    // this is set: the user's to decide. Before select().
    void setTakeUnconfirmed(bool take);

    // false: error() says why
    bool open(const QString &file);
    // A device with random access, which stays the caller's
    bool open(QIODevice *device);

    QList<Sheet> sheets() const override;
    bool select(int sheet) override;
    bool next(toImportRow &row) override;
    QString error() const override;
    toImportUnconfirmed unconfirmed() const override;

    // Whether the workbook counts its dates from 1904 (old Excel for the Mac)
    bool date1904() const;

    // The pieces, for the tests:
    // what a custom number format ("yyyy-mm-dd hh:mm") is: FormatKind flags
    static int formatKind(const QString &code);
    // the same for a built-in format, by its number
    static int builtinKind(int id);
    // a number of a cell with a date format, as the date or time it is
    static toImportValue fromSerial(const QString &stored, int kind, bool date1904);
    // "BC12" -> 54 (from 0); -1 when it names no column of a sheet
    static int columnOf(QStringView reference);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
