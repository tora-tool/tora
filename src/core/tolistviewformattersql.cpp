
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

//
// C++ Implementation: toListViewFormatterSQL
//

#include "core/tolistviewformattersql.h"
#include "core/toconnectionregistry.h"
#include "core/toconnectiontraits.h"
#include "core/toconfiguration.h"
#include "core/toconfiguration.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"
#include "core/toeditorconfiguration.h"
#include "core/utils.h"
#include "core/tosqlliteral.h"
#include "core/toqvalue.h"
#include "widgets/toresultmodel.h"
#include "widgets/toresultstoremodel.h"

namespace
{
    toListViewFormatter* createSQL()
    {
        return new toListViewFormatterSQL();
    }
    const bool registered = toListViewFormatterFactory::Instance().Register( toListViewFormatterIdentifier::SQL, createSQL );
}


toListViewFormatterSQL::toListViewFormatterSQL() : toListViewFormatter()
{}

toListViewFormatterSQL::~toListViewFormatterSQL()
{}


bool toListViewFormatterSQL::write(toExportSettings &settings, const QAbstractItemModel * model, toExportSink &sink)
{
    using namespace ToConfiguration;

    toConnection &conn = toConnectionRegistrySing::Instance().currentConnection();

    int     columns   = model->columnCount();
    int     rows      = model->rowCount();

    QVector<int> rlist = selectedRows(settings.selected);
    QVector<int> clist = selectedColumns(settings.selected);

    QString sql;
    QString objectName;
    QString columnNames;
    QString output;

    // the model of a result grid says what type each column is: without it
    // a value cannot be written as SQL
    toResultModel::HeaderList hdr;
    if (const toResultModel *resultModel = qobject_cast<const toResultModel*>(model))
        hdr = resultModel->headers();
    else if (const toResultStoreModel *storeModel = qobject_cast<const toResultStoreModel*>(model))
        hdr = storeModel->headers();
    else
    {
        output = "-- cannot access data result. Maybe it's not a SQL export";
        return flush(sink, output);
    }

    const toConnectionTraits &traits = conn.getTraits();
    toSqlLiteral::Dialect dialect = toSqlLiteral::Other;
    if (conn.providerIs("Oracle"))
        dialect = toSqlLiteral::Oracle;
    else if (conn.providerIs("QMYSQL"))
        dialect = toSqlLiteral::MySql;
    else if (conn.providerIs("QPSQL"))
        dialect = toSqlLiteral::PostgreSql;
    toSqlLiteral::Formats formats;
    formats.date = traits.sessionFormat(toConnectionTraits::DateFormat);
    formats.timestamp = traits.sessionFormat(toConnectionTraits::TimestampFormat);
    formats.timestampTz = traits.sessionFormat(toConnectionTraits::TimestampTzFormat);

    if (toConfigurationNewSingle::Instance().option(Editor::KeywordUpperBool).toBool())
        sql = "INSERT INTO %1%2 VALUES (%3);";
    else
        sql = "insert into %1%2 values (%3);";

    if (!settings.objectName.isEmpty())
    {
        if (!settings.owner.isEmpty())
            objectName = traits.quote(settings.owner) + "." + traits.quote(settings.objectName);
        else
            objectName = traits.quote(settings.objectName);
    }
    else
    {
        // If name of object is unknown (which shouldn't be the case)
        // fall back to "general" name for object.
        objectName = "tablename";
    }

    if (settings.columnsHeader)
    {
        columnNames += " (";
        for (int j = 1; j < columns; j++)
        {
            if (settings.columnsExport == toExportSettings::ColumnsSelected && !clist.contains(j))
                continue;
            if (settings.hiddenColumns.contains(j))
                continue;
            // the name as the database has it, quoted where it has to be
            const QString name = j < hdr.size() ? hdr.at(j).name_orig : QString();
            columnNames += name.isEmpty()
                           ? model->headerData(j, Qt::Horizontal, Qt::DisplayRole).toString()
                           : traits.quote(name);
            columnNames += ", ";
        }
        columnNames = columnNames.left(columnNames.length() - 2) + ")";
    }

    // SQL*Plus and Toad ask for a value at every "&" in a text, and
    // SQL*Plus ends a statement at a blank line, inside a text too
    if (dialect == toSqlLiteral::Oracle)
    {
        output = "SET DEFINE OFF;";
        endLine(output);
        output += "SET SQLBLANKLINES ON;";
        endLine(output);
    }
    if (!flush(sink, output))
        return false;

    QModelIndex mi;
    for (int row = 0; row < rows; row++)
    {
        if (settings.rowsExport == toExportSettings::RowsSelected && !rlist.contains(row))
            continue;

        QString values;
        for (int i = 1; i < columns; i++)
        {
            if (settings.columnsExport == toExportSettings::ColumnsSelected && !clist.contains(i))
                continue;
            if (settings.hiddenColumns.contains(i))
                continue;
//             if (!settings.rowsHeader && i == 0)
//                 continue;

            mi = model->index(row, i);
            // the value itself, not the text the grid shows for it
            const QVariant currVal(model->data(mi, Qt::UserRole));

            if (currVal.canConvert<toQValue::complexType*>() && currVal.value<toQValue::complexType*>())
            {
                // a LOB: read whole
                toQValue::complexType *lob = currVal.value<toQValue::complexType*>();
                if (lob->isBinary())
                {
                    // no more is read than a literal can hold
                    const qsizetype most = dialect == toSqlLiteral::Oracle ? 2000 : -1;
                    QByteArray bytes;
                    bool whole = true;
                    try
                    {
                        while (most < 0 || bytes.size() <= most)
                        {
                            const QByteArray piece = lob->read(bytes.size());
                            if (piece.isEmpty())
                                break;
                            bytes += piece;
                        }
                    }
                    catch (...)
                    {
                        whole = false;
                    }
                    if (!whole && settings.notWritten.isEmpty())
                        settings.notWritten = QString::fromLatin1("row %1, column %2: a LOB that could not be read")
                                              .arg(row + 1).arg(model->headerData(i, Qt::Horizontal).toString());
                    else if (whole && most >= 0 && bytes.size() > most && settings.notWritten.isEmpty())
                        settings.notWritten = QString::fromLatin1("row %1, column %2: a LOB of more than %3 bytes, more than a literal can hold")
                                              .arg(row + 1).arg(model->headerData(i, Qt::Horizontal).toString()).arg(most);
                    if (!whole)
                        values += QString::fromLatin1("NULL /* a LOB that could not be read, not exported */");
                    else if (most >= 0 && bytes.size() > most)
                        values += QString::fromLatin1("NULL /* a LOB of more than %1 bytes: more than a literal can hold, not exported */").arg(most);
                    else
                        values += toSqlLiteral::binary(dialect, bytes);
                }
                else if (!lob->readable())
                    values += toSqlLiteral::longText(dialect, lob->userData());
                else
                {
                    // its text and whether all of it came are two answers:
                    // a value may itself hold the words of a failure
                    QByteArray bytes;
                    QString why;
                    if (lob->readWhole(bytes, why))
                        values += toSqlLiteral::longText(dialect, QString::fromUtf8(bytes));
                    else
                    {
                        if (settings.notWritten.isEmpty())
                            settings.notWritten = QString::fromLatin1("row %1, column %2: a LOB that could not be read%3")
                                                  .arg(row + 1).arg(model->headerData(i, Qt::Horizontal).toString(),
                                                       why.simplified().isEmpty() ? QString() : QString::fromLatin1(" (%1)").arg(why.simplified()));
                        values += QString::fromLatin1("NULL /* a LOB that could not be read, not exported */");
                    }
                }
            }
            else
            {
                const QString literal = toSqlLiteral::value(dialect, i < hdr.size() ? hdr.at(i).datatype : QString(), currVal, formats);
                // Oracle: a RAW literal holds at most 2,000 bytes
                if (literal.startsWith(QLatin1String("NULL /*")) && settings.notWritten.isEmpty())
                    settings.notWritten = QString::fromLatin1("row %1, column %2: %3")
                                          .arg(row + 1).arg(model->headerData(i, Qt::Horizontal).toString(),
                                               literal.mid(8).chopped(3).trimmed());
                values += literal;
            }

            values += ", ";
        }
        values = values.left(values.length() - 2);
        // in one step: a "%1" inside a value is not a place to fill
        QString line(sql.arg(objectName, columnNames, values));
        endLine(line);
        output += line;
        if (!flush(sink, output))
            return false;
    }

    return true;
}
