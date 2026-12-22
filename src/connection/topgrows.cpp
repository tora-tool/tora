// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "connection/topgrows.h"

#include <QtCore/QDate>
#include <QtCore/QHash>

#include <libpq-fe.h>

#include <cstdlib>
#include <limits>

namespace
{
    // the command tag's first word: INSERT 0 5, UPDATE 3, DELETE 1, MERGE 2
    bool changes(PGresult *result)
    {
        const QByteArray tag = QByteArray(PQcmdStatus(result)).split(' ').value(0);
        return tag == "INSERT" || tag == "UPDATE" || tag == "DELETE" || tag == "MERGE";
    }

    // the types whose values Qt's driver turns into something other than text
    enum Oid : unsigned
    {
        BoolOid = 16,
        ByteaOid = 17,
        Int8Oid = 20,
        Int2Oid = 21,
        RegprocOid = 24,
        Int4Oid = 23,
        // what Qt calls its OID type is 2278 (void): an oid column comes as text
        QtOidOid = 2278,
        XidOid = 28,
        CidOid = 29,
        Float4Oid = 700,
        Float8Oid = 701,
        AbstimeOid = 702,
        ReltimeOid = 703,
        DateOid = 1082,
        NumericOid = 1700,
    };

    bool isWordCharacter(QChar ch)
    {
        const uint u = ch.unicode();
        return u - 'a' < 26 || u - 'A' < 26 || u - '0' < 10 || u == '_';
    }
}

toPgRows::toPgRows(PGconn *connection)
    : Connection(connection)
{
}

toPgRows::~toPgRows()
{
    finish();
}

QString toPgRows::positional(const QString &sql, QStringList *names)
{
    // as QSqlResultPrivate::namedToPositionalBinding does for PostgreSQL
    QString result;
    result.reserve(sql.size());
    QChar closing;
    int count = 0;
    const qsizetype n = sql.size();
    qsizetype i = 0;
    while (i < n)
    {
        const QChar ch = sql.at(i);
        if (!closing.isNull())
        {
            if (ch == closing)
                closing = QChar();
            result += ch;
            ++i;
            continue;
        }
        if (ch == QLatin1Char(':') && (i == 0 || sql.at(i - 1) != QLatin1Char(':')) && i + 1 < n && isWordCharacter(sql.at(i + 1)))
        {
            qsizetype end = i + 2;
            while (end < n && isWordCharacter(sql.at(end)))
                ++end;
            result += QStringLiteral("$%1").arg(++count);
            if (names)
                names->append(sql.mid(i, end - i));
            i = end;
            continue;
        }
        if (ch == QLatin1Char('\'') || ch == QLatin1Char('"') || ch == QLatin1Char('`'))
            closing = ch;
        result += ch;
        ++i;
    }
    return result;
}

bool toPgRows::send(const QString &sql, const QVector<QByteArray> &values, QString *problem, bool *refused)
{
    *refused = false;
    Names.clear();
    Types.clear();
    Lengths.clear();
    Precisions.clear();
    Read = 0;
    Described = false;
    Affected = 0;
    Changed = false;
    Message.clear();
    SqlState.clear();
    const QByteArray text = sql.toUtf8();
    int sent;
    if (values.isEmpty())
    {
        // as Qt sends a statement without binds: several in one text are allowed
        sent = PQsendQuery(Connection, text.constData());
    }
    else
    {
        QVector<const char *> pointers;
        pointers.reserve(values.size());
        for (const QByteArray &value : values)
            pointers.append(value.isNull() ? nullptr : value.constData());
        sent = PQsendQueryParams(Connection, text.constData(), int(values.size()), nullptr, pointers.constData(), nullptr, nullptr, 0);
    }
    if (!sent)
    {
        *problem = QString::fromUtf8(PQerrorMessage(Connection)).trimmed();
        if (problem->isEmpty())
            *problem = QStringLiteral("The statement could not be sent: the session is busy with another one.");
        return false;
    }
    Over = false;
    if (!PQsetSingleRowMode(Connection))
    {
        *refused = true;
        *problem = QStringLiteral("The rows could not be read one at a time.");
        return false;
    }
    return true;
}

void toPgRows::take(PGresult *result)
{
    if (Described)
        return;
    Described = true;
    const int fields = PQnfields(result);
    for (int i = 0; i < fields; ++i)
    {
        Names.append(QString::fromUtf8(PQfname(result, i)));
        const unsigned type = unsigned(PQftype(result, i));
        Types.append(type);
        // as QPSQLResult::record() works them out
        int length = PQfsize(result, i);
        int precision = PQfmod(result, i);
        constexpr int header = 4;
        switch (type)
        {
            case 1114:  // timestamp
            case 1184:  // timestamptz
                precision = 3;
                break;
            case NumericOid:
                if (precision != -1)
                {
                    length = precision >> 16;
                    precision = (precision - header) & 0xffff;
                }
                break;
            case 1560:  // bit
            case 1562:  // varbit
                length = precision;
                precision = -1;
                break;
            default:
                if (length == -1 && precision >= header)
                {
                    length = precision - header;
                    precision = -1;
                }
        }
        Lengths.append(length);
        Precisions.append(precision);
    }
}

toPgRows::Next toPgRows::next()
{
    if (Current)
    {
        PQclear(Current);
        Current = nullptr;
    }
    if (Over)
        return End;
    PGresult *result = PQgetResult(Connection);
    if (!result)
    {
        Over = true;
        return End;
    }
    switch (PQresultStatus(result))
    {
        case PGRES_SINGLE_TUPLE:
            take(result);
            Current = result;
            ++Read;
            return Row;
        case PGRES_TUPLES_OK:
            take(result);
            Affected = std::atoll(PQcmdTuples(result));
            Changed = changes(result);
            PQclear(result);
            finish();
            return End;
        case PGRES_COMMAND_OK:
        case PGRES_EMPTY_QUERY:
            Affected = std::atoll(PQcmdTuples(result));
            Changed = changes(result);
            PQclear(result);
            finish();
            return End;
        default:
            Message = QString::fromUtf8(PQresultErrorMessage(result)).trimmed();
            SqlState = QString::fromLatin1(PQresultErrorField(result, PG_DIAG_SQLSTATE));
            PQclear(result);
            finish();
            return Error;
    }
}

bool toPgRows::finish()
{
    if (Current)
    {
        PQclear(Current);
        Current = nullptr;
    }
    bool nothing = true;
    if (!Over)
    {
        while (PGresult *result = PQgetResult(Connection))
        {
            nothing = false;
            PQclear(result);
        }
        Over = true;
    }
    return nothing;
}

QVariant toPgRows::value(int column) const
{
    if (!Current || column < 0 || column >= Types.size())
        return QVariant();
    return convert(Types.at(column), PQgetvalue(Current, 0, column), PQgetlength(Current, 0, column), PQgetisnull(Current, 0, column));
}

QVariant toPgRows::convert(unsigned oid, const char *text, int length, bool null)
{
    if (null)
        return QVariant();
    const QByteArray bytes = QByteArray::fromRawData(text, length);
    switch (oid)
    {
        case BoolOid:
            return QVariant(length > 0 && text[0] == 't');
        case Int8Oid:
            if (length > 0 && text[0] == '-')
                return QVariant(bytes.toLongLong());
            return QVariant(bytes.toULongLong());
        case Int2Oid:
        case Int4Oid:
        case QtOidOid:
        case RegprocOid:
        case XidOid:
        case CidOid:
            return QVariant(std::atoi(QByteArray(text, length).constData()));
        case NumericOid:
            // exact, as the provider asks Qt for it (high precision)
            return QVariant(QString::fromLatin1(text, length));
        case Float4Oid:
        case Float8Oid:
        {
            bool ok = false;
            const double number = bytes.toDouble(&ok);
            if (ok)
                return QVariant(number);
            if (bytes.compare("NaN", Qt::CaseInsensitive) == 0)
                return QVariant(std::numeric_limits<double>::quiet_NaN());
            if (bytes.compare("Infinity", Qt::CaseInsensitive) == 0)
                return QVariant(std::numeric_limits<double>::infinity());
            if (bytes.compare("-Infinity", Qt::CaseInsensitive) == 0)
                return QVariant(-std::numeric_limits<double>::infinity());
            return QVariant();
        }
        case AbstimeOid:
        case ReltimeOid:
            return QVariant(QDate::fromString(QString::fromLatin1(text, length), Qt::ISODate));
        case DateOid:
        {
            // as the server sent it where Qt has no date for it: 'infinity', a year BC
            // (Qt reads the start of "0044-03-15 BC" as a date and drops the rest)
            const QDate date = length == 10 ? QDate::fromString(QString::fromLatin1(text, length), Qt::ISODate) : QDate();
            return date.isValid() ? QVariant(date) : QVariant(QString::fromUtf8(text, length));
        }
        case ByteaOid:
        {
            size_t size = 0;
            unsigned char *raw = PQunescapeBytea(reinterpret_cast<const unsigned char *>(QByteArray(text, length).constData()), &size);
            if (!raw)
                return QVariant(QByteArray());
            const QByteArray value(reinterpret_cast<const char *>(raw), qsizetype(size));
            PQfreemem(raw);
            return QVariant(value);
        }
        default:
            // text, and what the provider shows as the server sent it
            // (times, timestamps, uuid)
            return QVariant(QString::fromUtf8(text, length));
    }
}
