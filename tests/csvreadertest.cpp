// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the reader of delimited text under the import of table data.
#include "core/tocsvreader.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QStringEncoder>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << (detail.isEmpty() ? "" : " (" + detail.toStdString() + ")") << "\n";
        ++failures;
    }
}

// A file as "a|b|<empty>|"quoted"" per record, records apart by newlines:
// E for an empty field, the text in [] for one that was in quotes or not
QString shown(const QByteArray &file, toCsvReader::Format *format = nullptr, QString *error = nullptr, QStringList *problems = nullptr)
{
    QByteArray bytes = file;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    toCsvReader reader;
    if (!reader.open(&buffer))
        return "open failed: " + reader.error();
    if (format)
        *format = reader.format();
    QStringList records;
    toImportRow row;
    qint64 expected = 1;
    while (reader.next(row))
    {
        if (row.number != expected++)
            records << "wrong number";
        QStringList fields;
        for (const toImportValue &value : std::as_const(row.values))
            fields << (value.kind == toImportValue::Empty ? QString("E") : value.kind == toImportValue::Text ? "[" + value.text + "]" : QString("?"));
        records << fields.join("|");
        if (problems && !row.problem.isEmpty())
            *problems << QString::number(row.number) + ": " + row.problem;
    }
    if (error)
        *error = reader.error();
    return records.join("\n");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    toCsvReader::Format format;
    QString error;
    QStringList problems;

    // The rules
    check(shown("a,b,c\n1,2,3\n") == "[a]|[b]|[c]\n[1]|[2]|[3]", "plain records");
    check(shown("a,b\r\n1,2\r\n") == "[a]|[b]\n[1]|[2]", "CR LF ends a line once");
    check(shown("a,b\r1,2\r") == "[a]|[b]\n[1]|[2]", "CR alone ends a line");
    check(shown("a,b\n1,2") == "[a]|[b]\n[1]|[2]", "the last line needs no line end");
    check(shown("a,,c\n,,\n") == "[a]|E|[c]\nE|E|E", "empty fields are counted, at the end of a line too");
    check(shown("a,\"\",c\n") == "[a]|[]|[c]", "a field of two quotes is a text of no length, not an empty one");
    check(shown("\"a,b\",\"say \"\"hi\"\"\",\"two\nlines\"\nx,y,z\n") == "[a,b]|[say \"hi\"]|[two\nlines]\n[x]|[y]|[z]", "quotes hold delimiters, quotes written twice and line ends");
    check(shown("\"two\r\nlines\",b\r\n") == "[two\r\nlines]|[b]", "a line end inside quotes is kept as written");
    check(shown(" a , b \n") == "[ a ]|[ b ]", "spaces are data");
    check(shown("a\"b,c\n") == "[a\"b]|[c]", "a quote inside an unquoted field is a character");
    check(shown("\"a\"b,c\n") == "[ab]|[c]", "text after a closing quote is kept");
    check(shown("a,b\n\nc,d\n") == "[a]|[b]\n\n[c]|[d]", "an empty line is a record without fields");
    check(shown("") == "" && shown("\n") == "", "an empty file and a lone line end");
    check(shown("a,b,") == "[a]|[b]|E", "a delimiter at the very end leaves an empty last field");

    // A quote never closed
    problems.clear();
    check(shown("a,b\n\"never closed,c\nd,e\n", nullptr, &error, &problems) == "[a]|[b]\n[never closed,c\nd,e\n]" && error.isEmpty() && problems.size() == 1
              && problems.first().startsWith("2:"),
          "a quote never closed takes the rest of the file, and the record says so");
    {
        QByteArray bytes = "a,b\n\"" + QByteArray(5000, 'x');
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        toCsvReader reader;
        reader.setFieldLimit(1000);
        toImportRow row;
        const bool opened = reader.open(&buffer);
        const bool first = reader.next(row);
        const bool second = reader.next(row);
        check(opened && first && !second && reader.error().contains("Record 2"), "a field past the limit stops the reading with the record named");
    }

    // Delimiters
    check(shown("a;b;c\n1,5;2;3\n", &format) == "[a]|[b]|[c]\n[1,5]|[2]|[3]" && format.delimiter == ';', "a semicolon file with decimal commas");
    check(shown("a\tb\n1\t2\n", &format) == "[a]|[b]\n[1]|[2]" && format.delimiter == '\t', "a tab file, as rows copied from a spreadsheet");
    check(shown("a|b|c\n1|2|3\n", &format) == "[a]|[b]|[c]\n[1]|[2]|[3]" && format.delimiter == '|', "a pipe file");
    check(shown("name,note\n\"Smith; John\",x\n", &format) == "[name]|[note]\n[Smith; John]|[x]" && format.delimiter == ',', "a semicolon inside quotes does not make a semicolon file");
    check(shown("one field\nanother\n", &format) == "[one field]\n[another]" && format.delimiter == ',', "one column: the comma stays");
    check(shown("a;b;c", &format) == "[a]|[b]|[c]" && format.delimiter == ';', "one line without a line end");

    // Encodings
    const QString accented = QString::fromUtf8("na\xc3\xafve,\xe2\x82\xac 5,\xe6\x97\xa5\xe6\x9c\xac\n");
    const QString expected = QString::fromUtf8("[na\xc3\xafve]|[\xe2\x82\xac 5]|[\xe6\x97\xa5\xe6\x9c\xac]");
    check(shown(accented.toUtf8(), &format) == expected && format.encoding == toCsvReader::Utf8, "UTF-8 without a mark");
    check(shown("\xEF\xBB\xBF" + accented.toUtf8(), &format) == expected && format.encoding == toCsvReader::Utf8, "UTF-8 with a byte order mark, which is no data");
    {
        QStringEncoder little(QStringConverter::Utf16LE), big(QStringConverter::Utf16BE);
        const QByteArray le = QByteArray("\xFF\xFE", 2) + QByteArray(little.encode(accented));
        const QByteArray be = QByteArray("\xFE\xFF", 2) + QByteArray(big.encode(accented));
        check(shown(le, &format) == expected && format.encoding == toCsvReader::Utf16LE, "UTF-16, little endian");
        check(shown(be, &format) == expected && format.encoding == toCsvReader::Utf16BE, "UTF-16, big endian");
    }
    check(shown("na\xefve,\x80 5,\x93q\x94\n", &format) == QString::fromUtf8("[na\xc3\xafve]|[\xe2\x82\xac 5]|[\xe2\x80\x9cq\xe2\x80\x9d]") && format.encoding == toCsvReader::Windows1252,
          "bytes that are not UTF-8 are read as Windows-1252, the euro and the curly quotes with them");

    // A long file: pieces end inside characters, quotes and line ends
    {
        QByteArray file;
        QStringList lines;
        for (int line = 0; line < 30000; ++line)
        {
            const QString name = QString::fromUtf8("r\xc3\xa9sum\xc3\xa9 ") + QString::number(line);
            file += QByteArray::number(line) + ",\"" + name.toUtf8() + "\",\"a \"\"b\"\"\r\nc\"\r\n";
            lines << "[" + QString::number(line) + "]|[" + name + "]|[a \"b\"\r\nc]";
        }
        problems.clear();
        check(file.size() > 1024 * 1024 && shown(file, &format, &error, &problems) == lines.join("\n") && problems.isEmpty() && format.encoding == toCsvReader::Utf8,
              "a file of over a megabyte reads the same across the pieces it is read in");

        // UTF-8 at the start, another encoding later: read, and said
        QByteArray mixed = file + "x,na\xefve\n";
        problems.clear();
        shown(mixed, &format, &error, &problems);
        check(format.encoding == toCsvReader::Utf8 && problems.size() == 1 && problems.first().startsWith("30001: ") && problems.first().contains("UTF-8"),
              "bytes that are not UTF-8 after the start are said on the record that holds them", problems.join("; "));
        // two such records in one piece of the file: each says it
        QByteArray two = file + "x,na\xefve\ny,ok\nz,caf\xe9\n";
        problems.clear();
        shown(two, &format, &error, &problems);
        check(problems.size() == 2 && problems.value(0).startsWith("30001: ") && problems.value(1).startsWith("30003: "),
              "each record with bytes that are not text says it, and only those", problems.join("; "));
    }

    // one byte that is no UTF-8 among much that is: the file stays UTF-8, and the record says it
    {
        QByteArray file = "name,town\n";
        for (int i = 0; i < 40; ++i)
            file += QString("Ren\u00e9e %1,K\u00f8benhavn\n").arg(i).toUtf8();
        file += "x,na\xefve\n";
        QStringList problems;
        QString error;
        shown(file, &format, &error, &problems);
        check(format.encoding == toCsvReader::Utf8 && problems.size() == 1 && problems.first().startsWith("42: ") && problems.first().contains("UTF-8"),
              "one byte that is no UTF-8 in a file that clearly is leaves it UTF-8, said on its record",
              QString("encoding %1; %2").arg(int(format.encoding)).arg(problems.join("; ")));
        check(shown("caf\xe9,na\xefve\nRen\xc3\xa9" "e,x\n", &format).startsWith(QString::fromUtf8("[caf\xc3\xa9]")) && format.encoding == toCsvReader::Windows1252,
              "a file that is not clearly UTF-8 is read as Windows-1252 as before");
    }

    // a title above the records does not hide their delimiter
    check(shown("Orders of March\na;b;c\n1;2;3\n4;5;6\n", &format).endsWith("[4]|[5]|[6]") && format.delimiter == ';', "a title line above a semicolon file",
          QString("taken [%1]").arg(format.delimiter));
    check(shown("Orders of March\n\na\tb\n1\t2\n", &format).endsWith("[1]|[2]") && format.delimiter == '\t', "a title line and an empty one above a tab file",
          QString("taken [%1]").arg(format.delimiter));
    check(shown("a;b;c\n1;2;3\n4;5\n", &format).startsWith("[a;b;c]") && format.delimiter == ',', "records that differ further down are still no fit");

    // UTF-16 without a byte order mark: the zero bytes give it away
    {
        const QString accented = QString::fromUtf8("name,town\nRen\xc3\xa9" "e,K\xc3\xb8" "benhavn\n");
        QStringEncoder little(QStringConverter::Utf16LE), big(QStringConverter::Utf16BE);
        const QByteArray le = little.encode(accented), be = big.encode(accented);
        const QString expected = QString::fromUtf8("[name]|[town]\n[Ren\xc3\xa9" "e]|[K\xc3\xb8" "benhavn]");
        check(shown(le, &format) == expected && format.encoding == toCsvReader::Utf16LE, "UTF-16, little endian, without a mark",
              QString("encoding %1").arg(int(format.encoding)));
        check(shown(be, &format) == expected && format.encoding == toCsvReader::Utf16BE, "UTF-16, big endian, without a mark",
              QString("encoding %1").arg(int(format.encoding)));
        shown(QByteArray("a,b\n1,x\0y\n2,z\n", 14), &format);
        check(format.encoding == toCsvReader::Utf8, "one zero byte in a text does not make it UTF-16");
    }

    // more than one delimiter cuts the records alike: one is taken, and the others are named
    {
        shown("1,5;2,5;3,5\n4,5;5,5;6,5\n", &format);
        check(format.delimiter == ',' && format.alsoFits == QList<QChar> { QLatin1Char(';') },
              "two delimiters that both fit: the one with the most fields is taken, and the other is named",
              QString("taken [%1], also %2").arg(format.delimiter).arg(format.alsoFits.size()));
        shown("a;b;c\n1,5;2;3\n", &format);
        check(format.delimiter == ';' && format.alsoFits.isEmpty(), "a delimiter that alone cuts the records alike is in no doubt");
        shown("a,b,c\n1,2,3\n", &format);
        check(format.delimiter == ',' && format.alsoFits.isEmpty(), "nor is the comma of a plain file");
    }

    // a file that ends inside a character: said, on the last record or for the file
    {
        QStringList problems;
        QString error;
        shown(QByteArray("a,b\n1,caf\xc3"), nullptr, &error, &problems);
        check(problems.size() == 1 && problems.first().startsWith("2: ") && problems.first().contains("cut short"),
              "a character cut off at the end of the last record is said there", problems.join("; ") + error);
        problems.clear();
        error.clear();
        QByteArray utf16 = QByteArray("\xff\xfe") + QByteArray("a\0,\0b\0\n\0", 8) + QByteArray("1\0,\0x", 5);
        shown(utf16, nullptr, &error, &problems);
        check(problems.size() == 1 && problems.first().contains("cut short"), "UTF-16 with an odd number of bytes is said to be cut short",
              problems.join("; ") + error);
    }

    // Read again, and with a format chosen by hand
    {
        QByteArray bytes = "a;b\n1;2\n";
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        toCsvReader reader;
        toImportRow row;
        int records = 0;
        bool ok = reader.open(&buffer) && reader.sheets().size() == 1;
        while (reader.next(row))
            ++records;
        ok = ok && records == 2 && reader.select(0) && reader.next(row) && row.number == 1 && row.values.size() == 2;
        check(ok, "a file is read again from its first record");
        toCsvReader::Format chosen = reader.format();
        chosen.delimiter = ',';
        reader.setFormat(chosen);
        ok = reader.select(0) && reader.next(row) && row.values.size() == 1 && row.values.first().text == "a;b";
        check(ok, "and with another delimiter when the user sets one");
        check(!reader.select(1) && !reader.error().isEmpty(), "a text file has no second sheet");
    }

    if (failures == 0)
        std::cout << "ok\n";
    return failures == 0 ? 0 : 1;
}
