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

// Stream loaded rows, including approved repairs, to a workbook or text copy
// matching the source format.
//
// Preserve workbook cell types so leading zeros and long identifiers survive.
// Format text values for reimport.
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
        // Preserve the source encoding if it can represent all values. Otherwise
        // write UTF-8 with a BOM for spreadsheet readers.
        // @param changed Set when the encoding changes.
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
