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
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QList>
#include <QtCore/QRegularExpression>

#ifdef TORA_HAVE_XLSXWRITER
#include <xlsxwriter.h>
#endif

bool toXlsxWriter::available()
{
#ifdef TORA_HAVE_XLSXWRITER
    return true;
#else
    return false;
#endif
}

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
                            QString *notes)
{
    if (notes)
        notes->clear();
#ifndef TORA_HAVE_XLSXWRITER
    Q_UNUSED(file);
    Q_UNUSED(settings);
    Q_UNUSED(model);
    Q_UNUSED(sheetName);
    Q_UNUSED(notes);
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
    if (!chosenRows)
        for (int row = 0; row < model->rowCount(); ++row)
            rows << row;
    // nor what the grid hides (the keys of the Data tab), as the other formats
    columns.removeIf([&settings](int column) { return settings.hiddenColumns.contains(column); });
    // "Include Row Numbers": the grid's first column, as the other formats write it
    if (settings.rowsHeader && model->columnCount() > 0)
        columns << 0;
    std::sort(columns.begin(), columns.end());
    std::sort(rows.begin(), rows.end());
    if (columns.isEmpty())
        return QCoreApplication::translate("toXlsxWriter", "There is no column to export");
    // the limits of a sheet
    if (rows.size() > 1048575 || columns.size() > 16384)
        return QCoreApplication::translate("toXlsxWriter", "A sheet holds 1,048,575 rows and 16,384 columns; this result is larger");

    lxw_workbook_options options = {};
    options.constant_memory = LXW_TRUE;   // row by row: a large result is not held twice
#ifdef Q_OS_WIN
    // libxlsxwriter takes the name as UTF-8 there (and opens it with _wfopen),
    // not in the code page of the system, which cannot hold every name
    const QByteArray name8 = QDir::toNativeSeparators(file).toUtf8();
#else
    const QByteArray name8 = QFile::encodeName(file);
#endif
    lxw_workbook *book = workbook_new_opt(name8.constData(), &options);
    if (!book)
        return QCoreApplication::translate("toXlsxWriter", "The workbook could not be started");
    // a sheet's name: at most 31 characters, none of []:*?/\ .
    QString name = sheetName.isEmpty() ? QString("Result") : sheetName;
    name.replace(QRegularExpression("[\\[\\]:*?/\\\\]"), "_");
    lxw_worksheet *sheet = workbook_add_worksheet(book, name.left(31).toUtf8().constData());
    if (!sheet)
    {
        workbook_close(book);
        return QCoreApplication::translate("toXlsxWriter", "The sheet could not be made");
    }
    lxw_format *bold = workbook_add_format(book);
    format_set_bold(bold);

    // The columns as wide as what they hold, by the headings and the first
    // rows: written row by row, the widths have to be set before the rows.
    for (int i = 0; i < columns.size(); ++i)
    {
        int width = settings.columnsHeader ? int(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString().size()) + 2 : 6;
        for (int n = 0; n < rows.size() && n < 500; ++n)
            width = qMax(width, int(model->data(model->index(rows.at(n), columns.at(i)), Qt::DisplayRole).toString().section('\n', 0, 0).size()) + 2);
        worksheet_set_column(sheet, lxw_col_t(i), lxw_col_t(i), qBound(6, width, 60), nullptr);
    }

    // what had to change to fit a sheet: how many cells, and the first of them
    int strippedCells = 0, cutCells = 0;
    QString firstStripped, firstCut;
    const auto place = [&](lxw_row_t line, int i)
    {
        return QCoreApplication::translate("toXlsxWriter", "row %1, column %2").arg(line + 1)
               .arg(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString());
    };
    const auto text = [&](const QString &value, lxw_row_t line, int i)
    {
        bool stripped = false, cut = false;
        const QString fitted = cellText(value, &stripped, &cut);
        if (stripped && !strippedCells++)
            firstStripped = place(line, i);
        if (cut && !cutCells++)
            firstCut = place(line, i);
        return fitted.toUtf8();
    };

    lxw_row_t line = 0;
    if (settings.columnsHeader)
    {
        for (int i = 0; i < columns.size(); ++i)
            worksheet_write_string(sheet, line, lxw_col_t(i),
                                   text(model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString(), line, i).constData(), bold);
        worksheet_freeze_panes(sheet, 1, 0);
        ++line;
    }
    // The value of a cell, as the SQL export takes it: binary data as
    // hexadecimal, as the grid shows it (a cell holds at most 16,383 bytes
    // so), a LOB's own text (the grid's EditRole is the memo editor's text,
    // which describes the LOB first). "plain": a text that may be a number.
    const auto valueOf = [&](const QModelIndex &index, bool &plain) -> QString
    {
        plain = false;
        const QVariant raw = model->data(index, Qt::UserRole);
        if (raw.typeId() == QMetaType::QByteArray)
            return QString::fromLatin1(raw.toByteArray().left(16384).toHex().toUpper());
        if (raw.canConvert<toQValue::complexType *>() && raw.value<toQValue::complexType *>())
        {
            const toQValue::complexType *lob = raw.value<toQValue::complexType *>();
            if (!lob->isBinary())
                return lob->userData();
            QByteArray bytes;
            try
            {
                while (bytes.size() <= 16383)
                {
                    const QByteArray piece = lob->read(unsigned(bytes.size()));
                    if (piece.isEmpty())
                        break;
                    bytes += piece;
                }
            }
            catch (...)
            {
                return QCoreApplication::translate("toXlsxWriter", "(could not be read)");
            }
            return QString::fromLatin1(bytes.left(16384).toHex().toUpper());
        }
        plain = true;
        // the number of a row is what the grid shows in its first column
        // (its value to edit is empty: the column was written blank)
        return model->data(index, index.column() == 0 ? Qt::DisplayRole : Qt::EditRole).toString();
    };

    for (int row : std::as_const(rows))
    {
        for (int i = 0; i < columns.size(); ++i)
        {
            bool plain = false;
            const QString value = valueOf(model->index(row, columns.at(i)), plain);
            if (value.isEmpty())
                continue;   // a null, or nothing: an empty cell
            if (plain && isNumber(value))
                worksheet_write_number(sheet, line, lxw_col_t(i), value.toDouble(), nullptr);
            else
                worksheet_write_string(sheet, line, lxw_col_t(i), text(value, line, i).constData(), nullptr);
        }
        ++line;
    }
    const lxw_error problem = workbook_close(book);
    if (problem != LXW_NO_ERROR)
        return QCoreApplication::translate("toXlsxWriter", "The workbook could not be written: %1").arg(QString::fromUtf8(lxw_strerror(problem)));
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
        *notes = said.join(' ');
    }
    return QString();
#endif
}
