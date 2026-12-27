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

// Stream RFC 4180 records with CRLF, LF or CR endings. Quoted fields may contain
// delimiters, line breaks and doubled quotes. Clipboard rows use tabs.
//
// Every value is text, as the file has it: nothing is trimmed. An empty
// field is Empty; one written as "" is a text of no length.
class toCsvReader : public toImportReader
{
    Q_DECLARE_TR_FUNCTIONS(toCsvReader)
public:
    enum Encoding
    {
        Utf8,
        Utf16LE,
        Utf16BE,
        Windows1252
    };
    struct Format
    {
        Encoding encoding = Utf8;
        QChar delimiter = QLatin1Char(',');
        // Found by detect() only: the other delimiters that cut the first
        // records alike as well, so that the one taken is a guess
        QList<QChar> alsoFits;
    };

    toCsvReader();
    ~toCsvReader() override;

    // Opens the file and finds its format (below). false: error() says why.
    bool open(const QString &file);
    // A device with random access, which stays the caller's
    bool open(QIODevice *device);

    // As found on opening: the encoding from a byte order mark, else UTF-16
    // when zero bytes on one side of the byte pairs show it, else UTF-8
    // when the start of the file is UTF-8 but for a stray byte, else
    // Windows-1252; the delimiter (comma, semicolon, tab or pipe) that cuts
    // the first records
    // into the same number of fields, the most of them. Up to five lines of
    // title above the records, which the delimiter does not cut, are let be.
    // When another delimiter does the same with fewer fields, it is named.
    Format format() const;
    // Another one, chosen by the user. Reading starts again with select(0).
    void setFormat(const Format &format);

    // A field longer than this many characters stops the reading: a quote
    // that is never closed would swallow the rest of the file (16 million
    // unless set)
    void setFieldLimit(qsizetype characters);

    QList<Sheet> sheets() const override;
    bool select(int sheet) override;
    bool next(toImportRow &row) override;
    QString error() const override;

    // For the tests: the format of what a file starts with
    static Format detect(const QByteArray &start);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
