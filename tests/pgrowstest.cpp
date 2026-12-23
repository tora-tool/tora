// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Rows read through libpq give the values Qt's driver and the provider give
// today: every type of a fixture, NULLs, empty texts and values at their
// limits, with bind values and without, compared value by value. Needs a
// PostgreSQL login in TORA_TEST_PG_USER, _PASS and _DSN (host:port/database);
// skipped without one.

#include "connection/topgrows.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlError>
#include <QtSql/QSqlField>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>
#include <QtSql/QSqlResult>

#include <libpq-fe.h>

#include <cmath>
#include <cstdio>
#include <cstring>

static int failures = 0;

static void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", qPrintable(what));
        ++failures;
    }
}

static bool same(const QVariant &a, const QVariant &b)
{
    if (a.isValid() != b.isValid())
        return false;
    if (!a.isValid())
        return true;
    if (a.metaType() != b.metaType())
        return false;
    if (a.metaType().id() == QMetaType::Double)
    {
        const double x = a.toDouble(), y = b.toDouble();
        return std::memcmp(&x, &y, sizeof x) == 0 || (std::isnan(x) && std::isnan(y));
    }
    return a == b;
}

static QString show(const QVariant &v)
{
    return v.isValid() ? QStringLiteral("%1(%2)").arg(QString::fromLatin1(v.metaType().name()), v.toString().left(60)) : QStringLiteral("NULL");
}

// Expected values for the kept rows. Ordinary dates are QDates. For
// dates Qt cannot represent, compare with the original server text.
static QVector<QVariant> qtRow(QSqlQuery &query)
{
    QVector<QVariant> row;
    const QSqlRecord record = query.record();
    const PGresult *result = nullptr;
    const QVariant handle = query.result()->handle();
    if (handle.isValid())
        result = *static_cast<PGresult * const *>(handle.constData());
    for (int i = 0; i < record.count(); ++i)
    {
        QVariant value = query.value(i);
        if (query.isNull(i))
            value.clear();
        else
            switch (record.field(i).metaType().id())
            {
                case QMetaType::QDate:
                    if (result)
                    {
                        const QString text = QString::fromUtf8(PQgetvalue(result, PQntuples(result) == 1 ? 0 : query.at(), i));
                        if (text == "infinity" || text == "-infinity" || text.endsWith(" BC"))
                            value = text;
                    }
                    break;
                case QMetaType::QDateTime:
                case QMetaType::QTime:
                case QMetaType::QUuid:
                    if (result)
                        value = QString::fromUtf8(PQgetvalue(result, PQntuples(result) == 1 ? 0 : query.at(), i));
                    break;
                default:
                    break;
            }
        row.append(value);
    }
    return row;
}

static void compare(QSqlDatabase &db, const QString &what, const QString &sql, const QStringList &names, const QStringList &values)
{
    QSqlQuery query(db);
    query.setForwardOnly(true);
    query.setNumericalPrecisionPolicy(QSql::HighPrecision);
    bool ran;
    if (names.isEmpty())
        ran = query.exec(sql);
    else
    {
        ran = query.prepare(sql);
        for (int i = 0; i < names.size(); ++i)
            query.bindValue(names.at(i), values.at(i));
        ran = ran && query.exec();
    }
    check(ran, what + ": Qt's driver ran it: " + query.lastError().text());
    QVector<QVector<QVariant>> expected;
    while (ran && query.next())
        expected.append(qtRow(query));
    const QStringList headings = [&] { QStringList h; for (int i = 0; i < query.record().count(); ++i) h << query.record().fieldName(i); return h; }();
    QVector<int> lengths, precisions;
    for (int i = 0; i < query.record().count(); ++i)
    {
        lengths << query.record().field(i).length();
        precisions << query.record().field(i).precision();
    }
    // Qt's statement ended, as the provider ends it
    query = QSqlQuery();

    PGconn *conn = *static_cast<PGconn * const *>(db.driver()->handle().constData());
    toPgRows rows(conn);
    QStringList found;
    const QString positional = toPgRows::positional(sql, &found);
    QVector<QByteArray> sent;
    for (const QString &name : found)
    {
        const qsizetype at = names.lastIndexOf(name);
        check(at >= 0, what + ": a bind marker that is none: " + name);
        sent.append(at >= 0 ? values.at(at).toUtf8() : QByteArray());
    }
    QString problem;
    bool refused = false;
    check(rows.send(positional, sent, &problem, &refused), what + ": sent: " + problem);
    int row = 0;
    int wrong = 0;
    toPgRows::Next next;
    while ((next = rows.next()) == toPgRows::Row)
    {
        if (row >= expected.size())
        {
            ++row;
            continue;
        }
        for (int c = 0; c < rows.columns(); ++c)
            if (!same(rows.value(c), expected.at(row).value(c)) && ++wrong <= 5)
                check(false, QStringLiteral("%1: row %2 column %3 (%4): %5, Qt gives %6")
                      .arg(what).arg(row).arg(c).arg(rows.names().value(c), show(rows.value(c)), show(expected.at(row).value(c))));
        ++row;
    }
    check(next == toPgRows::End, what + ": ended without an error: " + rows.message());
    check(row == expected.size(), QStringLiteral("%1: %2 rows, Qt gives %3").arg(what).arg(row).arg(expected.size()));
    check(rows.names() == headings, what + ": the same column names");
    for (int c = 0; c < rows.columns() && c < lengths.size(); ++c)
        check(rows.lengthOf(c) == lengths.at(c) && rows.precisionOf(c) == precisions.at(c),
              QStringLiteral("%1: column %2 (%3) is %4,%5 long, Qt says %6,%7").arg(what).arg(c).arg(rows.names().value(c))
              .arg(rows.lengthOf(c)).arg(rows.precisionOf(c)).arg(lengths.at(c)).arg(precisions.at(c)));
    check(PQtransactionStatus(conn) != PQTRANS_ACTIVE, what + ": the session is free after the end");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString user = qEnvironmentVariable("TORA_TEST_PG_USER");
    const QString dsn = qEnvironmentVariable("TORA_TEST_PG_DSN");
    if (user.isEmpty() || dsn.isEmpty())
    {
        std::printf("skipped: no TORA_TEST_PG_USER and TORA_TEST_PG_DSN\n");
        return 77;
    }
    const int slash = dsn.indexOf('/');
    const QString hostPort = dsn.left(slash);
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), QStringLiteral("pgrowstest"));
    db.setHostName(hostPort.section(':', 0, 0));
    db.setPort(hostPort.section(':', 1, 1).toInt());
    db.setDatabaseName(dsn.mid(slash + 1));
    db.setUserName(user);
    db.setPassword(qEnvironmentVariable("TORA_TEST_PG_PASS"));
    if (!db.open())
    {
        std::fprintf(stderr, "FAIL: no session: %s\n", qPrintable(db.lastError().text()));
        return 1;
    }

    const QString types = QStringLiteral(
        "select null::int as n, ''::text as empty, 'x'::text as t, 'é€😀'::text as letters, 'abc'::char(5) as ch, 'x'::\"char\" as c1,"
        " 123::int2 as i2, -5::int4 as i4, 2147483647::int4 as i4max, 9223372036854775807::int8 as i8max,"
        " (-9223372036854775807 - 1)::int8 as i8min, 0::int8 as i8zero, 42::oid as o, '1'::xid as x,"
        " 1.5::float4 as f4, 'NaN'::float8 as fnan, 'Infinity'::float8 as finf, '-Infinity'::float8 as fninf,"
        " (-0.0)::float8 as fneg0, 1e308::float8 as fbig, 0.1::float8 as ftenth,"
        " 123456789012345678901234567890.1230000::numeric as num, 'NaN'::numeric as numnan, 0.000::numeric as numzero,"
        " true as yes, false as no, '\\x00ff0041'::bytea as bin, ''::bytea as binempty,"
        " '2026-12-18'::date as d, 'infinity'::date as dinf, '0001-01-01'::date as dmin,"
        " '-infinity'::date as dneg, '0044-03-15 BC'::date as dbc,"
        " '13:14:15.123'::time as tm, '13:14:15+02'::timetz as tmz,"
        " '2026-12-18 01:02:03.456789'::timestamp as ts, '2026-12-18 01:02:03.456789+05:30'::timestamptz as tsz,"
        " 'infinity'::timestamp as tsinf, '1 year 2 mons 3 days 04:05:06.789'::interval as iv,"
        " 'a0eebc99-9c0b-4ef8-bb6d-6bb9bd380a11'::uuid as u, '{1,NULL,3}'::int[] as arr, '{\"a b\",NULL}'::text[] as tarr,"
        " '[1,5)'::int4range as r, '{\"a\": [1, 2.50, null]}'::jsonb as jb, '{\"a\":1}'::json as j,"
        " 'pg_class'::regclass as rc, '192.168.0.1/24'::inet as ip, B'1010'::bit(4) as b, '(1,2)'::point as p,"
        " 'a b'::tsvector as tsv, xmlparse(content '<a>x</a>') as xm");
    compare(db, "every type", types, {}, {});
    compare(db, "every type, with a bind value", types + QStringLiteral(" where :p = 'x'"), {":p"}, {"x"});
    compare(db, "many rows", QStringLiteral("select g, md5(g::text), g * 1.5, case when g % 7 = 0 then null else g::text end"
                                            " from generate_series(1, 20000) g"), {}, {});
    compare(db, "many rows, with bind values",
            QStringLiteral("select g, :label || g, g::numeric / :div from generate_series(1, 5000) g where g > :low::int"),
            {":label", ":div", ":low"}, {"row ", "3", "10"});
    compare(db, "a name bound twice",
            QStringLiteral("select :a::text, :a::text || 'x', ':a' as quoted, 1::int as cast"), {":a", ":a"}, {"one", "two"});
    compare(db, "no rows", QStringLiteral("select 1 as one where false"), {}, {});
    compare(db, "sized types", QStringLiteral("select 1.5::numeric(10,3) as n, 'ab'::varchar(40) as v, 'x'::char(7) as c, B'101'::bit(3) as b,"
                                              " B'1'::varbit(9) as vb, now()::timestamp(2) as ts, 1::numeric as nfree"), {}, {});

    {
        // statements without rows, and errors, leave the session free
        PGconn *conn = *static_cast<PGconn * const *>(db.driver()->handle().constData());
        toPgRows rows(conn);
        QString problem;
        bool refused = false;
        check(rows.send(QStringLiteral("set application_name = 'pgrowstest'"), {}, &problem, &refused) && rows.next() == toPgRows::End,
              "a statement without rows ends");
        check(rows.send(QStringLiteral("select 1/0"), {}, &problem, &refused) && rows.next() == toPgRows::Error && rows.sqlState() == "22012",
              "an error is told with its SQLSTATE: " + rows.sqlState() + " " + rows.message());
        check(rows.send(QStringLiteral("select g, 1 / (5000 - g) from generate_series(1, 6000) g"), {}, &problem, &refused), "a late error: sent");
        int read = 0;
        toPgRows::Next next;
        while ((next = rows.next()) == toPgRows::Row)
            ++read;
        check(next == toPgRows::Error && read >= 1 && read < 5000 + 1, QStringLiteral("a late error after %1 rows: %2").arg(read).arg(rows.message()));
        check(PQtransactionStatus(conn) != PQTRANS_ACTIVE, "the session is free after a late error");
        QSqlQuery after(db);
        check(after.exec("select 1") && after.next() && after.value(0).toInt() == 1, "and Qt's driver runs the next statement");
    }

    db.close();
    if (failures)
        std::fprintf(stderr, "%d failed\n", failures);
    else
        std::printf("all passed\n");
    return failures ? 1 : 0;
}
