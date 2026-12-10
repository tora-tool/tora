// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportscratchreader.h"

#include "core/toimportscratch.h"

#include <sqlite3.h>

toImportScratchReader::~toImportScratchReader()
{
    if (Rows)
        sqlite3_finalize(Rows);
    if (Db)
        sqlite3_close(Db);
}

bool toImportScratchReader::open(const QString &file, const QString &table)
{
    if (!toImportScratch::validId(table))
    {
        Error = QStringLiteral("\"%1\" is no table of the work copy").arg(table);
        return false;
    }
    Table = table;
    if (sqlite3_open_v2(file.toUtf8().constData(), &Db, SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK)
    {
        Error = QStringLiteral("The work copy cannot be read: %1").arg(Db ? QString::fromUtf8(sqlite3_errmsg(Db)) : QStringLiteral("no memory"));
        return false;
    }
    sqlite3_busy_timeout(Db, 5000);
    sqlite3_stmt *columns = nullptr;
    if (sqlite3_prepare_v2(Db, "SELECT id, heading FROM tora_columns WHERE tbl = ? ORDER BY ord", -1, &columns, nullptr) != SQLITE_OK)
    {
        Error = QStringLiteral("The work copy cannot be read: %1").arg(QString::fromUtf8(sqlite3_errmsg(Db)));
        return false;
    }
    const QByteArray name = "w_" + table.toUtf8();    // as toImportSteps keeps them
    sqlite3_bind_text(columns, 1, name.constData(), int(name.size()), SQLITE_TRANSIENT);
    while (sqlite3_step(columns) == SQLITE_ROW)
    {
        const QString id = QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(columns, 0)));
        // c<digits> and nothing else goes into the statement below
        bool number = false;
        id.mid(1).toInt(&number);
        if (!id.startsWith(QLatin1Char('c')) || !number)
            continue;
        Ids << id;
        Headings << QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(columns, 1)));
    }
    sqlite3_finalize(columns);
    if (Ids.isEmpty())
    {
        Error = QStringLiteral("The work copy has no table %1").arg(table);
        return false;
    }
    return true;
}

QList<toImportReader::Sheet> toImportScratchReader::sheets() const
{
    Sheet sheet;
    sheet.name = Table;
    return { sheet };
}

bool toImportScratchReader::select(int)
{
    if (!Db)
        return false;
    if (Rows)
        sqlite3_finalize(Rows);
    Rows = nullptr;
    QStringList list { QStringLiteral("_row") };
    for (const QString &id : std::as_const(Ids))
        list << id << QLatin1Char('k') + id.mid(1);
    const QByteArray sql = QStringLiteral("SELECT %1 FROM \"w_%2\" ORDER BY _row").arg(list.join(QLatin1Char(',')), Table).toUtf8();
    if (sqlite3_prepare_v2(Db, sql.constData(), -1, &Rows, nullptr) != SQLITE_OK)
    {
        Error = QStringLiteral("The work copy cannot be read: %1").arg(QString::fromUtf8(sqlite3_errmsg(Db)));
        Rows = nullptr;
        return false;
    }
    return true;
}

bool toImportScratchReader::next(toImportRow &row)
{
    if (!Rows)
        return false;
    const int state = sqlite3_step(Rows);
    if (state != SQLITE_ROW)
    {
        if (state != SQLITE_DONE)
            Error = QStringLiteral("The work copy cannot be read: %1").arg(QString::fromUtf8(sqlite3_errmsg(Db)));
        return false;
    }
    row = toImportRow();
    row.number = sqlite3_column_int64(Rows, 0);
    row.values.reserve(Ids.size());
    for (qsizetype c = 0; c < Ids.size(); ++c)
    {
        const int at = int(1 + 2 * c);
        toImportValue value;
        if (sqlite3_column_type(Rows, at) != SQLITE_NULL)
        {
            const QString text = QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(Rows, at)), sqlite3_column_bytes(Rows, at));
            const unsigned char *k = sqlite3_column_text(Rows, at + 1);
            const char kind = k ? char(*k) : 't';
            value.text = text;
            value.kind = toImportValue::Text;
            // the fixed forms the scratch database keeps (toImportScratch::fixedForm), back to what they stand for
            if (kind == 'n')
                value.kind = toImportValue::Number;
            else if (kind == 'e')
                value.kind = toImportValue::Error;
            else if (kind == 'b')
            {
                value.kind = toImportValue::Boolean;
                value.truth = text == QLatin1String("true");
            }
            else if (kind == 'd')
            {
                value.date = QDate::fromString(text, Qt::ISODate);
                if (value.date.isValid())
                    value.kind = toImportValue::Date;
            }
            else if (kind == 'i')
            {
                value.time = QTime::fromString(text, Qt::ISODateWithMs);
                if (value.time.isValid())
                    value.kind = toImportValue::Time;
            }
            else if (kind == 'm')
            {
                value.date = QDate::fromString(text.left(10), Qt::ISODate);
                value.time = QTime::fromString(text.mid(11), Qt::ISODateWithMs);
                if (value.date.isValid() && value.time.isValid())
                    value.kind = toImportValue::DateTime;
            }
        }
        row.values << value;
    }
    return true;
}
