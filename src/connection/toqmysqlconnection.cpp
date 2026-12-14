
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
    QSqlDatabase db = openSession(parentConnection(), dbName);

    // MySQL commits each statement by itself unless told otherwise; TOra's
    // Commit, Rollback, Data tab and scripts expect changes to wait
    QSqlQuery manual(db);
    if (!manual.exec(QString::fromLatin1("SET autocommit = 0")))
    {
        QString t = toQMySqlConnectionSub::ErrorString(manual.lastError());
        db.close();
        QSqlDatabase::removeDatabase(dbName);
        throw t;
    }

    // the id that KILL QUERY names to stop a statement of this session
    QSqlQuery id(db);
    const QString idText = id.exec(QString::fromLatin1("SELECT connection_id()")) && id.next()
                           ? id.value(0).toString() : QString();
    id.finish();

    toQMySqlConnectionSub *ret = new toQMySqlConnectionSub(parentConnection(), db, dbName);
    ret->ConnectionID = idText;
    return ret;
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
    Changed = Open = Unsure = false;
    return true;
}

void toQMySqlConnectionSub::keepAlive()
{
    // not while a statement runs: "Busy" is thrown, and the session left alone.
    // DO reads no table, so it opens no transaction with autocommit off
    LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
    QSqlQuery query(*ptr);
    if (!query.exec(QString::fromLatin1("DO 0")))
        gone(query.lastError());
}

void toQMySqlConnectionSub::commit()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    if (!done)
    {
        // a commit the server refused has not ended anything TOra knows of:
        // the session keeps saying that changes wait
        ptr.unlock();
        if (gone(query.lastError()))
            throw sessionGone() + QObject::tr(" Nothing was committed.");
        throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
    }
    Changed = false;
    Open = false;
    Locked = false;
}

void toQMySqlConnectionSub::rollback()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool changed = Changed;
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    if (done)
    {
        Changed = false;
        Open = false;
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
    // the first word, after comments
    static const QRegularExpression first(QString::fromLatin1("^(?:\\s+|--[^\\n]*\\n?|#[^\\n]*\\n?|/\\*.*?\\*/)*([A-Za-z]+)"),
                                          QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch found = first.match(sql);
    const QString word = found.captured(1).toUpper();
    const QString rest = sql.mid(found.capturedStart(1));
    // statements that change data
    static const QSet<QString> changing = {
        "INSERT", "UPDATE", "DELETE", "REPLACE", "LOAD", "CALL", "HANDLER", "DO", "BEGIN", "EXECUTE"
    };
    // statements that commit what was open and start a transaction
    static const QSet<QString> starting = { "BEGIN", "START", "XA", "LOCK" };
    // statements that end the transaction, DDL included: MySQL commits
    // before and after it ("Statements That Cause an Implicit Commit")
    static const QSet<QString> ending = {
        "COMMIT", "ROLLBACK", "CREATE", "ALTER", "DROP", "TRUNCATE", "RENAME", "GRANT", "REVOKE", "UNLOCK", "ANALYZE",
        "OPTIMIZE", "REPAIR", "INSTALL", "UNINSTALL", "CHECK", "FLUSH", "CACHE", "RESET"
    };
    // MariaDB's BEGIN NOT ATOMIC ... END is a block, no transaction
    static const QRegularExpression block(QString::fromLatin1("^BEGIN\\s+NOT\\s+ATOMIC\\b"), QRegularExpression::CaseInsensitiveOption);
    if (starting.contains(word) && !block.match(rest).hasMatch())
    {
        Changed = false;
        Open = true;
        if (word == QLatin1String("LOCK"))
            Locked = true;
        return;
    }
    if (word == QLatin1String("ROLLBACK") || word == QLatin1String("COMMIT"))
    {
        // ROLLBACK TO [SAVEPOINT] undoes what came after the savepoint and
        // ends nothing: the transaction and the changes before it stay
        static const QRegularExpression toSavepoint(QString::fromLatin1("^ROLLBACK\\s+(?:WORK\\s+)?TO\\b"), QRegularExpression::CaseInsensitiveOption);
        if (toSavepoint.match(rest).hasMatch())
        {
            Open = true;
            return;
        }
        // AND CHAIN ends the transaction and opens the next one at once
        static const QRegularExpression chain(QString::fromLatin1("\\bAND\\s+CHAIN\\b"), QRegularExpression::CaseInsensitiveOption);
        if (chain.match(rest).hasMatch())
        {
            Changed = false;
            Open = true;
            return;
        }
    }
    if (word == QLatin1String("UNLOCK"))
    {
        // UNLOCK TABLES commits only when LOCK TABLES had locked some
        if (!Locked)
        {
            Open = true;
            return;
        }
        Locked = false;
    }
    if (word == QLatin1String("SET"))
    {
        // SET autocommit = 1 commits; SET PASSWORD and SET DEFAULT ROLE
        // manage accounts, which commits too. Other SETs change nothing.
        static const QRegularExpression commits(QString::fromLatin1("^\\s*SET\\s+(?:(?:SESSION\\s+|@@(?:SESSION\\.)?)?AUTOCOMMIT\\s*(?:=|:=)\\s*(?:1|ON|TRUE)\\b"
                                                                    "|PASSWORD\\b|DEFAULT\\s+ROLE\\b)"),
                                                QRegularExpression::CaseInsensitiveOption);
        if (commits.match(rest).hasMatch())
            Changed = Open = false;
        return;
    }
    if (word == QLatin1String("CREATE") || word == QLatin1String("DROP"))
    {
        // a TEMPORARY table is made and dropped without the commit that
        // other DDL brings: what waits goes on waiting
        static const QRegularExpression temporary(QString::fromLatin1("^(?:CREATE(?:\\s+OR\\s+REPLACE)?|DROP)\\s+TEMPORARY\\b"),
                                                  QRegularExpression::CaseInsensitiveOption);
        if (temporary.match(rest).hasMatch())
        {
            Open = true;
            return;
        }
    }
    Open = !ending.contains(word);
    if (changing.contains(word))
    {
        Changed = true;
        // what a routine, a block or a prepared statement commits is not seen here
        Unsure = word == QLatin1String("CALL") || word == QLatin1String("BEGIN") || word == QLatin1String("EXECUTE");
    }
    else if (word == "WITH")
    {
        // a WITH before an UPDATE or DELETE changes data, before a SELECT not
        static const QRegularExpression dml(QString::fromLatin1("\\b(UPDATE|DELETE)\\b"), QRegularExpression::CaseInsensitiveOption);
        if (dml.match(sql).hasMatch())
            Changed = true;
    }
    else if (ending.contains(word))
        Changed = false;
}

void toQMySqlConnectionSub::statementFailed(const Noted &before)
{
    // The statement was noted before it ran. One that failed has not ended
    // a transaction or made changes go away: whatever waited before it
    // still does. (A lost session is told apart by gone().)
    Changed = Changed || before.Changed;
    Open = Open || before.Open;
    Locked = Locked || before.Locked;
}

bool toQMySqlConnectionSub::hasTransaction()
{
    if (Broken)
        return false;
    if (Unsure && InTransaction != 0)
    {
        try
        {
            // not while a statement runs: then it stays unsure
            LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
            QSqlQuery query(*ptr);
            if (query.exec(QString::fromLatin1("SELECT @@in_transaction")) && query.next())
            {
                InTransaction = 1;
                if (query.value(0).toInt() == 0)
                    Changed = Open = false; // it committed (or rolled back)
            }
            else if (InTransaction < 0 && query.lastError().text().contains(QLatin1String("Unknown system variable"), Qt::CaseInsensitive))
                InTransaction = 0; // MySQL has no such variable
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

queryImpl* toQMySqlConnectionSub::createQuery(toQueryAbstr *query)
{
    return new mysqlQuery(query, this);
}
