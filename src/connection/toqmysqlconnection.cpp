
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

#include "connection/toqmysqlconnection.h"
#include "core/tomysqlstatement.h"
#include "parsing/toscriptsplit.h"
#include <QtCore/QSet>
#include <QtCore/QRegularExpression>
#include "connection/toqsqlconnection.h"
#include "connection/toqmysqlquery.h"
#include "core/tosql.h"
#include "core/utils.h"

#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

static toSQL SQLVersion("toQSqlConnection:Version",
                        "SHOW VARIABLES LIKE 'version'",
                        "Show version of the database",
                        "",
                        "QMYSQL");

static toSQL SQLListDatabases("toQSqlConnection:ListDatabases",
                              "show databases where `Database` = :f1<quote> or :f1<quote> = ''",
                              "List the available databases for a mysql connection",
                              "0300",
                              "QMYSQL");

static toSQL SQLListObjectsDatabase("toQSqlConnection:ListObjectsDatabase",
                                    "show table status from :f1<noquote> where `Name` = :f2<quote> or :f2<quote> = ''",
                                    "Get the available tables for a specific database (MySQL specific, won't work for anything else)",
                                    "0300",
                                    "QMYSQL");

static toSQL SQLListObjects("toQSqlConnection:ListObjects",
                            "show tables",
                            "Get the available tables for a connection",
                            "0300",
                            "QMYSQL");

static toSQL SQLConnectionID("toQSqlConnection:ConnectionID",
                             "SELECT connection_id()",
                             "Get a connection ID for a session",
                             "",
                             "QMYSQL");

toQMySqlConnectionImpl::toQMySqlConnectionImpl(toConnection &conn)
    : toQSqlConnectionImpl(conn)
{
}

// Opens a session of the connection under the name given: the server,
// port, database, options and login of the New Connection dialog. Throws
// the server's message when it cannot.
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

    // An UPDATE counts the rows it found, not only those it changed: the
    // Data tab takes 0 rows as "somebody deleted the row", and a value set
    // to what it was changes none
    QString opt = QString::fromLatin1(";CLIENT_FOUND_ROWS");

    QSet<QString> options = conn.options();
    if (options.find("Compress") != options.end())
        opt += ";CLIENT_COMPRESS";
    if (options.find("Ignore Space") != options.end())
        opt += ";CLIENT_IGNORE_SPACE";
    if (options.find("No Schema") != options.end())
        opt += ";CLIENT_NO_SCHEMA";
    if (options.find("SSL") != options.end())
        opt += ";CLIENT_SSL";

    db.setConnectOptions(opt.mid(1)); // Strip first ; character

    db.open(conn.user(), conn.password());
    if (!db.isOpen())
    {
        QString t = toQMySqlConnectionSub::ErrorString(db.lastError());
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
        throw t;
    }
    return db;
}

toConnectionSub *toQMySqlConnectionImpl::createConnection(void)
{
    // TODO shouldn't be this method reenteant?
    static QAtomicInt ID_COUNTER(0);
    int ID = ID_COUNTER.fetchAndAddAcquire(1);

    // Qt keeps one list of session names for the whole program: the name
    // carries the provider, or a session of another provider's counter
    // took it and Qt dropped the first one ("Driver not loaded")
    QString dbName = QString::fromLatin1("tora-mysql-%1").arg(ID);
    auto ret = std::make_unique<toQMySqlConnectionSub>(parentConnection(), dbName);
    ret->Owner.call([&]
    {
        ret->Connection = openSession(parentConnection(), dbName);
        // Every change waits for Commit or Rollback.
        QSqlQuery manual(ret->Connection);
        if (!manual.exec(QString::fromLatin1("SET autocommit = 0")))
            throw toQMySqlConnectionSub::ErrorString(manual.lastError());
        QSqlQuery id(ret->Connection);
        if (id.exec(QString::fromLatin1("SELECT connection_id()")) && id.next())
            ret->ConnectionID = id.value(0).toString();
        id.finish();
        ret->readTextModes();
        // (which of the two servers it is, by what it can be asked)
        ret->transactionOnServer();
    });
    OpenedWith = ret->textModes();
    return ret.release();
}

void toQMySqlConnectionSub::readTextModes()
{
    QSqlQuery query(Connection);
    if (!query.exec(QString::fromLatin1("SELECT @@session.sql_mode, @@session.autocommit")) || !query.next())
    {
        TextModes = toScriptSplit::ModesUnknown;
        return;
    }
    // Autocommit on, by a text TOra could not read (EXECUTE, a routine):
    // the next borrower's changes would be committed as they are made
    const bool on = query.value(1).toInt() != 0;
    if (on)
        setAltered();
    // switching it on has committed what waited
    if (on && !AutoCommit)
        Changed = Open = Explicit = false;
    AutoCommit = on;
    const QStringList modes = query.value(0).toString().toUpper().split(',', Qt::SkipEmptyParts);
    int now = 0;
    if (modes.contains(QString::fromLatin1("ANSI_QUOTES")))
        now |= toScriptSplit::AnsiQuotes;
    if (modes.contains(QString::fromLatin1("NO_BACKSLASH_ESCAPES")))
        now |= toScriptSplit::NoBackslashEscapes;
    TextModes = now;
}

void toQMySqlConnectionSub::cancel()
{
    bool number = false;
    const qulonglong id = ConnectionID.toULongLong(&number);
    if (!number)
        throw QString::fromLatin1("The statement cannot be stopped: the id of its session is not known");

    // a session of its own, closed again at once: a session of the pool
    // could be busy, and plain KILL would end the user's session
    static QAtomicInt counter(0);
    const QString name = QString::fromLatin1("tora-mysql-cancel-%1").arg(counter.fetchAndAddRelaxed(1));
    QString problem;
    {
        QSqlDatabase db = openSession(ParentConnection, name);
        QSqlQuery kill(db);
        if (!kill.exec(QString::fromLatin1("KILL QUERY %1").arg(id)))
            problem = ErrorString(kill.lastError());
        kill.finish();
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    if (!problem.isEmpty())
        throw problem;

    // KILL QUERY undoes the statement it stops and nothing else
    Utils::toStatusMessage(Changed
                           ? QObject::tr("Cancelled. Only the stopped statement was undone: the earlier changes of this session still wait for Commit or Rollback.")
                           : QObject::tr("Cancelled."),
                           false, false);
}

bool toQMySqlConnectionSub::gone(const QSqlError &error)
{
    static const QSet<QString> codes = { "2006", "2013", "2055", "4031" };
    if (!codes.contains(error.nativeErrorCode()))
        return false;
    Broken = true;
    Changed = Open = Unsure = Explicit = false;
    return true;
}

void toQMySqlConnectionSub::keepAlive()
{
    if (!Owner.here())
        return Owner.call([this] { return keepAlive(); });
    // not while a statement runs: "Busy" is thrown, and the session left alone.
    // DO reads no table, so it opens no transaction with autocommit off
    LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
    QSqlQuery query(*ptr);
    if (!query.exec(QString::fromLatin1("DO 0")))
        gone(query.lastError());
}

void toQMySqlConnectionSub::commit()
{
    if (!Owner.here())
        return Owner.call([this] { return commit(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    if (!done)
    {
        // a commit the server refused has not ended anything TOra knows of:
        // the session keeps saying that changes wait
        ptr.unlock();
        if (gone(query.lastError()))
            throw commitUnknown();
        throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
    }
    Changed = false;
    Open = false;
    Locked = false;
    Explicit = false;
}

void toQMySqlConnectionSub::rollback()
{
    if (!Owner.here())
        return Owner.call([this] { return rollback(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool changed = Changed;
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    if (done)
    {
        Changed = false;
        Open = false;
        Explicit = false;
    }
    else
    {
        ptr.unlock();
        // the server undid what was open when it closed the session: a
        // rollback with nothing to undo has nothing to say
        if (gone(query.lastError()))
        {
            if (changed)
                throw sessionGone();
            return;
        }
        throw ErrorString(query.lastError(), QString::fromLatin1("ROLLBACK"));
    }
}

void toQMySqlConnectionSub::noteStatement(const QString &sql)
{
    toMySqlStatement::State state;
    state.Changed = Changed;
    state.Open = Open;
    state.Locked = Locked;
    state.Unsure = Unsure;
    state.AutoCommit = AutoCommit;
    state.Explicit = Explicit;
    state.MariaDb = InTransaction == 1;
    state = toMySqlStatement::note(sql, state, TextModes);
    Changed = state.Changed;
    Open = state.Open;
    Locked = state.Locked;
    Unsure = state.Unsure;
    Explicit = state.Explicit;
}

void toQMySqlConnectionSub::statementFailed(const Noted &before, const QSqlError &error)
{
    // The statement was noted before it ran: whether it would have ended
    // the transaction (DDL, which commits first and then runs)
    const bool ends = !Open;
    // One that failed has, as a rule, not ended a transaction or made
    // changes go away: whatever waited before it still does. (A lost
    // session is told apart by gone().)
    Changed = Changed || before.Changed;
    Open = Open || before.Open;
    Locked = Locked || before.Locked;
    Explicit = Explicit || before.Explicit;
    if (!Changed && !Open)
        return;
    // Not so when the server undid the transaction (a deadlock), or had
    // committed before the statement failed. MariaDB says which it is.
    const int open = transactionOnServer();
    bool ended = open == 0;
    if (open < 0)
    {
        // MySQL does not. 1213: the deadlock's victim is rolled back as a
        // whole. The others: errors of DDL that is past its commit (the
        // table is there already, is not there, a column or key likewise,
        // no right to the database).
        static const QSet<QString> rolledBack = { "1213" };
        static const QSet<QString> pastCommit = { "1007", "1008", "1044", "1050", "1051", "1060", "1061", "1091", "1146" };
        const QString code = error.nativeErrorCode();
        ended = rolledBack.contains(code) || (ends && pastCommit.contains(code));
    }
    if (ended)
        Changed = Open = Explicit = false;
}

int toQMySqlConnectionSub::transactionOnServer()
{
    if (InTransaction == 0)
        return -1;
    QSqlQuery query(Connection);
    if (query.exec(QString::fromLatin1("SELECT @@in_transaction")) && query.next())
    {
        InTransaction = 1;
        return query.value(0).toInt() != 0 ? 1 : 0;
    }
    if (InTransaction < 0 && query.lastError().text().contains(QLatin1String("Unknown system variable"), Qt::CaseInsensitive))
        InTransaction = 0; // MySQL has no such variable
    return -1;
}

bool toQMySqlConnectionSub::hasTransaction()
{
    if (!Owner.here())
        return Owner.call([this] { return hasTransaction(); });
    if (Broken)
        return false;
    if (Unsure && InTransaction != 0)
    {
        try
        {
            // not while a statement runs: then it stays unsure
            LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
            if (transactionOnServer() == 0)
                Changed = Open = Explicit = false; // it committed (or rolled back)
            Unsure = false;
        }
        catch (...)
        {
        }
    }
    return Changed;
}

void toQMySqlConnectionImpl::closeConnection(toConnectionSub *)
{

}

queryImpl* toQMySqlConnectionSub::driverQuery(toQueryAbstr *query)
{
    return new mysqlQuery(query, this);
}
