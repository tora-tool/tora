
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/toxlsxwriter.h"
#include "core/tolistviewformatter.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QCoreApplication>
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

QString toXlsxWriter::write(const QString &file, const toExportSettings &settings, const QAbstractItemModel *model, const QString &sheetName)
{
#ifndef TORA_HAVE_XLSXWRITER
    Q_UNUSED(file);
    Q_UNUSED(settings);
    Q_UNUSED(model);
    Q_UNUSED(sheetName);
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
    std::sort(columns.begin(), columns.end());
    std::sort(rows.begin(), rows.end());
    if (columns.isEmpty())
        return QCoreApplication::translate("toXlsxWriter", "There is no column to export");
    // the limits of a sheet
    if (rows.size() > 1048575 || columns.size() > 16384)
        return QCoreApplication::translate("toXlsxWriter", "A sheet holds 1,048,575 rows and 16,384 columns; this result is larger");

    lxw_workbook_options options = {};
    options.constant_memory = LXW_TRUE;   // row by row: a large result is not held twice
    lxw_workbook *book = workbook_new_opt(QFile::encodeName(file).constData(), &options);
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
            width = qMax(width, int(model->data(model->index(rows.at(n), columns.at(i)), Qt::EditRole).toString().section('\n', 0, 0).size()) + 2);
        worksheet_set_column(sheet, lxw_col_t(i), lxw_col_t(i), qBound(6, width, 60), nullptr);
    }

    lxw_row_t line = 0;
    if (settings.columnsHeader)
    {
        for (int i = 0; i < columns.size(); ++i)
            worksheet_write_string(sheet, line, lxw_col_t(i),
                                   model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString().toUtf8().constData(), bold);
        worksheet_freeze_panes(sheet, 1, 0);
        ++line;
    }
    // a number is written as one when its text is one as it stands: no
    // leading zero or plus (an account number is a text), at most 15 digits
    static const QRegularExpression number("^-?(0|[1-9][0-9]*)(\\.[0-9]+)?$");
    for (int row : std::as_const(rows))
    {
        for (int i = 0; i < columns.size(); ++i)
        {
            const QVariant data = model->data(model->index(row, columns.at(i)), Qt::EditRole);
            const QString text = data.toString();
            if (!data.isValid() || text.isEmpty())
                continue;   // a null, or nothing: an empty cell
            QString digits = text;
            digits.remove('-').remove('.');
            if (digits.size() <= 15 && number.match(text).hasMatch())
                worksheet_write_number(sheet, line, lxw_col_t(i), text.toDouble(), nullptr);
            else
                // a cell holds 32,767 characters
                worksheet_write_string(sheet, line, lxw_col_t(i), text.left(32767).toUtf8().constData(), nullptr);
        }
        ++line;
    }
    const lxw_error problem = workbook_close(book);
    if (problem != LXW_NO_ERROR)
        return QCoreApplication::translate("toXlsxWriter", "The workbook could not be written: %1").arg(QString::fromUtf8(lxw_strerror(problem)));
    return QString();
#endif
}
