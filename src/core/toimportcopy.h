// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tocsvreader.h"
#include "core/toimportreader.h"

#include <QtCore/QFile>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <memory>

// The copy of an import's rows that the user may keep: the rows that went
// into the table, as they went (after the repairs of an assisted import),
// in a file of the kind of the original, a workbook or a text file. Rows
// are written one at a time; nothing is held.
//
// In a workbook a value keeps what it is: a text stays a text (an account
// number with a leading zero, a number of more than 15 digits), a number a
// number, a date a date. In a text file each value is written as the import
// reads it back.
class toImportCopy
{
    public:
        // How a text file is written; a workbook needs none of it
        struct Text
        {
            toCsvReader::Format format;
            bool byteOrderMark = false;     // UTF-8 only: the UTF-16 forms always have one
            bool carriageReturns = false;   // lines end CR LF
        };

        toImportCopy();
        ~toImportCopy();
        toImportCopy(const toImportCopy &) = delete;
        toImportCopy &operator=(const toImportCopy &) = delete;

        // Whether this TOra writes workbooks (built with libxlsxwriter)
        static bool workbooks();
        // What a text file is written like to be like another: its byte
        // order mark and line ends, read off its first bytes
        static void likeFile(const QString &original, Text &text);
        // Whether Windows-1252 holds every character of a text
        static bool fits1252(const QString &text);
        // How the copy of a text file is written, given how the original
        // is: in the original's encoding where every value fits it. Where
        // one does not (the original is Windows-1252 and a repaired value
        // holds a character that set lacks), as UTF-8 with a byte order
        // mark, which a spreadsheet program reads right. @param changed
        // set when that is so
        static Text asWritten(const Text &original, bool allFit1252, bool *changed = nullptr);
        // The name a copy gets by default: beside the original, its name
        // with _cleaned before the extension
        static QString nameFor(const QString &original);

        // Starts the file. Empty, or why not.
        QString open(const QString &file, bool workbook, const Text &text, const QString &sheet = QString());
        QString open(const QString &file, bool workbook);
        // The headings, where the original has some
        void headings(const QStringList &names);
        void row(const QList<toImportValue> &values);
        // Ends the file. Empty, or why it could not be written; then it is removed.
        QString close();
        qint64 rows() const { return Rows; }

    private:
        void line(const QStringList &fields);
        QString field(const toImportValue &value) const;

        struct Book;
        std::unique_ptr<Book> B;
        QFile File;
        Text T;
        QString Name, Failed;
        qint64 Rows = 0, Line = 0;
        bool Workbook = false;
};
