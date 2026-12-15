// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportcopy.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringEncoder>

#ifdef TORA_HAVE_XLSXWRITER
#include <xlsxwriter.h>
#endif

struct toImportCopy::Book
{
#ifdef TORA_HAVE_XLSXWRITER
    lxw_workbook *book = nullptr;
    lxw_worksheet *sheet = nullptr;
    lxw_format *bold = nullptr, *date = nullptr, *time = nullptr, *dateTime = nullptr;
#endif
};

toImportCopy::toImportCopy() = default;

toImportCopy::~toImportCopy()
{
    close();
}

bool toImportCopy::workbooks()
{
#ifdef TORA_HAVE_XLSXWRITER
    return true;
#else
    return false;
#endif
}

void toImportCopy::likeFile(const QString &original, Text &text)
{
    QFile file(original);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QByteArray start = file.read(65536);
    text.byteOrderMark = start.startsWith("\xef\xbb\xbf");
    // UTF-16: a line end is two bytes there, the 0x0d among them all the same
    text.carriageReturns = start.contains('\r');
}

namespace
{
// Windows-1252 is Latin-1 but for these 32 places (0x80 to 0x9F). As the
// reader of text files has them (core/tocsvreader.cpp): the five that hold
// no character are the control characters of their number, so that a file
// read and written again is the same bytes.
const char16_t High1252[32] = { 0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                                0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
                              };

// the byte of a character in Windows-1252, or -1
int byte1252(char16_t c)
{
    if (c < 0x80 || (c >= 0xA0 && c <= 0xFF))
        return c;
    for (int i = 0; i < 32; ++i)
        if (High1252[i] == c)
            return 0x80 + i;
    return -1;
}
}

bool toImportCopy::fits1252(const QString &text)
{
    for (const QChar c : text)
        if (byte1252(c.unicode()) < 0)
            return false;
    return true;
}

toImportCopy::Text toImportCopy::asWritten(const Text &original, bool allFit1252, bool *changed)
{
    Text text = original;
    const bool other = original.format.encoding == toCsvReader::Windows1252 && !allFit1252;
    if (other)
    {
        text.format.encoding = toCsvReader::Utf8;
        text.byteOrderMark = true;
    }
    if (changed)
        *changed = other;
    return text;
}

QString toImportCopy::nameFor(const QString &original)
{
    const QFileInfo info(original);
    const QString suffix = info.suffix();
    return info.dir().filePath(info.completeBaseName() + QStringLiteral("_cleaned") + (suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix));
}

QString toImportCopy::open(const QString &file, bool workbook)
{
    return open(file, workbook, Text(), QString());
}

QString toImportCopy::open(const QString &file, bool workbook, const Text &text, const QString &sheet)
{
    close();
    Name = file;
    Workbook = workbook;
    T = text;
    Rows = Line = 0;
    Failed.clear();
    if (!workbook)
    {
        File.setFileName(file);
        if (!File.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return QCoreApplication::translate("toImportCopy", "The file %1 cannot be written: %2").arg(file, File.errorString());
        switch (T.format.encoding)
        {
            case toCsvReader::Utf16LE:
                File.write("\xff\xfe", 2);
                break;
            case toCsvReader::Utf16BE:
                File.write("\xfe\xff", 2);
                break;
            case toCsvReader::Utf8:
                if (T.byteOrderMark)
                    File.write("\xef\xbb\xbf", 3);
                break;
            default:
                break;
        }
        return QString();
    }
#ifndef TORA_HAVE_XLSXWRITER
    Q_UNUSED(sheet);
    return QCoreApplication::translate("toImportCopy", "This TOra was built without the library that writes workbooks: save the copy as a text file");
#else
    B = std::make_unique<Book>();
    lxw_workbook_options options = {};
    options.constant_memory = LXW_TRUE;     // row by row
#ifdef Q_OS_WIN
    const QByteArray name8 = QDir::toNativeSeparators(file).toUtf8();
#else
    const QByteArray name8 = QFile::encodeName(file);
#endif
    B->book = workbook_new_opt(name8.constData(), &options);
    if (!B->book)
    {
        B.reset();
        return QCoreApplication::translate("toImportCopy", "The workbook %1 could not be started").arg(file);
    }
    // a sheet's name: at most 31 characters, none of []:*?/\ .
    QString name = sheet.isEmpty() ? QStringLiteral("Sheet1") : sheet;
    name.replace(QRegularExpression(QStringLiteral("[\\[\\]:*?/\\\\]")), QStringLiteral("_"));
    B->sheet = workbook_add_worksheet(B->book, name.left(31).toUtf8().constData());
    if (!B->sheet)
    {
        workbook_close(B->book);
        B.reset();
        QFile::remove(file);
        return QCoreApplication::translate("toImportCopy", "The sheet of the workbook %1 could not be made").arg(file);
    }
    B->bold = workbook_add_format(B->book);
    format_set_bold(B->bold);
    B->date = workbook_add_format(B->book);
    format_set_num_format(B->date, "yyyy-mm-dd");
    B->time = workbook_add_format(B->book);
    format_set_num_format(B->time, "hh:mm:ss");
    B->dateTime = workbook_add_format(B->book);
    format_set_num_format(B->dateTime, "yyyy-mm-dd hh:mm:ss");
    return QString();
#endif
}

// A value as a text file holds it, and as the import reads it back
QString toImportCopy::field(const toImportValue &value) const
{
    QString t;
    switch (value.kind)
    {
        case toImportValue::Empty:
            return QString();
        case toImportValue::Boolean:
            t = value.truth ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
            break;
        case toImportValue::Date:
            t = value.date.toString(Qt::ISODate);
            break;
        case toImportValue::Time:
            t = value.time.toString(value.time.msec() ? QStringLiteral("HH:mm:ss.zzz") : QStringLiteral("HH:mm:ss"));
            break;
        case toImportValue::DateTime:
            t = value.date.toString(Qt::ISODate) + QLatin1Char(' ')
                + value.time.toString(value.time.msec() ? QStringLiteral("HH:mm:ss.zzz") : QStringLiteral("HH:mm:ss"));
            break;
        default:
            t = value.text;
            break;
    }
    const QChar d = T.format.delimiter;
    if (t.isEmpty() || t.contains(d) || t.contains(QLatin1Char('"')) || t.contains(QLatin1Char('\n')) || t.contains(QLatin1Char('\r'))
            || t.at(0).isSpace() || t.at(t.size() - 1).isSpace())
        t = QLatin1Char('"') + t.replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
    return t;
}

void toImportCopy::line(const QStringList &fields)
{
    if (!File.isOpen() || !Failed.isEmpty())
        return;
    const QString text = fields.join(T.format.delimiter) + (T.carriageReturns ? QStringLiteral("\r\n") : QStringLiteral("\n"));
    QByteArray bytes;
    switch (T.format.encoding)
    {
        case toCsvReader::Utf16LE:
            bytes = QStringEncoder(QStringConverter::Utf16LE, QStringConverter::Flag::Stateless).encode(text);
            break;
        case toCsvReader::Utf16BE:
            bytes = QStringEncoder(QStringConverter::Utf16BE, QStringConverter::Flag::Stateless).encode(text);
            break;
        case toCsvReader::Windows1252:
            // the caller saw to it that every value fits (asWritten)
            bytes.reserve(text.size());
            for (const QChar c : text)
            {
                const int byte = byte1252(c.unicode());
                bytes.append(byte < 0 ? '?' : char(byte));
            }
            break;
        default:
            bytes = text.toUtf8();
            break;
    }
    if (File.write(bytes) != bytes.size())
        Failed = QCoreApplication::translate("toImportCopy", "The file %1 could not be written: %2").arg(Name, File.errorString());
}

void toImportCopy::headings(const QStringList &names)
{
    if (!Workbook)
    {
        QStringList fields;
        for (const QString &name : names)
            fields << field(toImportValue::ofText(name));
        // a heading of no text is an empty field, not ""
        for (int i = 0; i < fields.size(); ++i)
            if (names.at(i).isEmpty())
                fields[i].clear();
        line(fields);
        ++Line;
        return;
    }
#ifdef TORA_HAVE_XLSXWRITER
    if (!B)
        return;
    for (int i = 0; i < names.size(); ++i)
        if (!names.at(i).isEmpty())
            worksheet_write_string(B->sheet, lxw_row_t(Line), lxw_col_t(i), names.at(i).left(32767).toUtf8().constData(), B->bold);
    worksheet_freeze_panes(B->sheet, 1, 0);
    ++Line;
#endif
}

void toImportCopy::row(const QList<toImportValue> &values)
{
    ++Rows;
    if (!Workbook)
    {
        QStringList fields;
        for (const toImportValue &value : values)
            fields << field(value);
        line(fields);
        ++Line;
        return;
    }
#ifdef TORA_HAVE_XLSXWRITER
    if (!B)
        return;
    if (Line >= 1048576)
    {
        if (Failed.isEmpty())
            Failed = QCoreApplication::translate("toImportCopy", "A sheet holds 1,048,576 rows; the copy is longer: save it as a text file");
        return;
    }
    const lxw_row_t r = lxw_row_t(Line);
    // The copy is what went into the table, or it is not written: a row a
    // sheet cannot hold whole ends the copy and says so, it is not cut short
    if (values.size() > 16384)
    {
        if (Failed.isEmpty())
            Failed = QCoreApplication::translate("toImportCopy", "A sheet holds 16,384 columns; the copy has more: save it as a text file");
        return;
    }
    for (int i = 0; i < values.size(); ++i)
    {
        const toImportValue &value = values.at(i);
        const lxw_col_t c = lxw_col_t(i);
        const auto text = [&](const QString &whole)
        {
            bool held = whole.size() <= 32767;
            for (const QChar ch : whole)
                if (ch.unicode() < 0x20 && ch != QLatin1Char('\t') && ch != QLatin1Char('\n') && ch != QLatin1Char('\r'))
                    held = false;
            if (held)
                worksheet_write_string(B->sheet, r, c, whole.toUtf8().constData(), nullptr);
            else if (Failed.isEmpty())
                Failed = whole.size() > 32767
                    ? QCoreApplication::translate("toImportCopy", "A cell of a sheet holds 32,767 characters; row %1 of the copy has a text of %2: save it as a text file")
                      .arg(Line + 1).arg(whole.size())
                    : QCoreApplication::translate("toImportCopy", "Row %1 of the copy has a text with a control character, which a sheet cannot hold: save it as a text file")
                      .arg(Line + 1);
        };
        const auto when = [&](const QDate &date, const QTime &time)
        {
            lxw_datetime d = {};
            d.year = date.isValid() ? date.year() : 0;
            d.month = date.isValid() ? date.month() : 0;
            d.day = date.isValid() ? date.day() : 0;
            d.hour = time.isValid() ? time.hour() : 0;
            d.min = time.isValid() ? time.minute() : 0;
            d.sec = time.isValid() ? time.second() + time.msec() / 1000.0 : 0;
            return d;
        };
        switch (value.kind)
        {
            case toImportValue::Empty:
                break;
            case toImportValue::Boolean:
                worksheet_write_boolean(B->sheet, r, c, value.truth ? 1 : 0, nullptr);
                break;
            case toImportValue::Number:
            {
                // a number a sheet keeps exactly; any other stays the text it is
                static const QRegularExpression plain(QStringLiteral("^-?(0|[1-9][0-9]*)(\\.[0-9]+)?$"));
                QString digits = value.text;
                digits.remove(QLatin1Char('-')).remove(QLatin1Char('.'));
                bool ok = false;
                const double number = value.text.toDouble(&ok);
                if (ok && plain.match(value.text).hasMatch() && digits.size() <= 15)
                    worksheet_write_number(B->sheet, r, c, number, nullptr);
                else
                    text(value.text);
                break;
            }
            case toImportValue::Date:
            {
                // the sheet's dates start in 1900
                lxw_datetime d = when(value.date, QTime());
                if (value.date.year() >= 1900)
                    worksheet_write_datetime(B->sheet, r, c, &d, B->date);
                else
                    worksheet_write_string(B->sheet, r, c, value.date.toString(Qt::ISODate).toUtf8().constData(), nullptr);
                break;
            }
            case toImportValue::Time:
            {
                lxw_datetime d = when(QDate(), value.time);
                worksheet_write_datetime(B->sheet, r, c, &d, B->time);
                break;
            }
            case toImportValue::DateTime:
            {
                lxw_datetime d = when(value.date, value.time);
                if (value.date.year() >= 1900)
                    worksheet_write_datetime(B->sheet, r, c, &d, B->dateTime);
                else
                    worksheet_write_string(B->sheet, r, c, (value.date.toString(Qt::ISODate) + QLatin1Char(' ')
                                           + value.time.toString(QStringLiteral("HH:mm:ss"))).toUtf8().constData(), nullptr);
                break;
            }
            default:
                // a text, and an error value of the sheet: as they are
                text(value.text);
                break;
        }
    }
    ++Line;
#endif
}

QString toImportCopy::close()
{
    QString problem = Failed;
    Failed.clear();
    if (File.isOpen())
    {
        if (!File.flush() && problem.isEmpty())
            problem = QCoreApplication::translate("toImportCopy", "The file %1 could not be written: %2").arg(Name, File.errorString());
        File.close();
        if (!problem.isEmpty())
            QFile::remove(Name);
    }
#ifdef TORA_HAVE_XLSXWRITER
    if (B)
    {
        const lxw_error error = workbook_close(B->book);
        B.reset();
        if (error != LXW_NO_ERROR && problem.isEmpty())
            problem = QCoreApplication::translate("toImportCopy", "The workbook %1 could not be written: %2").arg(Name, QString::fromUtf8(lxw_strerror(error)));
        if (!problem.isEmpty())
            QFile::remove(Name);
    }
#endif
    return problem;
}
