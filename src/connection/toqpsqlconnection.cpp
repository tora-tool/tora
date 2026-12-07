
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
    QSqlDatabase db = openSession(parentConnection(), dbName);
    return new toQPSqlConnectionSub(parentConnection(), db, dbName);
}

toQPSqlConnectionSub::toQPSqlConnectionSub(toConnection const& parent, QSqlDatabase const& db, QString const& dbname)
    : toQSqlConnectionSub(parent, db, dbname)
{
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
    if (Cancel)
        PQfreeCancel(Cancel);
    // nothing is kept once this session is gone
    if (PGconn *conn = handle())
        PQsetNoticeProcessor(conn, [](void *, const char *) {}, nullptr);
#endif
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    ptr->close();
}

void toQPSqlConnectionImpl::closeConnection(toConnectionSub *)
{

}

QString toQPSqlConnectionSub::version()
{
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
    int ver = nativeSessionId();
    if (ver)
        return toQueryParams() << QString::number(ver);
    else
        return super::sessionId();
}

queryImpl* toQPSqlConnectionSub::createQuery(toQueryAbstr *query)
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

bool toQPSqlConnectionSub::hasTransaction()
{
    if (Broken)
        return false;
    switch (status())
    {
        case Idle:
            return false;
        case Busy:
            // a statement runs: what TOra knew before it
            return Open || Began;
        default:
            return true;
    }
}

namespace
{
    // The statement's words, upper case, comments and parentheses left out
    QStringList words(const QString &sql)
    {
        static const QRegularExpression comments(QString::fromLatin1("--[^\n]*|/\\*.*?\\*/"),
                                                 QRegularExpression::DotMatchesEverythingOption);
        QString text = sql;
        text.remove(comments);
        text.replace('(', ' ');
        return text.toUpper().split(QRegularExpression(QString::fromLatin1("[\\s;]+")), Qt::SkipEmptyParts);
    }

    // What the user says to the transaction: TOra keeps out of it
    bool controls(const QStringList &w)
    {
        static const QStringList control = {"BEGIN", "START", "COMMIT", "END", "ROLLBACK", "ABORT", "SAVEPOINT", "RELEASE"};
        return !w.isEmpty() && (control.contains(w.at(0)) || (w.at(0) == "PREPARE" && w.value(1) == "TRANSACTION"));
    }

    // Statements PostgreSQL refuses inside a transaction block
    bool outsideOnly(const QStringList &w)
    {
        if (w.isEmpty())
            return false;
        const QString first = w.at(0), second = w.value(1);
        if (first == "VACUUM" || (first == "ALTER" && second == "SYSTEM") || (first == "DISCARD" && second == "ALL"))
            return true;
        if ((first == "CREATE" || first == "DROP") && (second == "DATABASE" || second == "TABLESPACE"))
            return true;
        if ((first == "CREATE" || first == "ALTER" || first == "DROP") && second == "SUBSCRIPTION")
            return true;
        return (first == "CREATE" || first == "DROP" || first == "REINDEX") && w.contains("CONCURRENTLY");
    }

    // DDL: committed at once, as on Oracle
    bool definition(const QStringList &w)
    {
        static const QStringList ddl = {"CREATE", "ALTER", "DROP", "TRUNCATE", "COMMENT", "GRANT", "REVOKE",
                                        "REINDEX", "CLUSTER", "SECURITY", "IMPORT"};
        return !w.isEmpty() && ddl.contains(w.at(0));
    }

    // Statements that read only: they run by themselves when no transaction is open
    bool readsOnly(const QStringList &w)
    {
        if (w.isEmpty())
            return true;
        const QString first = w.at(0);
        // SET and RESET of a session's setting (not SET TRANSACTION, SET LOCAL ...)
        if ((first == "SET" && w.value(1) != "TRANSACTION" && w.value(1) != "LOCAL" && w.value(1) != "CONSTRAINTS"
             && w.value(1) != "SESSION")
            || first == "RESET" || first == "SHOW")
            return true;
        if (first == "EXPLAIN")
            return !w.mid(1, 4).contains("ANALYZE") && !w.mid(1, 4).contains("ANALYSE");
        if (first == "SELECT" || first == "VALUES" || first == "TABLE" || first == "WITH")
        {
            static const QStringList writes = {"INSERT", "UPDATE", "DELETE", "MERGE", "INTO", "FOR"};
            for (const QString &word : w)
                if (writes.contains(word))
                    return false;   // data-modifying WITH, SELECT INTO, FOR UPDATE/SHARE
            return true;
        }
        return false;
    }
}

void toQPSqlConnectionSub::beforeStatement(QSqlDatabase &db, const QString &sql)
{
    Began = Guarded = Earlier = false;
    const QStringList w = words(sql);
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
    if (w.isEmpty() || controls(w) || outsideOnly(w))
        return;
    // DDL by itself, after a commit of TOra's transaction; in the user's own
    // it joins, below
    if (definition(w) && !UserBegan)
    {
        const Status now = status();
        if (now == InTransaction || now == Failed)
        {
            if (!query.exec(QString::fromLatin1("COMMIT")))
                throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
        }
        Open = Aborted = Savepoint = false;
        return;
    }
    switch (status())
    {
        case Idle:
            Open = Aborted = Savepoint = UserBegan = false;
            if (readsOnly(w))
                return;
            if (!query.exec(QString::fromLatin1("BEGIN")))
                throw ErrorString(query.lastError(), QString::fromLatin1("BEGIN"));
            Open = Began = true;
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

void toQPSqlConnectionSub::afterStatement(QSqlDatabase &db, bool failed, const QString &sql)
{
    const QStringList w = words(sql);
    if (!failed && controls(w))
    {
        // COMMIT, ROLLBACK, ROLLBACK TO, RELEASE ... of the user's: TOra's
        // savepoint may be gone with them
        Savepoint = false;
        const QString first = w.value(0);
        if (first == "BEGIN" || first == "START")
            Open = UserBegan = true;
        else if ((first == "COMMIT" || first == "END" || first == "ABORT" || first == "ROLLBACK") && !w.contains("TO"))
            Open = Aborted = UserBegan = false;
        else if (first == "ROLLBACK")
            Aborted = false;
        return;
    }
    if (!failed)
        return;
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
    Open = Aborted = Savepoint = UserBegan = false;
    return true;
}

void toQPSqlConnectionSub::keepAlive()
{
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
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    Open = Aborted = Savepoint = UserBegan = false;
    if (!done)
    {
        ptr.unlock();
        if (gone(query.lastError()))
            throw sessionGone() + QObject::tr(" Nothing was committed.");
        throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
    }
}

void toQPSqlConnectionSub::rollback()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool changed = hasTransaction();
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    Open = Aborted = Savepoint = UserBegan = false;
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
