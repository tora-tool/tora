// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QMap>
#include <QtCore/QDate>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTime>

// What the import of table data reads from a file: values with their
// types, a row at a time. Never the text a spreadsheet would display.

// One cell
struct toImportValue
{
    enum Kind
    {
        Empty,     // nothing in the cell
        Text,      // text: the characters as stored, spaces and all (may be of no length)
        Number,    // text: the number as the file holds it, digits whole ("1250.75", "12345678901234567890", "1E+20")
        Boolean,   // truth
        Date,      // date
        Time,      // time: a time of day
        DateTime,  // date and time
        Error      // text: an error value of the sheet (#N/A), or why the cell cannot be read
    };
    Kind kind = Empty;
    QString text;
    bool truth = false;
    QDate date;
    QTime time;

    static toImportValue ofText(const QString &text)
    {
        toImportValue value;
        value.kind = Text;
        value.text = text;
        return value;
    }
    static toImportValue ofError(const QString &text)
    {
        toImportValue value;
        value.kind = Error;
        value.text = text;
        return value;
    }
};

// One row. Of a sheet: cells after the last one with something in it are
// left out. Of a text file: every field of the record, empty ones too, since
// their count is part of what the file says.
struct toImportRow
{
    qint64 number = 0;  // of the row in its sheet, of the record in a text file; from 1
    QList<toImportValue> values;
    QString problem;    // why the row itself is not sound (a quote never closed), or nothing
};

// Results of formulas that a file does not confirm as calculated, among the
// rows read so far. They read as errors until the user, who is shown the
// first of them, says that they are to be taken as they stand.
struct toImportUnconfirmed
{
    struct Cell
    {
        int column = 0;     // of the file, from 0
        qint64 row = 0;     // of the sheet, from 1
        QString shown;      // the value as it would be loaded
    };
    QMap<int, qint64> counts;   // per column of the file: how many
    QList<Cell> first;          // the first of each column, five at most
    QString why;                // one sentence: why the file does not confirm them
    qint64 count(const QList<int> &columns) const
    {
        qint64 sum = 0;
        for (int column : columns)
            sum += counts.value(column);
        return sum;
    }
};

// A file of rows, read from its start to its end as a stream: the file is
// never held whole. Not for the UI thread: a read takes as long as the disk.
class toImportReader
{
public:
    struct Sheet
    {
        QString name;
        bool hidden = false;
    };

    virtual ~toImportReader() = default;

    // The sheets of the file; a text file has one, without a name
    virtual QList<Sheet> sheets() const = 0;
    // Goes to the first row of a sheet (again, to read it once more).
    // false: error() says why.
    virtual bool select(int sheet) = 0;
    // The next row of the sheet. false at its end, and when the file
    // cannot be read further: then error() is not empty.
    virtual bool next(toImportRow &row) = 0;
    virtual QString error() const = 0;
    // Formula results the file does not confirm, among the rows read so far
    virtual toImportUnconfirmed unconfirmed() const { return toImportUnconfirmed(); }
};
