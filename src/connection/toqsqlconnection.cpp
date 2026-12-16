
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

#include "connection/toqsqlconnection.h"
#include "connection/toqsqlquery.h"

#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlRecord>
#include <QtSql/QSqlField>
#include <QtSql/QSqlQuery>
#include "core/tosql.h"

toQSqlConnectionSub::toQSqlConnectionSub(toConnection const& parent, QSqlDatabase const& db, QString const& dbname)
    : Connection(db)
    , Name(dbname)
    , ParentConnection(parent)
    , HasTransactions(false)
{
}

toQSqlConnectionSub::~toQSqlConnectionSub()
{

}

void toQSqlConnectionSub::cancel()
{

}

void toQSqlConnectionSub::close()
{

}

void toQSqlConnectionSub::commit()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    if (!ptr->commit() && HasTransactions)
    {
        ptr.unlock();
        throwError(QString::fromLatin1("COMMIT"));
    }
}

void toQSqlConnectionSub::rollback()
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    if (!ptr->rollback() && HasTransactions)
    {
        ptr.unlock();
        throwError(QString::fromLatin1("ROLLBACK"));
    }
}

QString toQSqlConnectionSub::version()
{
    QString ret;
    try
    {
        LockingPtr<QSqlDatabase> ptr(Connection, Lock);

        QSqlQuery query(*ptr);
        query.exec(toSQL::sql("toQSqlConnection:Version", ParentConnection));
        if (query.next())
        {
            if (query.isValid())
            {
                QSqlRecord record = query.record();
                QVariant val = query.value(record.count() - 1);
                ret = val.toString().toLatin1();
            }
        }
    }
    catch (std::exception const&e)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception:" << e.what() << std::endl;
        throw e;
    }
    catch (QString const &str)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception:" << str << std::endl;
        return "unknown version";
    }
    catch (...)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
        throw;
    }
    return ret;
}

toQueryParams toQSqlConnectionSub::sessionId()
{
    toQueryParams ret;
    // Cache the stable session ID. Avoid blocking the Connections menu on a
    // session lock held by a running statement.
    if (!ConnectionID.isEmpty())
        return ret << ConnectionID;
    try
    {
        LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);

        QSqlQuery query(*ptr);
        query.exec(toSQL::sql("toQSqlConnection:ConnectionID", ParentConnection));
        if (query.next() && query.isValid())
        {
            QSqlRecord record = query.record();
            QVariant val = query.value(record.count() - 1);
            ConnectionID = val.toString();
            ret << ConnectionID;
        }
    }
    catch (QString const &s)
    {
        // busy (LockingPtr with tryLock): the id is not known yet
        if (s == QLatin1String("Busy"))
            return ret;
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception:" << s << std::endl;
        throw;
    }
    catch (std::exception const&e)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception:" << e.what() << std::endl;
		throw e;
    }
    catch (...)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
		throw;
    }
    return ret;
}

queryImpl* toQSqlConnectionSub::createQuery(toQueryAbstr *query)
{
    return new qsqlQuery(query, this);
}

toQAdditionalDescriptions* toQSqlConnectionSub::decribe(toCache::ObjectRef const&)
{
    return NULL;
}

toConnectionSub *toQSqlConnectionImpl::createConnection(void)
{
    static QAtomicInt ID_COUNTER(0);
    int ID = ID_COUNTER.fetchAndAddAcquire(1);

    // Qt keeps one list of session names for the whole program: the name
    // carries the provider, or a session of another provider's counter
    // took it and Qt dropped the first one ("Driver not loaded")
    QString dbName = QString::fromLatin1("tora-odbc-%1").arg(ID);

    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC", dbName);
    db.setDatabaseName(parentConnection().database());
    db.open(parentConnection().user(), parentConnection().password());
    if (!db.isOpen())
    {
        QString t = toQSqlConnectionSub::ErrorString(db.lastError());
        QSqlDatabase::removeDatabase(dbName);
        throw t;
    }
    toQSqlConnectionSub *ret = new toQSqlConnectionSub(parentConnection(), db, dbName);
    return ret;
}

void toQSqlConnectionImpl::closeConnection(toConnectionSub *)
{
    throw QString("Not implemented yet toQSqlConnectionImpl::closeConnection");
}

QString toQSqlConnectionSub::ErrorString(const QSqlError &err, const QString &sql)
{
    QString ret;
    if (err.databaseText().isEmpty())
    {
        if (err.driverText().isEmpty())
            ret = QString::fromLatin1("Unknown error");
        else
            ret = err.driverText();
    }
    else
        ret = err.databaseText();
    if (!sql.isEmpty())
        ret += QString::fromLatin1("\n\n") + sql;
    return ret;
}

QString toQSqlConnectionSub::sessionGone()
{
    return QObject::tr("The server closed this session: it was idle for longer than the server allows, "
                       "it was killed, or the server restarted. What it had not committed is lost. "
                       "Run the statement again: TOra opens a new session.");
}

QString toQSqlConnectionSub::commitUnknown()
{
    return QObject::tr("The session was lost while the commit was sent: the server closed it, or the network failed. Whether the "
                       "commit took effect is not known. Look at the data before you run anything again: what was committed must "
                       "not be sent a second time.");
}

void toQSqlConnectionSub::throwError(const QString &sql)
{
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    throw ErrorString(ptr->lastError(), sql);
}
