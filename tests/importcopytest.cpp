// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The copy of an import's rows (core/toimportcopy): what is written is read
// back by the import's own readers and is what went in, value for value.

#include "core/toimportcopy.h"
#include "core/tocsvreader.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << (detail.isEmpty() ? "" : ": ") << qPrintable(detail) << "\n";
        ++failures;
    }
}

toImportValue number(const QString &text)
{
    toImportValue value;
    value.kind = toImportValue::Number;
    value.text = text;
    return value;
}

toImportValue date(int y, int m, int d)
{
    toImportValue value;
    value.kind = toImportValue::Date;
    value.date = QDate(y, m, d);
    return value;
}

toImportValue dateTime(int y, int m, int d, int h, int mi, int s)
{
    toImportValue value;
    value.kind = toImportValue::DateTime;
    value.date = QDate(y, m, d);
    value.time = QTime(h, mi, s);
    return value;
}

toImportValue truth(bool is)
{
    toImportValue value;
    value.kind = toImportValue::Boolean;
    value.truth = is;
    return value;
}

QString shown(const toImportValue &value)
{
    switch (value.kind)
    {
        case toImportValue::Empty: return "E";
        case toImportValue::Text: return "T[" + value.text + "]";
        case toImportValue::Number: return "N[" + value.text + "]";
        case toImportValue::Boolean: return value.truth ? "B[1]" : "B[0]";
        case toImportValue::Date: return "D[" + value.date.toString(Qt::ISODate) + "]";
        case toImportValue::Time: return "t[" + value.time.toString("HH:mm:ss") + "]";
        case toImportValue::DateTime: return "DT[" + value.date.toString(Qt::ISODate) + " " + value.time.toString("HH:mm:ss") + "]";
        case toImportValue::Error: return "X[" + value.text + "]";
    }
    return "?";
}

QString read(toImportReader &reader)
{
    QStringList lines;
    toImportRow row;
    reader.select(0);
    while (reader.next(row))
    {
        QStringList fields;
        for (const toImportValue &value : std::as_const(row.values))
            fields << shown(value);
        lines << fields.join("|");
    }
    if (!reader.error().isEmpty())
        lines << "error: " + reader.error();
    return lines.join("\n");
}

// the rows of the tests: what an import holds after its repairs
QList<QList<toImportValue>> rows()
{
    toImportValue empty;
    return
    {
        { toImportValue::ofText("00123"), toImportValue::ofText(QString::fromUtf8("Müller, \"Bo\"")), number("1250.75"), date(2026, 3, 15), truth(true) },
        { toImportValue::ofText("1234567890123456789"), toImportValue::ofText(" padded "), number("12345678901234567890"), dateTime(2026, 12, 31, 23, 59, 58), truth(false) },
        { toImportValue::ofText("7"), empty, number("-0.5"), empty, empty },
        { toImportValue::ofText("two\nlines"), toImportValue::ofText(""), number("007"), date(1850, 1, 2), empty },
    };
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QStringList heads { "Account", "Name", "Amount", "Since", "Active" };

    check(toImportCopy::nameFor("/data/in/customers.xlsx") == "/data/in/customers_cleaned.xlsx", "the default name of a workbook's copy");
    check(toImportCopy::nameFor("/data/in/orders.west.csv") == "/data/in/orders.west_cleaned.csv", "the default name with a dot in the name");
    check(toImportCopy::nameFor("/data/in/list") == "/data/in/list_cleaned", "the default name without an extension");

    // ---- a text file: semicolons, CR LF, a byte order mark
    {
        const QString file = dir.filePath("copy.csv");
        toImportCopy::Text text;
        text.format.delimiter = QLatin1Char(';');
        text.byteOrderMark = true;
        text.carriageReturns = true;
        toImportCopy copy;
        check(copy.open(file, false, text).isEmpty(), "a text file opens");
        copy.headings(heads);
        for (const QList<toImportValue> &row : rows())
            copy.row(row);
        check(copy.rows() == 4, "four rows counted");
        check(copy.close().isEmpty(), "a text file closes");
        QFile raw(file);
        const QByteArray bytes = raw.open(QIODevice::ReadOnly) ? raw.readAll() : QByteArray();
        check(bytes.startsWith("\xef\xbb\xbf" "Account;Name;Amount;Since;Active\r\n"), "mark, headings, line end", QString::fromUtf8(bytes.left(60)));
        check(bytes.contains("00123;\"M\xc3\xbcller, \"\"Bo\"\"\";1250.75;2026-03-15;TRUE\r\n"), "a row as written", QString::fromUtf8(bytes));
        toCsvReader reader;
        check(reader.open(file), "the text file is read back");
        check(reader.format().delimiter == QLatin1Char(';') && reader.format().encoding == toCsvReader::Utf8, "its format is found again");
        const QString back = read(reader);
        const QString expected = QString::fromUtf8(
                                     "T[Account]|T[Name]|T[Amount]|T[Since]|T[Active]\n"
                                     "T[00123]|T[Müller, \"Bo\"]|T[1250.75]|T[2026-03-15]|T[TRUE]\n"
                                     "T[1234567890123456789]|T[ padded ]|T[12345678901234567890]|T[2026-12-31 23:59:58]|T[FALSE]\n"
                                     "T[7]|E|T[-0.5]|E|E\n"
                                     "T[two\nlines]|T[]|T[007]|T[1850-01-02]|E");
        check(back == expected, "the text file read back is what went in", back);

        text.byteOrderMark = text.carriageReturns = false;
        toImportCopy::likeFile(file, text);
        check(text.byteOrderMark && text.carriageReturns, "mark and line ends are read off a file");
    }
    // ---- UTF-16
    {
        const QString file = dir.filePath("copy16.txt");
        toImportCopy::Text text;
        text.format.encoding = toCsvReader::Utf16LE;
        text.format.delimiter = QLatin1Char('\t');
        toImportCopy copy;
        check(copy.open(file, false, text).isEmpty(), "a UTF-16 file opens");
        copy.headings(heads);
        copy.row(rows().at(0));
        check(copy.close().isEmpty(), "a UTF-16 file closes");
        toCsvReader reader;
        check(reader.open(file) && reader.format().encoding == toCsvReader::Utf16LE && reader.format().delimiter == QLatin1Char('\t'), "UTF-16 with tabs is found again");
        const QString back = read(reader);
        check(back.endsWith(QString::fromUtf8("T[00123]|T[Müller, \"Bo\"]|T[1250.75]|T[2026-03-15]|T[TRUE]")), "the UTF-16 file read back", back);
    }
    // ---- a file that cannot be written
    {
        toImportCopy copy;
        check(!copy.open(dir.filePath("no/such/folder/copy.csv"), false).isEmpty(), "a file in a folder that is not there is refused");
    }
    // ---- a workbook
    if (toImportCopy::workbooks())
    {
        const QString file = dir.filePath("copy.xlsx");
        toImportCopy copy;
        check(copy.open(file, true, toImportCopy::Text(), "Customers").isEmpty(), "a workbook opens");
        copy.headings(heads);
        for (const QList<toImportValue> &row : rows())
            copy.row(row);
        check(copy.close().isEmpty(), "a workbook closes");
        toXlsxReader reader;
        check(reader.open(file), "the workbook is read back", reader.error());
        check(reader.sheets().size() == 1 && reader.sheets().at(0).name == "Customers", "its sheet has the name given");
        const QString back = read(reader);
        // texts stay texts (the leading zeros, the 19 digits, "007"), numbers
        // a sheet keeps exactly are numbers, dates are dates; a date before
        // 1900, which a sheet has no date for, is its text
        const QString expected = QString::fromUtf8(
                                     "T[Account]|T[Name]|T[Amount]|T[Since]|T[Active]\n"
                                     "T[00123]|T[Müller, \"Bo\"]|N[1250.75]|D[2026-03-15]|B[1]\n"
                                     "T[1234567890123456789]|T[ padded ]|T[12345678901234567890]|DT[2026-12-31 23:59:58]|B[0]\n"
                                     "T[7]|E|N[-0.5]\n"
                                     "T[two\nlines]|E|T[007]|T[1850-01-02]");     // a text of no length is an empty cell there
        check(back == expected, "the workbook read back is what went in", back);
    }
    else
    {
        toImportCopy copy;
        check(!copy.open(dir.filePath("copy.xlsx"), true).isEmpty(), "without the library a workbook is refused, with the reason");
    }

    if (failures)
        std::cout << failures << " checks failed\n";
    else
        std::cout << "all checks passed\n";
    return failures ? 1 : 0;
}
