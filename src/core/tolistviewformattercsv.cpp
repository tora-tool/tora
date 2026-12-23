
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

#include "core/toexportvalue.h"
#include "core/tolistviewformattercsv.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"

#include <QtCore/QRegularExpression>

#include <iostream>
#include <vector>
#include "tools/toresultview.h"

namespace
{
    toListViewFormatter* createCSV()
    {
        return new toListViewFormatterCSV();
    }
    const bool registered = toListViewFormatterFactory::Instance().Register(
                                toListViewFormatterIdentifier::CSV, createCSV);
}


toListViewFormatterCSV::toListViewFormatterCSV() : toListViewFormatter()
{
}

toListViewFormatterCSV::~toListViewFormatterCSV()
{
}

// The text delimiter inside a value is written twice, as readers of
// delimited files expect.
QString toListViewFormatterCSV::QuoteString(const QString &str, const QString &delimiter)
{
    QString t = str;
    if (!delimiter.isEmpty())
        t.replace(delimiter, delimiter + delimiter);
    return t;
}

bool toListViewFormatterCSV::write(toExportSettings &settings, const QAbstractItemModel * model, toExportSink &sink)
{
    int     columns   = model->columnCount();
    int     rows      = model->rowCount();
    QString separator = settings.separator;
    QString delimiter = settings.delimiter;

    QString output;
    QString indent;

    QVector<int> rlist = selectedRows(settings.selected);
    QVector<int> clist = selectedColumns(settings.selected);

    // to a file, for Excel: the mark makes the file UTF-8 (toTextFile::encode)
    if (settings.byteOrderMark)
        output += QChar(0xFEFF);

    if (settings.columnsHeader)
    {
        QString heading;
        for (int j = (settings.rowsHeader ? 0 : 1); j < columns; j++)
        {
            if (settings.skips(j, clist))
                continue;
            // put together, not formatted: a heading may hold "%1"
            heading += delimiter
                       + QuoteString(model->headerData(j, Qt::Horizontal, Qt::DisplayRole).toString(), delimiter)
                       + delimiter + separator;
        }
        if (heading.length() > 0)
            heading = heading.left(heading.length() - separator.length());
        output += heading;

        endLine(output);
    }
    if (!flush(sink, output))
        return false;

    QModelIndex mi;
    for (int row = 0; row < rows; row++)
    {
        if (settings.rowsExport == toExportSettings::RowsSelected && !rlist.contains(row))
            continue;

        QString line;
        for (int i = 0; i < columns; i++)
        {
            if (settings.skips(i, clist))
                continue;
            if (!settings.rowsHeader && i == 0)
                continue;

            mi = model->index(row, i);
            QString text = toExportValue::of(model, mi, settings.notWritten).toString();
            line += indent;

            line += delimiter + QuoteString(text, delimiter) + delimiter + separator;
        }

        line = line.left(line.length() - separator.length());
        output += line;
        endLine(output);
        if (!flush(sink, output))
            return false;
    }
    return true;
}
