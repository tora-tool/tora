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

// A text file as Excel opens it by a double click: by its byte order mark
// where it has one (UTF-8, UTF-16), else in the code page of Windows,
// which is Windows-1252 in the West. It does not look whether a file
// without a mark is valid UTF-8.
QString asExcelOpens(const QByteArray &bytes)
{
    if (bytes.startsWith("\xef\xbb\xbf"))
        return QString::fromUtf8(bytes.mid(3));
    if (bytes.startsWith("\xff\xfe"))
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(bytes.constData() + 2), (bytes.size() - 2) / 2);
    static const char16_t high[32] = { 0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                                       0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
                                     };
    QString text;
    for (const char each : bytes)
    {
        const uchar c = uchar(each);
        text += QChar(c >= 0x80 && c <= 0x9F ? high[c - 0x80] : char16_t(c));
    }
    return text;
}

QByteArray bytesOf(const QString &file)
{
    QFile raw(file);
    return raw.open(QIODevice::ReadOnly) ? raw.readAll() : QByteArray();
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
    // ---- the copy of a file in Windows-1252, as Excel opens it
    {
        toImportCopy::Text original;
        original.format.encoding = toCsvReader::Windows1252;
        original.carriageReturns = true;
        const QString fitting = QString::fromUtf8("M\u00fcller \u20ac 5 \u201cquoted\u201d \u0152uvre");
        const QString beyond = QString::fromUtf8("\u4e2d\u6587 \u0141\u00f3d\u017a");
        check(toImportCopy::fits1252(fitting) && !toImportCopy::fits1252(beyond), "which texts Windows-1252 holds");

        // every value fits: the copy is in the original's encoding, without a mark
        bool changed = true;
        toImportCopy::Text written = toImportCopy::asWritten(original, true, &changed);
        check(!changed && written.format.encoding == toCsvReader::Windows1252 && !written.byteOrderMark, "values that fit keep the original's encoding");
        const QString kept = dir.filePath("kept.csv");
        {
            toImportCopy copy;
            check(copy.open(kept, false, written).isEmpty(), "the Windows-1252 copy opens");
            copy.headings({ "Name", "Note" });
            copy.row({ toImportValue::ofText(fitting), toImportValue::ofText("plain") });
            check(copy.close().isEmpty(), "the Windows-1252 copy closes");
        }
        const QByteArray keptBytes = bytesOf(kept);
        check(!keptBytes.startsWith("\xef\xbb\xbf") && keptBytes.contains("M\xfcller \x80 5 \x93quoted\x94 \x8cuvre"), "its bytes are Windows-1252",
              QString::fromLatin1(keptBytes.toHex(' ')));
        check(asExcelOpens(keptBytes) == "Name,Note\r\n" + fitting + ",plain\r\n", "Excel reads the Windows-1252 copy right", asExcelOpens(keptBytes));
        toCsvReader again;
        check(again.open(kept) && again.format().encoding == toCsvReader::Windows1252, "and the import takes it for Windows-1252 again");

        // a value does not fit: UTF-8 with a mark, and Excel reads it right
        written = toImportCopy::asWritten(original, false, &changed);
        check(changed && written.format.encoding == toCsvReader::Utf8 && written.byteOrderMark && written.carriageReturns,
              "a value that does not fit makes the copy UTF-8 with a mark");
        const QString marked = dir.filePath("marked.csv");
        {
            toImportCopy copy;
            check(copy.open(marked, false, written).isEmpty(), "the marked copy opens");
            copy.headings({ "Name", "Note" });
            copy.row({ toImportValue::ofText(fitting), toImportValue::ofText(beyond) });
            check(copy.close().isEmpty(), "the marked copy closes");
        }
        const QByteArray markedBytes = bytesOf(marked);
        check(markedBytes.startsWith("\xef\xbb\xbf"), "the marked copy starts with the mark");
        check(asExcelOpens(markedBytes) == "Name,Note\r\n" + fitting + "," + beyond + "\r\n", "Excel reads the marked copy right", asExcelOpens(markedBytes));
        // what the mark is for: the same bytes without it are garbled there
        check(asExcelOpens(markedBytes.mid(3)) != "Name,Note\r\n" + fitting + "," + beyond + "\r\n", "without the mark Excel would garble it");
        // an original in UTF-8 or UTF-16 holds everything: never changed
        toImportCopy::Text utf8;
        utf8.format.encoding = toCsvReader::Utf8;
        check(toImportCopy::asWritten(utf8, false, &changed).format.encoding == toCsvReader::Utf8 && !changed
              && !toImportCopy::asWritten(utf8, false).byteOrderMark, "a UTF-8 original's copy is as the original");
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

        // what a sheet cannot hold whole is not cut short: the copy is refused and no file is left
        const auto refused = [&](const QString &what, const QString &text, const QString &word)
        {
            const QString name = dir.filePath("refused.xlsx");
            toImportCopy bad;
            check(bad.open(name, true, toImportCopy::Text(), "Sheet").isEmpty(), "a refused text: the workbook opens", what);
            bad.headings({ "A" });
            toImportValue value;
            value.kind = toImportValue::Text;
            value.text = text;
            bad.row({ value });
            const QString said = bad.close();
            check(said.contains(word) && said.contains("Row 2", Qt::CaseInsensitive) && !QFile::exists(name), "a text a sheet cannot hold: refused with the reason, no file left", what + ": " + said);
        };
        refused("a text longer than a cell", QString(32768, QLatin1Char('x')), "32,767");
        refused("a text with a control character", QString("a") + QChar(1) + "b", "control character");
        {
            // the longest text a cell holds goes in whole
            const QString name = dir.filePath("longest.xlsx");
            toImportCopy longest;
            check(longest.open(name, true, toImportCopy::Text(), "Sheet").isEmpty(), "the longest text: the workbook opens");
            longest.headings({ "A" });
            toImportValue value;
            value.kind = toImportValue::Text;
            value.text = QString(32767, QLatin1Char('y'));
            longest.row({ value });
            check(longest.close().isEmpty() && QFile::exists(name), "the longest text a cell holds is written");
        }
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
