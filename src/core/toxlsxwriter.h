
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

#pragma once

#include <QtCore/QString>

class QAbstractItemModel;
class toExportSettings;

/** A grid of results as an Excel workbook (.xlsx), written with
 * libxlsxwriter where TOra was built with it: the headings bold and kept in
 * sight, numbers as numbers, a null as an empty cell, the columns as wide
 * as what they hold. The first column of the model is the number of the
 * row and is left out.
 */
namespace toXlsxWriter
{
    /** Whether this TOra can write workbooks */
    bool available();

    /** Write the rows and columns the settings ask for. @return empty, or why not */
    QString write(const QString &file, const toExportSettings &settings, const QAbstractItemModel *model, const QString &sheetName = QString());
}
