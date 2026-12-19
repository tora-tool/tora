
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

#pragma once

#include "core/toconfenum.h"
#include "core/toexportsettings.h"

#include "core/toexportsink.h"

#include <QtCore/QString>
#include <QtCore/QModelIndexList>
#include <QtCore/QVector>

class toListView;
class toResultModel;

namespace ToConfiguration
{
    class Exporter : public ConfigContext
    {
            Q_OBJECT;
        public:
            Exporter() : ConfigContext("Exporter", ENUM_REF(Exporter,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                CsvDelimiter = 13000
                , CsvSeparator
            };
            Q_ENUM(OptionTypeEnum)
            virtual QVariant defaultValue(int) const;
    };
};

class toListViewFormatter
{
public:
	toListViewFormatter();
	virtual ~toListViewFormatter();
	/** The whole text in one string (the clipboard, small exports). */
	QString getFormattedString(toExportSettings &settings, const QAbstractItemModel * model);
	/** The text given to the sink piece by piece: the headings, then each
	 *  row. False when the sink refused a piece (Cancel, a failure). */
	virtual bool write(toExportSettings &settings, const QAbstractItemModel * model, toExportSink &sink) = 0;

protected:
	/** What output holds goes to the sink, and output is emptied. */
	static bool flush(toExportSink &sink, QString &output);
	virtual void endLine(QString &output);
	// build a vector of selected rows for easy searching
	virtual QVector<int> selectedRows(const QModelIndexList &selected);
	virtual QVector<int> selectedColumns(const QModelIndexList &selected);
};
