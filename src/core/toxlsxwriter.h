// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
