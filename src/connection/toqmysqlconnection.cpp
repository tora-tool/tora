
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

toConnectionSub *toQMySqlConnectionImpl::createConnection(void)
{
    // TODO shouldn't be this method reenteant?
    static QAtomicInt ID_COUNTER(0);
    int ID = ID_COUNTER.fetchAndAddAcquire(1);

    QString dbName = QString::number(ID);
    QSqlDatabase db = QSqlDatabase::addDatabase(parentConnection().provider(), dbName);
    db.setDatabaseName(parentConnection().database());
    QString host = parentConnection().host();
    int pos = host.indexOf(QString(":"));
    if (pos < 0)
    {
        db.setHostName(host);
        // the Port field of the New Connection dialog
        if (parentConnection().connectionOptions().port > 0)
            db.setPort(parentConnection().connectionOptions().port);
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

    QSet<QString> options = parentConnection().options();
    if (options.find("Compress") != options.end())
        opt += ";CLIENT_COMPRESS";
    if (options.find("Ignore Space") != options.end())
        opt += ";CLIENT_IGNORE_SPACE";
    if (options.find("No Schema") != options.end())
        opt += ";CLIENT_NO_SCHEMA";
    if (options.find("SSL") != options.end())
        opt += ";CLIENT_SSL";

    db.setConnectOptions(opt.mid(1)); // Strip first ; character

    db.open(parentConnection().user(), parentConnection().password());
    if (!db.isOpen())
    {
        QString t = toQMySqlConnectionSub::ErrorString(db.lastError());
        QSqlDatabase::removeDatabase(dbName);
        throw t;
    }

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

    toQMySqlConnectionSub *ret = new toQMySqlConnectionSub(parentConnection(), db, dbName);
    return ret;
}

void toQMySqlConnectionSub::commit()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    Changed = false;
    Open = false;
    if (!done)
    {
        ptr.unlock();
        throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
    }
}

void toQMySqlConnectionSub::rollback()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    Changed = false;
    Open = false;
    if (!done)
    {
        ptr.unlock();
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
        return;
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

bool toQMySqlConnectionSub::hasTransaction()
{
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
