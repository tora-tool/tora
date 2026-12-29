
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

#include "connection/toqpsqlconnection.h"
#include "connection/toqpsqlquery.h"
#include "core/tosql.h"
#include "parsing/tosqlwrites.h"
#include "core/topgstatement.h"
#include "core/toconnectionlife.h"
#include "parsing/topgnames.h"

#include <QCoreApplication>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlDriver>

#include "core/utils.h"

#include <QtCore/QRegularExpression>

#ifdef TORA_HAVE_LIBPQ
#include <libpq-fe.h>
#endif

static toSQL SQLListObjectsDatabase("toConnection:ListObjectsInDatabase",
                                    "select n.nspname, count(o.oid)                    "
                                    "  from pg_namespace n                             "
                                    "  left join pg_class o on n.oid=o.relnamespace    "
                                    " where left(n.nspname, 8) <> 'pg_temp_'           "
                                    "   and left(n.nspname, 14) <> 'pg_toast_temp_'    "
                                    "   and n.nspname <> 'pg_toast'                    "
                                    " group by 1                                       "
                                    " order by count(o.oid)>0, 1                       ",
                                    "",
                                    "0700",
                                    "QPSQL");

static toSQL SQLConnectioId("toQSqlConnection:ConnectionID",
                            "select pg_backend_pid()                           ",
                            "",
                            "",
                            "QPSQL");


// a number: 180007 for 18.7, 90624 for 9.6.24 (server_version is text
// such as "18.7 (Debian 18.7-1.pgdg13+5)")
static toSQL SQLVersionPgSQL("toQSqlConnection:Version",
                             "SHOW server_version_num",
                             "", // "Show version of the database"
                             "",
                             "QPSQL");

static toSQL SQLColumnComments("toQSqlConnection:ColumnComments",
                               "select a.attname,b.description\n"
                               "from\n"
                               "  pg_attribute a,\n"
                               "  pg_description b,\n"
                               "  pg_class c LEFT OUTER JOIN pg_namespace n ON c.relowner=n.oid\n"
                               "where\n"
                               "  a.oid=b.objoid\n"
                               "  and c.oid=a.attrelid\n"
                               "  and (u.nspname = :owner OR u.usesysid IS NULL)\n"
                               "  and c.relname=:table",
                               "Get the available comments on columns of a table, "
                               "must have same binds and columns",
                               "0701",
                               "QPSQL");

static toSQL SQLColumnComments72("toQSqlConnection:ColumnComments",
                                 "select a.attname,b.description\n"
                                 "from\n"
                                 "  pg_attribute a,\n"
                                 "  pg_description b,\n"
                                 "  pg_class c LEFT OUTER JOIN pg_namespace n ON c.relowner=n.oid\n"
                                 "where\n"
                                 "  a.attnum=b.objsubid\n"
                                 "  and b.objoid=a.attrelid\n"
                                 "  and c.oid=a.attrelid\n"
                                 "  and (n.nspname = :owner OR u.usesysid IS NULL)\n"
                                 "  and c.relname=:table",
                                 "",
                                 "0702",
                                 "QPSQL");

// Opening a second connection has drawbacks and can fail to
// successfully cancel queries if there is any problem getting a
// second connection, causing crashes.
static toSQL SQLCancelPg("toQSqlConnection:Cancel",
                         "SELECT pg_cancel_backend(:pid)",
                         "",
                         "0800",
                         "QPSQL");

toQPSqlConnectionImpl::toQPSqlConnectionImpl(toConnection &conn)
    : toQSqlConnectionImpl(conn)
{
}

// Opens a session of the connection under the name given: the server,
// port, database and login of the New Connection dialog. Throws the
// server's message when it cannot.
static QSqlDatabase openSession(toConnection const &conn, QString const &name)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(conn.provider(), name);
    db.setDatabaseName(conn.database());
    QString host = conn.host();
    int pos = host.indexOf(QString(":"));
    if (pos < 0)
    {
        db.setHostName(host);
        // the Port field of the New Connection dialog
        if (conn.connectionOptions().port > 0)
            db.setPort(conn.connectionOptions().port);
    }
    else
    {
        db.setHostName(host.mid(0, pos));
        db.setPort(host.mid(pos + 1).toInt());
    }
    // what the server's list of sessions shows for it
    QString connect = QString::fromLatin1("application_name=TOra");
    // the choice of the New Connection dialog (toQPSqlProvider::options);
    // none among the options is "prefer", which libpq does by itself
    for (const auto options = conn.options(); const QString &option : options)
        if (option.startsWith("sslmode="))
            connect += ";" + option;
    db.setConnectOptions(connect);

    db.open(conn.user(), conn.password());
    if (!db.isOpen())
    {
        QString t = toQPSqlConnectionSub::ErrorString(db.lastError());
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
        throw t;
    }
    // Qt's driver puts each session into UTC. The session gets back the zone
    // the server gives this login: a time typed without a zone is then the
    // moment it is in psql, and a time with one is shown in that zone.
    QString refused;
    {
        QSqlQuery zone(db);
        if (!zone.exec(QString::fromLatin1("RESET TIME ZONE")))
            refused = toQPSqlConnectionSub::ErrorString(zone.lastError());
    }
    if (!refused.isEmpty())
    {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
        throw refused;
    }
    return db;
}

toConnectionSub *toQPSqlConnectionImpl::createConnection(void)
{
    static QAtomicInt ID_COUNTER(0);
    int ID = ID_COUNTER.fetchAndAddAcquire(1);

    // Qt keeps one list of session names for the whole program: the name
    // carries the provider, or a session of another provider's counter
    // took it and Qt dropped the first one ("Driver not loaded")
    QString dbName = QString::fromLatin1("tora-pg-%1").arg(ID);
    return new toQPSqlConnectionSub(parentConnection(), dbName);
}

toQPSqlConnectionSub::toQPSqlConnectionSub(toConnection const& parent, QString const& dbname)
    : toQSqlConnectionSub(parent, dbname)
{
    Owner.call([this]
    {
        Connection = openSession(ParentConnection, Name);
        ConnectionID = sessionId().value(0);
#ifdef TORA_HAVE_LIBPQ
        // made now, while nothing runs: PQcancel() may then be called from any thread
        if (PGconn *conn = handle())
        {
            Cancel = PQgetCancel(conn);
            // the server's notices to this session, kept for the Output tab
            // and the assistant (Qt's driver only wrote them to the debug log)
            PQsetNoticeProcessor(conn, &toQPSqlConnectionSub::noticed, this);
        }
#endif
    });
}

#ifdef TORA_HAVE_LIBPQ
void toQPSqlConnectionSub::noticed(void *session, const char *message)
{
    toQPSqlConnectionSub *self = static_cast<toQPSqlConnectionSub *>(session);
    QString text = QString::fromUtf8(message);
    while (text.endsWith('\n'))
        text.chop(1);
    QMutexLocker lock(&self->NoticeLock);
    self->Notices << text;
    if (self->Notices.size() > MostNotices)
        self->Notices.removeFirst();
}
#endif

QStringList toQPSqlConnectionSub::takeNotices()
{
    QMutexLocker lock(&NoticeLock);
    QStringList taken;
    taken.swap(Notices);
    return taken;
}

toQPSqlConnectionSub::~toQPSqlConnectionSub()
{
#ifdef TORA_HAVE_LIBPQ
    Owner.call([this]
    {
        if (Cancel)
            PQfreeCancel(Cancel);
        if (PGconn *conn = handle())
            PQsetNoticeProcessor(conn, [](void *, const char *) {}, nullptr);
    });
#endif
}

void toQPSqlConnectionImpl::closeConnection(toConnectionSub *)
{

}

QString toQPSqlConnectionSub::version()
{
    if (!Owner.here())
        return Owner.call([this] { return version(); });
    // MMmm, the form toSQL compares: 1807 for 18.7, 0906 for 9.6.24
    int number = nativeVersion();
    if (!number)
        number = super::version().trimmed().toInt();
    const int major = number / 10000;
    const int minor = major >= 10 ? number % 100 : (number / 100) % 100;
    const QString retval = number ? QString("%1%2").arg(major, 2, 10, QChar('0')).arg(minor, 2, 10, QChar('0'))
                                  : QString("0000");
    TLOG(5, toDecorator, __HERE__) << "QPSQL Connection version: " << retval << std::endl;
    return retval;
}

toQueryParams toQPSqlConnectionSub::sessionId()
{
    if (!Owner.here())
        return super::sessionId();
    int ver = nativeSessionId();
    if (ver)
        return toQueryParams() << QString::number(ver);
    else
        return super::sessionId();
}

queryImpl* toQPSqlConnectionSub::driverQuery(toQueryAbstr *query)
{
    return new psqlQuery(query, this);
}

#ifdef TORA_HAVE_LIBPQ
PGconn *toQPSqlConnectionSub::handle()
{
    QVariant v = Connection.driver()->handle();
    // Qt names the type by libpq's struct: pg_conn*
    if (v.isValid() && (QByteArray(v.typeName()) == "pg_conn*" || QByteArray(v.typeName()) == "PGconn*"))
        return *static_cast<PGconn **>(v.data());
    return nullptr;
}
#endif

int toQPSqlConnectionSub::nativeVersion()
{
#ifdef TORA_HAVE_LIBPQ
    if (PGconn *conn = handle())
        return PQserverVersion(conn);
#endif
    return 0;
}

int toQPSqlConnectionSub::nativeSessionId()
{
#ifdef TORA_HAVE_LIBPQ
    if (PGconn *conn = handle())
        return PQbackendPID(conn);
#endif
    return 0;
}

toQPSqlConnectionSub::Status toQPSqlConnectionSub::status()
{
#ifdef TORA_HAVE_LIBPQ
    if (PGconn *conn = handle())
        switch (PQtransactionStatus(conn))
        {
            case PQTRANS_IDLE:
                return Idle;
            case PQTRANS_INTRANS:
                return InTransaction;
            case PQTRANS_INERROR:
                return Failed;
            case PQTRANS_ACTIVE:
                return Busy;
            default:
                break;
        }
#endif
    return Aborted ? Failed : Open ? InTransaction : Idle;
}

QString toQPSqlConnectionSub::schemaNow(bool lentForSchema)
{
#ifdef TORA_HAVE_LIBPQ
    if (!lentForSchema)
        return QString();
    if (!Owner.here())
        return Owner.call([this] { return schemaNow(true); });
    PGconn *conn = handle();
    if (!conn || Broken)
        return QString();
    const Status now = status();
    if (now != Idle && now != InTransaction)
        return QString();
    // Asked each time: the search path a server reports (18 on) stays the
    // same when a schema named in it is made, renamed or dropped.
    QSqlQuery asks(Connection);
    if (!asks.exec(QStringLiteral("SELECT current_schema()")) || !asks.next())
        return QString();
    return asks.value(0).toString();
#else
    Q_UNUSED(lentForSchema);
    return QString();
#endif
}

bool toQPSqlConnectionSub::hasTransaction()
{
    if (!Owner.here())
        return Owner.call([this] { return hasTransaction(); });
    if (Broken)
        return false;
    switch (status())
    {
        case Idle:
            return false;
        case Busy:
            // a statement runs: what TOra knew before it. One that looks
            // like a read, alone in its transaction, is taken for one until
            // its rows are read and the server is asked.
            return (Open || Began) && !Unsettled;
        default:
            break;
    }
    if (Unsettled)
    {
        // the rows are read and nobody asked yet
        try
        {
            LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
            settle(*ptr);
        }
        catch (...)
        {
            return false;
        }
        return !Broken && status() != Idle;
    }
    return true;
}

void toQPSqlConnectionSub::settle(QSqlDatabase &db)
{
    if (!Unsettled)
        return;
    const Status now = status();
    if (now == Busy)
        return;
    Unsettled = false;
    if (Broken || UserBegan || now != InTransaction)
        return;
    QSqlQuery query(db);
    // no transaction id: nothing was inserted, updated, deleted or locked row
    // by row. From 13 on under its new name; the old one is kept by the
    // server for compatibility only. (TORA_TEST_PG_OLD_XACT: a smoke test
    // takes the old name on a new server.)
    const bool oldName = nativeVersion() < 130000
                         || (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_PG_OLD_XACT"));
    const QString probe = oldName ? QStringLiteral("SELECT txid_current_if_assigned() IS NULL")
                                  : QStringLiteral("SELECT pg_catalog.pg_current_xact_id_if_assigned() IS NULL");
    if (!query.exec(probe) || !query.next())
    {
        gone(query.lastError());
        return;
    }
    const bool nothing = query.value(0).toBool();
    query.finish();
    if (!nothing)
        return;
    if (!query.exec(QString::fromLatin1("COMMIT")))
    {
        if (!gone(query.lastError()))
            endedByServer(db);
        return;
    }
    Open = Aborted = Savepoint = false;
    pathAtEnd(db, false);
}

void toQPSqlConnectionSub::afterRead(QSqlDatabase &db, quint64 statement)
{
    if (statement == Statement)
        settle(db);
}

void toQPSqlConnectionSub::beforeStatement(QSqlDatabase &db, const QString &sql)
{
    // not where TOra takes it to be (see pathAgain): nothing more runs on it
    if (Broken)
        throw sessionGone();
    // the statement before, its rows given up: was anything written?
    settle(db);
    if (Broken)
        throw sessionGone();
    Began = Guarded = Earlier = false;
    ++Statement;
    WasFailed = status() == Failed;
    using namespace toPgStatement;
    // the keywords as PostgreSQL's own grammar cuts them: a comment, a text
    // or a quoted name is never one
    QStringList all;
    try
    {
        all = toSqlWrites::tokens(sql, toSqlWrites::Postgres);
    }
    catch (...)
    {
        all = tokens(sql);
    }
    const QStringList w = words(all);
    QSqlQuery query(db);
    // A savepoint opens a transaction on Oracle; PostgreSQL wants one open
    // (the Data tab sets one before each post)
    if (w.value(0) == "SAVEPOINT" && status() == Idle)
    {
        if (!query.exec(QString::fromLatin1("BEGIN")))
            throw ErrorString(query.lastError(), QString::fromLatin1("BEGIN"));
        Open = true;
        Aborted = Savepoint = false;
        return;
    }
    if (w.isEmpty() || controls(w))
        return;
    if (outsideOnly(w))
    {
        // The server refuses these in a transaction, and its refusal would
        // cost the transaction: not sent, so that what waits is as it was
        const Status now = status();
        if (now == InTransaction || now == Failed)
            throw QObject::tr("%1 cannot run while a transaction is open. Commit or roll back first, then run it again.\n\n"
                              "It was not sent to the database: what waits in the transaction is as it was.").arg(outsideName(w));
        return;
    }
    switch (status())
    {
        case Idle:
            // As psql with AUTOCOMMIT off: a transaction before every
            // statement, so that whatever it turns out to do can be rolled
            // back. What looks like a read is asked about when its rows
            // are read (settle).
            Open = Aborted = Savepoint = UserBegan = Unsettled = false;
            if (!query.exec(QString::fromLatin1("BEGIN")))
            {
                // the first word to a session the server has closed
                const QSqlError error = query.lastError();
                if (gone(error))
                    throw sessionGone() + QString::fromLatin1("\n\n") + ErrorString(error).trimmed();
                throw ErrorString(error, QString::fromLatin1("BEGIN"));
            }
            Open = Began = true;
            Unsettled = queryShaped(w);
            break;
        case InTransaction:
            Earlier = true;
            // one savepoint at a time: the one of the statement before goes
            if (Savepoint)
                query.exec(QString::fromLatin1("RELEASE SAVEPOINT tora_statement"));
            Savepoint = query.exec(QString::fromLatin1("SAVEPOINT tora_statement"));
            Guarded = Savepoint;
            break;
        default:
            // failed and not rolled back (the user's own savepoints): the
            // server says what to do
            break;
    }
}

QString toQPSqlConnectionSub::outsideName(const QStringList &w)
{
    if (w.contains("CONCURRENTLY"))
        return w.value(0) + QString::fromLatin1(" ... CONCURRENTLY");
    return w.value(0) == "VACUUM" || w.value(0) == "CLUSTER" || w.value(0) == "REINDEX" ? w.value(0) : w.mid(0, 2).join(' ');
}

QString toQPSqlConnectionSub::rolledBackAtCommit()
{
    return QObject::tr("Nothing was committed: a statement of this transaction had failed, so the server rolled the transaction back "
                       "when it was asked to commit.");
}

QString toQPSqlConnectionSub::savepointName(const QStringList &tokens)
{
    for (int i = tokens.size() - 1; i >= 0; --i)
    {
        const QString &t = tokens.at(i);
        if (t == QLatin1String(";"))
            continue;
        // as the server compares them: a bare name folded, a quoted one as
        // written; the two forms kept apart by what they decode to
        if (t.size() >= 2 && t.startsWith('"') && t.endsWith('"'))
            return t.mid(1, t.size() - 2).replace(QLatin1String("\"\""), QLatin1String("\""));
        return t.toLower();
    }
    return QString();
}

void toQPSqlConnectionSub::pathAgain(QSqlDatabase &db)
{
    try
    {
        toTestBarrier::failAt("pg.path");
    }
    catch (const QString &)
    {
        setBroken();
        return;
    }
    QSqlQuery query(db);
    if (!query.exec(PathSql))
        setBroken();
}

void toQPSqlConnectionSub::pathAtEnd(QSqlDatabase &db, bool undone)
{
    const bool lost = undone && PathCount > 0;
    PathCount = 0;
    Savepoints.clear();
    if (lost)
        pathAgain(db);
    PathSql.clear();
}

void toQPSqlConnectionSub::schemaAtEnd()
{
    if (!Broken && !schema().isEmpty())
        setSchema(schemaNow(true));
}

void toQPSqlConnectionSub::pathAfterRollbackTo(QSqlDatabase &db, const QString &savepoint)
{
    // the savepoint stands, those set after it are gone. One TOra does not
    // know is taken for the oldest.
    int at = -1;
    for (int i = Savepoints.size() - 1; i >= 0 && at < 0; --i)
        if (Savepoints.at(i).first == savepoint)
            at = i;
    const int before = at < 0 ? 0 : Savepoints.at(at).second;
    Savepoints.resize(at + 1);
    if (PathCount > before)
        pathAgain(db);
}

void toQPSqlConnectionSub::afterRows(QSqlDatabase &db, quint64 statement, bool failed)
{
    if (statement != Statement || Broken)
        return;
    // A cancel may come after the statement ended on the server (an INSERT
    // ... RETURNING runs whole before its first row): rows given up undo it
    // all the same.
    QSqlQuery query(db);
    if (Began)
    {
        query.exec(QString::fromLatin1("ROLLBACK"));
        Open = Aborted = Savepoint = false;
        pathAtEnd(db, true);
    }
    else if (Guarded && query.exec(QString::fromLatin1("ROLLBACK TO SAVEPOINT tora_statement")))
        Aborted = false;
    else if (failed || status() == Failed)
        Aborted = true;
}

bool toQPSqlConnectionSub::undoStatement(QSqlDatabase &db, quint64 statement, QString &why)
{
    if (Broken)
    {
        why = QObject::tr("the session was lost");
        return false;
    }
    if (statement != Statement)
    {
        why = QObject::tr("another statement ran on the session since");
        return false;
    }
    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_UNDO_FAILS"))
    {
        why = QStringLiteral("refused for the test");
        return false;
    }
    QSqlQuery query(db);
    if (Began)
    {
        if (!query.exec(QString::fromLatin1("ROLLBACK")))
        {
            why = query.lastError().text().trimmed();
            gone(query.lastError());
            return false;
        }
        Open = Aborted = Savepoint = false;
        pathAtEnd(db, true);
        return true;
    }
    if (Guarded)
    {
        if (!query.exec(QString::fromLatin1("ROLLBACK TO SAVEPOINT tora_statement")))
        {
            why = query.lastError().text().trimmed();
            gone(query.lastError());
            return false;
        }
        Aborted = false;
        return true;
    }
    why = QObject::tr("TOra holds no savepoint where the statement began");
    return false;
}

void toQPSqlConnectionSub::endedByServer(QSqlDatabase &db)
{
    Open = Aborted = Savepoint = UserBegan = Unsettled = false;
    pathAtEnd(db, true);
}

QString toQPSqlConnectionSub::afterStatement(QSqlDatabase &db, bool failed, const QString &sql)
{
    afterStatementNoted(db, failed, sql);
    QString said;
    said.swap(SaidAfter);
    return said;
}

void toQPSqlConnectionSub::afterStatementNoted(QSqlDatabase &db, bool failed, const QString &sql)
{
    SaidAfter.clear();
    using namespace toPgStatement;
    const QStringList all = tokens(sql);
    const QStringList w = words(all);
    const QString first = w.value(0);
    if (!failed && controls(w))
    {
        // COMMIT, ROLLBACK, ROLLBACK TO, RELEASE ... of the user's: TOra's
        // savepoint may be gone with them
        Savepoint = false;
        if (first == "BEGIN" || first == "START")
            Open = UserBegan = true;
        else if ((first == "COMMIT" || first == "END" || first == "ABORT" || first == "ROLLBACK") && !w.contains("TO"))
        {
            // a COMMIT of a failed transaction is a rollback too
            const bool undone = WasFailed || Aborted || first == "ABORT" || first == "ROLLBACK";
            // the user's COMMIT of a transaction that had failed
            if ((first == "COMMIT" || first == "END") && (WasFailed || Aborted))
                SaidAfter = rolledBackAtCommit();
            Open = Aborted = UserBegan = false;
            pathAtEnd(db, undone);
        }
        else if (first == "ROLLBACK")
        {
            Aborted = false;
            pathAfterRollbackTo(db, savepointName(all));
        }
        else if (first == "SAVEPOINT")
            Savepoints.append(qMakePair(savepointName(all), PathCount));
        else if (first == "RELEASE")
        {
            const QString name = savepointName(all);
            for (int i = Savepoints.size() - 1; i >= 0; --i)
                if (Savepoints.at(i).first == name)
                {
                    Savepoints.resize(i);
                    break;
                }
        }
        return;
    }
    if (!failed)
    {
        // (the server may still be at the statement: TOra's count says it too)
        if (schemaStatement() && (Open || status() == InTransaction))
        {
            PathSql = sql.trimmed();
            ++PathCount;
        }
        return;
    }
    // a COMMIT the server refuses ends the transaction all the same
    if (controls(w) && (first == "COMMIT" || first == "END"))
    {
        endedByServer(db);
        return;
    }
    QSqlQuery query(db);
    if (Began)
    {
        // the transaction was opened for this statement alone
        query.exec(QString::fromLatin1("ROLLBACK"));
        Open = Aborted = Savepoint = false;
    }
    else if (Guarded)
    {
        if (query.exec(QString::fromLatin1("ROLLBACK TO SAVEPOINT tora_statement")))
            Aborted = false;
        else
            Aborted = true;
    }
    else if (Open)
        Aborted = true;
}

bool toQPSqlConnectionSub::gone(const QSqlError &error)
{
    // 57P01 terminated, 57P02/57P03 server shutting down or starting,
    // 57P05 idle_session_timeout, 25P03 idle_in_transaction_session_timeout,
    // 08xxx connection exceptions
    const QString state = error.nativeErrorCode();
    bool lost = state.startsWith(QLatin1String("08")) || state == QLatin1String("57P01") || state == QLatin1String("57P02")
                || state == QLatin1String("57P03") || state == QLatin1String("57P05") || state == QLatin1String("25P03");
#ifdef TORA_HAVE_LIBPQ
    if (PGconn *conn = handle())
        lost = lost || PQstatus(conn) == CONNECTION_BAD;
#endif
    if (!lost)
        return false;
    Broken = true;
    Open = Aborted = Savepoint = UserBegan = Unsettled = false;
    return true;
}

void toQPSqlConnectionSub::keepAlive()
{
    if (!Owner.here())
        return Owner.call([this] { return keepAlive(); });
    // not while a statement runs: "Busy" is thrown, and the session left alone.
    // A SELECT opens no transaction (TOra's BEGIN comes before a change only)
    LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
    if (status() == Busy)
        return;
    QSqlQuery query(*ptr);
    if (!query.exec(QString::fromLatin1("SELECT 1")))
        gone(query.lastError());
}

void toQPSqlConnectionSub::commit()
{
    if (!Owner.here())
        return Owner.call([this] { return commit(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    // as the server has it: an error met while rows were read is not in TOra's count
    const bool was = Broken;
    const bool undone = Aborted || status() == Failed;
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    // (a statement still read has no work before it in a transaction any more)
    Open = Aborted = Savepoint = UserBegan = Unsettled = Earlier = false;
    if (!done)
    {
        const QSqlError error = query.lastError();
        if (gone(error))
        {
            ptr.unlock();
            throw commitUnknown();
        }
        // a commit the server refuses has rolled the transaction back
        pathAtEnd(*ptr, true);
        schemaAtEnd();
        ptr.unlock();
        throw ErrorString(error, QString::fromLatin1("COMMIT"));
    }
    pathAtEnd(*ptr, undone);
    schemaAtEnd();
    if (Broken && !was)
    {
        ptr.unlock();
        throw QObject::tr("The transaction is ended, but the session could not be put back on its schema: it is closed.");
    }
    // the server answers COMMIT in a failed transaction with a rollback, and no error
    if (undone)
    {
        ptr.unlock();
        throw rolledBackAtCommit();
    }
}

void toQPSqlConnectionSub::rollback()
{
    if (!Owner.here())
        return Owner.call([this] { return rollback(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool was = Broken;
    const bool changed = hasTransaction();
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    Open = Aborted = Savepoint = UserBegan = Unsettled = Earlier = false;
    if (!done)
    {
        ptr.unlock();
        // the server undid what was open when it closed the session
        if (gone(query.lastError()))
        {
            if (changed)
                throw sessionGone();
            return;
        }
        throw ErrorString(query.lastError(), QString::fromLatin1("ROLLBACK"));
    }
    pathAtEnd(*ptr, true);
    schemaAtEnd();
    if (Broken && !was)
    {
        ptr.unlock();
        throw QObject::tr("Rolled back, but the session could not be put back on its schema: it is closed.");
    }
}

QString toQPSqlConnectionSub::mayHaveWritten(const QString &sql)
{
    if (Earlier)
        return QObject::tr("earlier changes wait in this transaction");
    // a transaction TOra opened for something that reads as a query,
    // and no WITH that writes
    if (!Began || !Unsettled || toSqlWrites::with(sql, toSqlWrites::Postgres))
        return QObject::tr("the statement changes data");
    bool number = false;
    const int pid = ConnectionID.toInt(&number);
    if (!number)
        return QObject::tr("whether it wrote cannot be asked: the id of its session is not known");
    static QAtomicInt counter(0);
    const QString name = QString::fromLatin1("tora-pg-look-%1").arg(counter.fetchAndAddRelaxed(1));
    QString said;
    {
        QSqlDatabase db = openSession(ParentConnection, name);
        QSqlQuery look(db);
        if (!look.exec(QString::fromLatin1("SELECT backend_xid IS NOT NULL FROM pg_stat_activity WHERE pid = %1").arg(pid)))
            said = QObject::tr("whether it wrote could not be asked: %1").arg(ErrorString(look.lastError()).simplified());
        else if (!look.next())
            said = QObject::tr("whether it wrote could not be asked: the server does not list its session");
        else if (look.value(0).toBool())
            said = QObject::tr("its transaction holds a change");
        look.finish();
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return said;
}

void toQPSqlConnectionSub::cancel()
{
#ifdef TORA_HAVE_LIBPQ
    if (Cancel)
    {
        char problem[256] = {0};
        if (!PQcancel(Cancel, problem, sizeof(problem)))
            throw QString::fromLocal8Bit(problem);
    }
    else
#endif
    {
        bool number = false;
        const int pid = ConnectionID.toInt(&number);
        if (!number)
            throw QString::fromLatin1("The statement cannot be stopped: the id of its session is not known");
        // a session of its own, closed again at once: a session of the pool
        // could be busy. A user may cancel the statements of their own sessions
        static QAtomicInt counter(0);
        const QString name = QString::fromLatin1("tora-pg-cancel-%1").arg(counter.fetchAndAddRelaxed(1));
        QString problem;
        {
            QSqlDatabase db = openSession(ParentConnection, name);
            QSqlQuery stop(db);
            if (!stop.exec(QString::fromLatin1("SELECT pg_cancel_backend(%1)").arg(pid)))
                problem = ErrorString(stop.lastError());
            stop.finish();
            db.close();
        }
        QSqlDatabase::removeDatabase(name);
        if (!problem.isEmpty())
            throw problem;
    }
    // the stopped statement is undone, by its savepoint where it had one
    Utils::toStatusMessage(Earlier
                           ? QObject::tr("Cancelled. Only the stopped statement was undone: the earlier changes of this session still wait for Commit or Rollback.")
                           : QObject::tr("Cancelled."),
                           false, false);
}
