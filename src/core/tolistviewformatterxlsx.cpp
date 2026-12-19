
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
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
#include "core/tolistviewformatterxlsx.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"

#include <QtCore/QVector>

#include <iostream>
#include "tools/toresultview.h"

namespace
{
    toListViewFormatter* createXLSX()
    {
        return new toListViewFormatterXLSX();
    }
    const bool registered = toListViewFormatterFactory::Instance().Register(toListViewFormatterIdentifier::XLSX, createXLSX);
}

toListViewFormatterXLSX::toListViewFormatterXLSX() : toListViewFormatter()
{
}

// A text as XML holds it. A character XML has no way to write (a control
// character other than tab and the line ends, half of a pair) is named in
// "refused", once, and left out.
static QString xmlText(const QString &text, const QString &where, QString &refused)
{
    QString kept;
    kept.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i)
    {
        const QChar c = text.at(i);
        const ushort u = c.unicode();
        bool fits = u >= 0x20 || u == 0x9 || u == 0xA || u == 0xD;
        if (u == 0xFFFE || u == 0xFFFF)
            fits = false;
        if (c.isHighSurrogate())
        {
            if (i + 1 < text.size() && text.at(i + 1).isLowSurrogate())
            {
                kept += c;
                kept += text.at(++i);
                continue;
            }
            fits = false;
        }
        else if (c.isLowSurrogate())
            fits = false;
        if (fits)
            kept += c;
        else if (refused.isEmpty())
            refused = QString::fromLatin1("%1: a character (code %2) that XML cannot hold").arg(where).arg(u);
    }
    return kept.toHtmlEscaped();
}

bool toListViewFormatterXLSX::write(toExportSettings &settings, const QAbstractItemModel * model, toExportSink &sink)
{
    // Thx to ClipView tool
    static QString const DOC_START(
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n"
    "<?mso-application progid=\"Excel.Sheet\"?>\r\n"
    "<Workbook xmlns=\"urn:schemas-microsoft-com:office:spreadsheet\"\r\n"
    " xmlns:o=\"urn:schemas-microsoft-com:office:office\"\r\n"
    " xmlns:x=\"urn:schemas-microsoft-com:office:excel\"\r\n"
    " xmlns:ss=\"urn:schemas-microsoft-com:office:spreadsheet\"\r\n"
    " xmlns:html=\"http://www.w3.org/TR/REC-html40\">\r\n"
    " <Worksheet ss:Name=\"Sheet1\">\r\n"
    "  <Table ss:ExpandedColumnCount=\"%1\" ss:ExpandedRowCount=\"%2\">\r\n"
    );
    static QString const ROW_START("   <Row>\r\n");
    static QString const ROW_LINE ("    <Cell><Data ss:Type=\"%1\">%2</Data></Cell>\r\n");
    static QString const ROW_END  ("   </Row>\r\n");
    static QString const DOC_END  (
    "  </Table>\r\n"
    " </Worksheet>\r\n"
    "</Workbook>\r\n"
    );

    int columns = model->columnCount();
    int rows    = model->rowCount();

    QString output;

    QVector<int> rlist = selectedRows(settings.selected);
    QVector<int> clist = selectedColumns(settings.selected);

    // the columns written: column 0, the row number, is left out of the rows
    int columnCount = 0;
    for (int column = 1; column < columns; column++)
        if (!settings.skips(column, clist))
            columnCount++;
    int rowCount    = settings.rowsExport    == toExportSettings::RowsSelected    ? rlist.size()   : rows;

    if (settings.columnsHeader)
        rowCount++;

    output += DOC_START.arg(columnCount).arg(rowCount);

    // write header data
    if (settings.columnsHeader)
    {
        output += ROW_START;
        // from column 1, as the rows: a spreadsheet numbers its rows itself
        for (int column = 1; column < columns; column++)
        {
            if (settings.skips(column, clist))
                continue;

            output += ROW_LINE.arg(QStringLiteral("String"),
                                   xmlText(model->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString(),
                                           QString::fromLatin1("the heading of column %1").arg(column), settings.notWritten));
        }
        output += ROW_END;
    }
    if (!flush(sink, output))
        return false;

    // write data
    for (int row = 0; row < rows; row++)
    {
        if (settings.rowsExport == toExportSettings::RowsSelected && !rlist.contains(row))
            continue;

        output += ROW_START;
        for (int column = 1; column < columns; column++)
        {
            if (settings.skips(column, clist))
                continue;

            QVariant data = model->data(model->index(row, column), column == 0 ? Qt::DisplayRole : Qt::EditRole);

            if (data.isNull())
                output += ROW_LINE.arg("String").arg("{null}");
            else if (toXlsxWriter::isNumber(data.toString()))
                output += ROW_LINE.arg("Number").arg(data.toString());
            else
                output += ROW_LINE.arg(QStringLiteral("String"),
                                       xmlText(data.toString(), QString::fromLatin1("row %1, column %2").arg(row + 1).arg(column),
                                               settings.notWritten));
        }
        output += ROW_END;
        if (!flush(sink, output))
            return false;
    }
    output += DOC_END;

    return flush(sink, output);
}
