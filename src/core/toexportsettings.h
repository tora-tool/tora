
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

// toExportSettings, moved out of tolistviewformatter.h unchanged, so that
// code needing only the settings does not need TOra's configuration classes.
// Copyright (C) 2026 Mark Williams (the move)

#pragma once

#include <QtCore/QList>
#include <QtCore/QModelIndexList>
#include <QtCore/QString>
#include <QtCore/QVector>

namespace ToConfiguration
{
    class Exporter;   // the settings' defaults, in tolistviewformatter.h
}

/**
 * Class for storing settings for export.
 *
 */
class toExportSettings
{
    public:

        enum RowExport
        {
            RowsAll = 0,
            RowsDisplayed,
            RowsSelected
        };

        enum ColumnExport
        {
            ColumnsAll = 0,
            ColumnsSelected
        };

        RowExport    rowsExport;
        ColumnExport columnsExport;
        bool rowsHeader;
        bool columnsHeader;
        int  type;
        QString separator;
        QString delimiter;
        QString extension;
        QString owner; // owner (schema) of the object
        QString objectName; // name of object data of which is being exported
        // CSV to a file: the text starts with a byte order mark and the file
        // is written as UTF-8, which is how Excel knows it is UTF-8
        bool byteOrderMark = false;

        QModelIndexList selected;
        // columns the grid keeps out of sight (the Data tab's row keys:
        // ROWID, a copy of the primary key). Not part of an export
        QList<int> hiddenColumns;
        // set by a format for the first value it cannot write exactly; the
        // export is then refused
        QString notWritten;

        // a column that is not exported: left out of the selection, or hidden
        bool skips(int column, const QVector<int> &chosen) const
        {
            return (columnsExport == ColumnsSelected && !chosen.contains(column)) || hiddenColumns.contains(column);
        }

        toExportSettings(RowExport _rowsExport,
                         ColumnExport _columnsExport,
                         int _type,
                         bool _rowsHeader,
                         bool _columnsHeader,
                         const QString &_sep,
                         const QString &_del)
        {
            rowsExport = _rowsExport;
            columnsExport = _columnsExport;
            type = _type;
            rowsHeader = _rowsHeader;
            columnsHeader = _columnsHeader;
            separator = _sep;
            delimiter = _del;

            switch (type)
            {
                default:
                    extension = "*.txt";
                    break;
                case 2:
                    extension = "*.csv";
                    break;
                case 3:
                    extension = "*.html";
                    break;
                case 4:
                    extension = "*.sql";
                    break;
                case 5:
                    extension = "*.xml";
                    break;
                case 6:
                    extension = "*.xlsx";
                    break;
            };
        }

        bool requireSelection()
        {
            return (rowsExport == RowsSelected) || (columnsExport == ColumnsSelected);
        }
    private:
        static ToConfiguration::Exporter s_Exporter;
};
