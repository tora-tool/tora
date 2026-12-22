// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toxlsxwriter.h"
#include "core/toexportsettings.h"
#include "core/toqvalue.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QCoreApplication>
#include <QtCore/QDate>
#include <QtCore/QTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QUuid>
#include <QtCore/QList>
#include <QtCore/QRegularExpression>

#ifdef TORA_HAVE_XLSXWRITER
#include <xlsxwriter.h>

#include "core/tozipreader.h"

#include <QtCore/QXmlStreamReader>

#include <filesystem>
#include <limits>
#include <memory>
#endif

bool toXlsxWriter::available()
{
#ifdef TORA_HAVE_XLSXWRITER
    return true;
#else
    return false;
#endif
}

#ifdef TORA_HAVE_XLSXWRITER
namespace
{
    // A value of a date or timestamp column written in the ISO form, as a
    // moment a sheet holds: from 1900 on, to the millisecond, without a zone.
    // Anything else stays the text the grid shows.
    bool asMoment(const QString &type, const QString &text, lxw_datetime &when, bool &withTime, bool &withFraction)
    {
        const QString kind = type.toUpper();
        if (!(kind.startsWith(QLatin1String("DATE")) || kind.startsWith(QLatin1String("TIMESTAMP")))
                || kind.contains(QLatin1String("TZ")) || kind.contains(QLatin1String("ZONE")))
            return false;
        static const QRegularExpression shape(QStringLiteral("^(\\d{4})-(\\d{2})-(\\d{2})(?:[ T](\\d{2}):(\\d{2}):(\\d{2})(?:\\.(\\d{1,3}))?)?$"));
        const QRegularExpressionMatch m = shape.match(text);
        if (!m.hasMatch())
            return false;
        const QDate date(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());
        withTime = !m.captured(4).isEmpty();
        withFraction = !m.captured(7).isEmpty();
        const QTime time = withTime ? QTime(m.captured(4).toInt(), m.captured(5).toInt(), m.captured(6).toInt()) : QTime(0, 0);
        // before March 1900 a sheet counts a day that never was
        if (!date.isValid() || !time.isValid() || date < QDate(1900, 3, 1))
            return false;
        when = {};
        when.year = date.year();
        when.month = date.month();
        when.day = date.day();
        when.hour = time.hour();
        when.min = time.minute();
        when.sec = time.second() + (withFraction ? m.captured(7).leftJustified(3, '0').toInt() / 1000.0 : 0.0);
        return true;
    }
}
#endif

bool toXlsxWriter::isNumber(const QString &text)
{
    static const QRegularExpression number("^-?(0|[1-9][0-9]*)(\\.[0-9]+)?$");
    QString digits = text;
    digits.remove('-').remove('.');
    return !digits.isEmpty() && digits.size() <= 15 && number.match(text).hasMatch();
}

QString toXlsxWriter::cellText(const QString &text, bool *stripped, bool *cut)
{
    QString out;
    out.reserve(text.size());
    bool left = false;
    for (const QChar c : text)
    {
        // what XML 1.0 cannot carry; libxlsxwriter writes them as _xHHHH_,
        // which Excel turns back into the invisible character
        const ushort u = c.unicode();
        if ((u < 0x20 && u != '\t' && u != '\n' && u != '\r') || u == 0xFFFE || u == 0xFFFF)
        {
            left = true;
            continue;
        }
        out += c;
    }
    bool shortened = false;
    if (out.size() > 32767)
    {
        // a cell holds 32,767 characters; a pair of surrogates is not split
        int end = 32767;
        if (out.at(end - 1).isHighSurrogate())
            --end;
        out.truncate(end);
        shortened = true;
    }
    if (stripped)
        *stripped = left;
    if (cut)
        *cut = shortened;
    return out;
}

QString toXlsxWriter::write(const QString &file, const toExportSettings &settings, const QAbstractItemModel *model, const QString &sheetName,
                            QString *notes, const std::function<QString(bool last)> &check, bool exact)
{
    if (notes)
        notes->clear();
#ifndef TORA_HAVE_XLSXWRITER
    Q_UNUSED(file);
    Q_UNUSED(settings);
    Q_UNUSED(model);
    Q_UNUSED(sheetName);
    Q_UNUSED(notes);
    Q_UNUSED(check);
    Q_UNUSED(exact);
    return QCoreApplication::translate("toXlsxWriter", "This TOra was built without libxlsxwriter and cannot write Excel workbooks");
#else
    if (!model)
        return QCoreApplication::translate("toXlsxWriter", "There is nothing to export");

    // which rows and columns: as the other formats take them from the settings
    QList<int> columns, rows;
    const bool chosenColumns = settings.columnsExport == toExportSettings::ColumnsSelected;
    const bool chosenRows = settings.rowsExport == toExportSettings::RowsSelected;
    for (const QModelIndex &index : settings.selected)
    {
        if (chosenColumns && index.column() > 0 && !columns.contains(index.column()))
            columns << index.column();
        if (chosenRows && !rows.contains(index.row()))
            rows << index.row();
    }
    if (!chosenColumns)
        for (int column = 1; column < model->columnCount(); ++column)
            columns << column;
    // all rows are taken as a range: the list of them is not made
    const int rowsAll = chosenRows ? 0 : model->rowCount();
    // nor what the grid hides (the keys of the Data tab), as the other formats
    columns.removeIf([&settings](int column) { return settings.hiddenColumns.contains(column); });
    // "Include Row Numbers": the grid's first column, as the other formats write it
    if (settings.rowsHeader && model->columnCount() > 0)
        columns << 0;
    std::sort(columns.begin(), columns.end());
    std::sort(rows.begin(), rows.end());
    const qsizetype rowsWritten = chosenRows ? rows.size() : rowsAll;
    const auto rowAt = [&](qsizetype n) { return chosenRows ? rows.at(n) : int(n); };
    if (columns.isEmpty())
        return QCoreApplication::translate("toXlsxWriter", "There is no column to export");
    // the limits of a sheet
    if (rowsWritten > 1048575 || columns.size() > 16384)
        return QCoreApplication::translate("toXlsxWriter", "A sheet holds 1,048,575 rows and 16,384 columns; this result is larger");

    lxw_workbook_options options = {};
    options.constant_memory = LXW_TRUE;   // row by row: a large result is not held twice
    // Written beside the file and put in its place when the workbook is
    // complete: a workbook that was there stays until then.
    const QFileInfo target(file);
    const QString staged = target.absolutePath() + QLatin1String("/.") + target.fileName() + QLatin1Char('.')
                           + QUuid::createUuid().toString(QUuid::Id128).left(8) + QLatin1String(".part");
#ifdef Q_OS_WIN
    // libxlsxwriter takes the name as UTF-8 there (and opens it with _wfopen),
    // not in the code page of the system, which cannot hold every name
    const QByteArray name8 = QDir::toNativeSeparators(staged).toUtf8();
#else
    const QByteArray name8 = QFile::encodeName(staged);
#endif
    lxw_workbook *book = workbook_new_opt(name8.constData(), &options);
    if (!book)
    {
        QFile::remove(staged);
        return QCoreApplication::translate("toXlsxWriter", "The workbook could not be started");
    }
    // given up: nothing of it stays, and the file of that name is as it was
    const auto dropped = [&](const QString &why)
    {
        if (book)
            lxw_workbook_free(book);
        book = nullptr;
        QFile::remove(staged);
        return why;
    };
    // a sheet's name: at most 31 characters, none of []:*?/\ .
    QString name = sheetName.isEmpty() ? QString("Result") : sheetName;
    name.replace(QRegularExpression("[\\[\\]:*?/\\\\]"), "_");
    lxw_worksheet *sheet = workbook_add_worksheet(book, name.left(31).toUtf8().constData());
    if (!sheet)
        return dropped(QCoreApplication::translate("toXlsxWriter", "The sheet could not be made"));
    lxw_format *bold = workbook_add_format(book);
    format_set_bold(bold);
    lxw_format *dayFormat = workbook_add_format(book);
    format_set_num_format(dayFormat, "yyyy-mm-dd");
    lxw_format *momentFormat = workbook_add_format(book);
    format_set_num_format(momentFormat, "yyyy-mm-dd hh:mm:ss");
    lxw_format *exactFormat = workbook_add_format(book);
    format_set_num_format(exactFormat, "yyyy-mm-dd hh:mm:ss.000");
    // A row whose cells are all empty still has to be in the sheet: the
    // library writes no row without a cell, and leaves out a blank cell
    // without a format.
    lxw_format *blankFormat = workbook_add_format(book);

    // The columns as wide as what they hold, by the headings and the first
    // rows: written row by row, the widths have to be set before the rows.
    for (int i = 0; i < columns.size(); ++i)
    {
        int width = settings.columnsHeader ? int(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString().size()) + 2 : 6;
        for (qsizetype n = 0; n < rowsWritten && n < 500; ++n)
            width = qMax(width, int(model->data(model->index(rowAt(n), columns.at(i)), Qt::DisplayRole).toString().section('\n', 0, 0).size()) + 2);
        worksheet_set_column(sheet, lxw_col_t(i), lxw_col_t(i), qBound(6, width, 60), nullptr);
    }

    // what had to change to fit a sheet: how many cells, and the first of them
    int strippedCells = 0, cutCells = 0, cutBinary = 0;
    QString firstStripped, firstCut, firstBinary;
    const auto place = [&](lxw_row_t line, int i)
    {
        return QCoreApplication::translate("toXlsxWriter", "row %1, column %2").arg(line + 1)
               .arg(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString());
    };
    QString inexact;
    const auto text = [&](const QString &value, lxw_row_t line, int i)
    {
        bool stripped = false, cut = false;
        const QString fitted = cellText(value, &stripped, &cut);
        if (exact && inexact.isEmpty() && (stripped || cut))
            inexact = QCoreApplication::translate("toXlsxWriter", "The value in %1 %2: no workbook was written. A CSV file keeps every value whole.")
                      .arg(place(line, i), stripped ? QCoreApplication::translate("toXlsxWriter", "holds control characters, which a sheet cannot hold")
                           : QCoreApplication::translate("toXlsxWriter", "holds more than the 32,767 characters a cell holds"));
        if (stripped && !strippedCells++)
            firstStripped = place(line, i);
        if (cut && !cutCells++)
            firstCut = place(line, i);
        return fitted.toUtf8();
    };

    lxw_row_t line = 0;
    const auto refused = [&](lxw_error error, int i)
    {
        return QCoreApplication::translate("toXlsxWriter", "The workbook could not be written: %1 (%2)")
               .arg(QString::fromUtf8(lxw_strerror(error)), place(line, i));
    };
    if (settings.columnsHeader)
    {
        for (int i = 0; i < columns.size(); ++i)
        {
            const lxw_error error = worksheet_write_string(sheet, line, lxw_col_t(i),
                                    text(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString(), line, i).constData(), bold);
            if (error != LXW_NO_ERROR)
                return dropped(refused(error, i));
        }
        if (!inexact.isEmpty())
            return dropped(inexact);
        worksheet_freeze_panes(sheet, 1, 0);
        ++line;
    }
    // Export binary as hex (at most 16,383 bytes per cell) and use raw LOB text
    // without the EditRole description. Plain text may represent a number.
    // A LOB that cannot be read ends the export: its cell would hold the
    // error's text as if that were the data.
    QString unread;
    bool binaryCut = false;
    const auto valueOf = [&](const QModelIndex &index, bool &plain) -> QString
    {
        plain = false;
        binaryCut = false;
        const QVariant raw = model->data(index, Qt::UserRole);
        if (raw.typeId() == QMetaType::QByteArray)
        {
            binaryCut = raw.toByteArray().size() > 16383;
            return QString::fromLatin1(raw.toByteArray().left(16383).toHex().toUpper());
        }
        if (raw.canConvert<toQValue::complexType *>() && raw.value<toQValue::complexType *>())
        {
            const toQValue::complexType *lob = raw.value<toQValue::complexType *>();
            if (!lob->readable())
                return lob->userData();
            QByteArray bytes;
            QString why;
            if (!lob->isBinary())
            {
                if (!lob->readWhole(bytes, why))
                    unread = why.isEmpty() ? QStringLiteral("?") : why;
                return QString::fromUtf8(bytes);
            }
            try
            {
                quint64 position = 0;
                while (bytes.size() <= 16383)
                {
                    const QByteArray piece = lob->readNext(position);
                    if (piece.isEmpty())
                        break;
                    bytes += piece;
                }
            }
            catch (const QString &error)
            {
                unread = error.simplified();
            }
            catch (...)
            {
                unread = QStringLiteral("?");
            }
            binaryCut = bytes.size() > 16383;
            return QString::fromLatin1(bytes.left(16383).toHex().toUpper());
        }
        plain = true;
        // the number of a row is what the grid shows in its first column
        // (its value to edit is empty: the column was written blank)
        return model->data(index, index.column() == 0 ? Qt::DisplayRole : Qt::EditRole).toString();
    };

    for (qsizetype n = 0; n < rowsWritten; ++n)
    {
        const int row = rowAt(n);
        bool wrote = false;
        for (int i = 0; i < columns.size(); ++i)
        {
            bool plain = false;
            const QString value = valueOf(model->index(row, columns.at(i)), plain);
            if (binaryCut && !cutBinary++)
                firstBinary = place(line, i);
            if (exact && binaryCut)
                return dropped(QCoreApplication::translate("toXlsxWriter", "The value in %1 is binary of more than the 16,383 bytes a cell holds: no workbook was written. A CSV file keeps every value whole.")
                               .arg(place(line, i)));
            if (!unread.isEmpty())
                return dropped(QCoreApplication::translate("toXlsxWriter", "The value in %1 could not be read: %2. No workbook was written.")
                               .arg(place(line, i), unread == QLatin1String("?")
                                    ? QCoreApplication::translate("toXlsxWriter", "the database gave no reason") : unread));
            if (value.isEmpty())
                continue;   // a null, or nothing: an empty cell
            lxw_datetime when;
            bool withTime = false, withFraction = false;
            const bool moment = plain && asMoment(model->headerData(columns.at(i), Qt::Horizontal, Qt::UserRole).toString(), value,
                                                  when, withTime, withFraction);
            const lxw_error error = moment
                                    ? worksheet_write_datetime(sheet, line, lxw_col_t(i), &when,
                                                               withFraction ? exactFormat : withTime ? momentFormat : dayFormat)
                                    : plain && isNumber(value)
                                    ? worksheet_write_number(sheet, line, lxw_col_t(i), value.toDouble(), nullptr)
                                    : worksheet_write_string(sheet, line, lxw_col_t(i), text(value, line, i).constData(), nullptr);
            if (error != LXW_NO_ERROR)
                return dropped(refused(error, i));
            if (!inexact.isEmpty())
                return dropped(inexact);
            wrote = true;
        }
        if (!wrote && !columns.isEmpty())
        {
            const lxw_error error = worksheet_write_blank(sheet, line, 0, blankFormat);
            if (error != LXW_NO_ERROR)
                return dropped(refused(error, 0));
        }
        ++line;
        if (check)
        {
            const QString stop = check(false);
            if (!stop.isEmpty())
                return dropped(stop);
        }
    }
    const lxw_error problem = workbook_close(book);     // frees the workbook either way
    book = nullptr;
    if (problem != LXW_NO_ERROR)
        return dropped(QCoreApplication::translate("toXlsxWriter", "The workbook could not be written: %1").arg(QString::fromUtf8(lxw_strerror(problem))));
    // The library's word is not enough: where a disk fills, it leaves parts
    // out, or cuts them, and reports no error. Every part of what was
    // written has to be there whole and read as XML.
    {
        toZipReader made;
        QString lacks;
        if (!made.open(staged))
            lacks = made.error();
        else
        {
            for (const char *part : { "[Content_Types].xml", "xl/workbook.xml", "xl/worksheets/sheet1.xml", "xl/styles.xml" })
                if (lacks.isEmpty() && !made.find(QString::fromLatin1(part)))
                    lacks = QCoreApplication::translate("toXlsxWriter", "it lacks %1").arg(QString::fromLatin1(part));
            for (const toZipReader::Entry &entry : made.entries())
            {
                if (!lacks.isEmpty())
                    break;
                QString why;
                const std::unique_ptr<toZipPart> part = made.part(entry, std::numeric_limits<quint64>::max(), &why, true);
                if (!part)
                {
                    lacks = why.isEmpty() ? entry.name : why;
                    break;
                }
                QXmlStreamReader xml(part.get());
                while (!xml.atEnd())
                    xml.readNext();
                if (xml.hasError() || part->failed())
                    lacks = QCoreApplication::translate("toXlsxWriter", "%1 is not whole").arg(entry.name);
            }
        }
        if (!lacks.isEmpty())
            return dropped(QCoreApplication::translate("toXlsxWriter", "The workbook was not written whole (%1): is the disk full? No workbook was written.").arg(lacks));
    }
    // the last word before the workbook takes the file's place
    if (check)
    {
        const QString stop = check(true);
        if (!stop.isEmpty())
            return dropped(stop);
    }
    {
        std::error_code failed;
        std::filesystem::rename(std::filesystem::path(staged.toStdU16String()), std::filesystem::path(file.toStdU16String()), failed);
        if (failed)
            return dropped(QCoreApplication::translate("toXlsxWriter", "The workbook could not be put in its place: %1").arg(QString::fromStdString(failed.message())));
    }
    if (notes)
    {
        QStringList said;
        if (strippedCells == 1)
            said << QCoreApplication::translate("toXlsxWriter", "One cell held control characters, which a sheet cannot hold; they were left out (%1).").arg(firstStripped);
        else if (strippedCells)
            said << QCoreApplication::translate("toXlsxWriter", "%1 cells held control characters, which a sheet cannot hold; they were left out (the first: %2).")
                    .arg(strippedCells).arg(firstStripped);
        if (cutCells == 1)
            said << QCoreApplication::translate("toXlsxWriter", "One cell held more than the 32,767 characters a cell holds and was cut (%1).").arg(firstCut);
        else if (cutCells)
            said << QCoreApplication::translate("toXlsxWriter", "%1 cells held more than the 32,767 characters a cell holds and were cut (the first: %2).")
                    .arg(cutCells).arg(firstCut);
        if (cutBinary == 1)
            said << QCoreApplication::translate("toXlsxWriter", "One binary value was longer than the 16,383 bytes a cell holds as hexadecimal and was cut (%1).").arg(firstBinary);
        else if (cutBinary)
            said << QCoreApplication::translate("toXlsxWriter", "%1 binary values were longer than the 16,383 bytes a cell holds as hexadecimal and were cut (the first: %2).")
                    .arg(cutBinary).arg(firstBinary);
        *notes = said.join(' ');
    }
    return QString();
#endif
}
