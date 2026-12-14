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

#include "core/toconnection.h"
#include "core/tooraclefacts.h"
#include "core/toconnectionsub.h"
#include "core/toconnectiontraits.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/tocache.h"
#include "core/toqvalue.h"
#include "core/toquery.h"
#include "core/toconnectionsubloan.h"
#include "core/toeventquery.h"
#include "widgets/totoolwidget.h"
#include "core/toconfiguration.h"
#include "core/toconnectionprovider.h"
#include "widgets/toworkspace.h"
#include "core/todatabaseconfig.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QMenu>

toConnection::toConnection(const QString &provider,
                           const QString &user, const QString &password,
                           const QString &host, const QString &database,
                           const QString &schema,
                           const QString &color,
                           const QSet<QString> &options)
    : Abort(false)
    , Provider(provider)
    , User(user)
    , Password(password)
    , Host(host)
    , Database(database)
    , Version("0000")
    , Color(color)
    , Options(options)
    , pConnectionImpl(NULL)
    , pTrait(NULL)
    , ConnectionOptions(provider, host, database, user, password, schema, color , 0, options)
    , pCache(NULL)
    , LoanCnt(0)
{
    pConnectionImpl = toConnectionProviderRegistrySing::Instance().get(provider).createConnectionImpl(*this);
    pTrait = toConnectionProviderRegistrySing::Instance().get(provider).createConnectionTrait();

    toConnectionSub* connSub = addConnection();
    Version = connSub->version();
    Connections.insert(connSub);

    setDefaultSchema(schema);

    if(!ConnectionOptions.options.contains("TEST"))
    {
    	pCache = new toCache(*this, description(false).trimmed());
    	////Version = connSub->version();

        QMutexLocker clock(&ConnectionLock);
        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Database::ObjectCacheInt).toInt() == toCache::ON_CONNECT)
            pCache->readCache();
    }
    startKeepAlive();
    // what the login can read, and the instances: asked in the background
    toOracleFacts::start(*this);
}

toConnection::toConnection(const toConnectionOptions &opts)
    : Abort(false)
    , Provider(opts.provider)
    , User(opts.username)
    , Password(opts.password)
    , Host(opts.host)
    , Database(opts.database)
    , Version("0000")
    , Color(opts.color)
    , Options(opts.options)
    , pConnectionImpl(NULL)
    , pTrait(NULL)
    , ConnectionOptions(opts)
    , pCache(NULL)
    , LoanCnt(0)
{
    pConnectionImpl = toConnectionProviderRegistrySing::Instance().get(Provider).createConnectionImpl(*this);
    pTrait = toConnectionProviderRegistrySing::Instance().get(Provider).createConnectionTrait();

    toConnectionSub* connSub = addConnection();
    Version = connSub->version();
    Connections.insert(connSub);

    setDefaultSchema(opts.schema);

    if(!ConnectionOptions.options.contains("TEST"))
    {
        pCache = new toCache(*this, description(false).trimmed());
        ////Version = connSub->version();

        QMutexLocker clock(&ConnectionLock);
        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Database::ObjectCacheInt) == toCache::ON_CONNECT)
            pCache->readCache();
    }
    startKeepAlive();
    // what the login can read, and the instances: asked in the background
    toOracleFacts::start(*this);
}

toConnectionSub* toConnection::addConnection()
{
    Utils::toBusy busy;
    toConnectionSub *sub = pConnectionImpl->createConnection();
    return sub;
}


void toConnection::closeConnection(toConnectionSub *sub)
{
    if (Connections.contains(sub))
    {
        sub->close();
        Connections.remove(sub);
        // the session ends with its object (close() does nothing in any
        // provider): it stayed open on the server until TOra exited
        delete sub;
//    } else if (LentConnections.contains(sub)) {
//    	sub->cancel();
    }
    else
        throw exception("Can not close non-existing toConnectionSub");
}

QList<QString> toConnection::running(void) const
{
    Utils::toBusy busy;
    QMutexLocker lock(&ConnectionLock);
    QList<QString> ret;
    for (const auto lentConnections = LentConnections; toConnectionSub *conn : lentConnections)
    {
        static QString sql("Session: %1\n%2\n");
        toQueryAbstr *query = conn->query();
        ret << sql.arg(conn->sessionId().first()).arg(query ? query->sql() : QString("None"));
    }
    return ret;
}

//std::list<QString> toConnection::primaryKeys(){
//  return Connection->primaryKeys();
//}

void toConnection::cancelAll(void)
{
    // every statement of this connection that runs in the background is
    // stopped as its own Stop button stops it; its owner hears its end
    for (const QPointer<toEventQuery> &query : toEventQuery::running(*this))
        if (query)
            query->stop();
}

toConnection::~toConnection()
{
    toOracleFacts::forget(*this);
    emit closing();
    Utils::toBusy busy;
    Abort = true;

    // a round of pings still out finishes first: it holds sessions of this connection
    if (KeepAliveTimer)
        KeepAliveTimer->stop();
    if (KeepAliveThread)
    {
        KeepAliveThread->wait();
        delete KeepAliveThread;
        KeepAliveThread = nullptr;
    }

    if(pCache)
    {
        bool running = pCache->cacheRefreshRunning();

        pCache->writeDiskCache();
        delete pCache;
    }

    // A query that was running when its tool was closed gives its session
    // back from its own thread, a moment after the tool is gone, and gives it
    // back into this object: wait for that (not forever). Without it the
    // session came back to a connection already deleted, now and then, and
    // TOra went down on closing a connection with a query still open.
    for (int waited = 0; LoanCnt.loadAcquire() != 0 && waited < 3000; waited += 10)
    {
        // the tools closed just now may be waiting to be deleted, their queries with them
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (LoanCnt.loadAcquire() != 0)
            QThread::msleep(10);
    }

    Q_ASSERT_X( LoanCnt.loadAcquire() == 0 , qPrintable(__QHERE__), "toConnection deleted while BG query is running");

    {
        closeWidgets();

        //ConnectionPool->cancelAll(true);
        //delete ConnectionPool;
        //ConnectionPool = 0;

        QMutexLocker lock(&ConnectionLock);
    }
    // The idle sessions of the pool end with the connection. Nothing ended
    // them: after Disconnect they stayed open on the server, with what they
    // held, until TOra itself was closed.
    QSet<toConnectionSub*> idle;
    {
        QMutexLocker lock(&ConnectionLock);
        idle.swap(Connections);
    }
    for (toConnectionSub *sub : std::as_const(idle))
        delete sub;
    delete pConnectionImpl;
}

void toConnection::commit(toConnectionSub *sub)
{
    Utils::toBusy busy;
    sub->commit();
}

void toConnection::commit(void)
{
    QMutexLocker clock(&ConnectionLock);
    if (LoanCnt.loadAcquire())
        throw qApp->translate("toConnection::commit", "Couldn't commit, while connection is active");

    for (const auto connections = Connections; toConnectionSub *conn : connections)
    {
        conn->commit();
    }
}

void toConnection::rollback(toConnectionSub *sub)
{
    Utils::toBusy busy;
    sub->rollback();
}

void toConnection::delWidget(QWidget *widget)
{
    Widgets.remove(widget);

#ifdef QT_DEBUG
    // Cross check tools connections against connections widgets
    // Iterate over all the tool windows, increment the counter for every tool using this toConnection instance
    QSet<QWidget*>::size_type toolCnt = 0;
    QList<toToolWidget*> tools = toWorkSpaceSingle::Instance().toolWindowList();
    for (toToolWidget *tool : std::as_const(tools))
    {
        if (this->ConnectionOptions == tool->connection().connectionOptions())
            toolCnt++;
    }
    Q_ASSERT_X(toolCnt == Widgets.size(), qPrintable(__QHERE__), "Widgets.size() != toolCnt");
#endif
}

void toConnection::addWidget(QWidget *widget)
{
    Widgets.insert(widget);

#ifdef QT_DEBUG
    // Cross check tools connections against connections widgets
    // Iterate over all the tool windows, increment the counter for every tool using this instance
    QSet<QWidget*>::size_type toolCnt = 0;
    QList<toToolWidget*> tools = toWorkSpaceSingle::Instance().toolWindowList();
    for (toToolWidget *tool : std::as_const(tools))
    {
        if (this->ConnectionOptions == tool->connection().connectionOptions())
            toolCnt++;
    }
    // +1:  This widget was not yet regitered with toWorkSpaceSingle(has no parent). (See: toTool::createWindow())
    if (widget->parent() == NULL)
        toolCnt++;
    Q_ASSERT_X(toolCnt == Widgets.size(), qPrintable(__QHERE__), "Widgets.size() != toolCnt");
#endif
}

bool toConnection::closeWidgets(void)
{
    //for (QList<QPointer<QWidget> >::iterator i = Widgets.begin(); i != Widgets.end();  i++)
    for (const auto widgets = Widgets; QWidget*widget : widgets)
    {
        if (toToolWidget *toolWidget = dynamic_cast<toToolWidget*>(widget))
        {
            bool retval = toWorkSpaceSingle::Instance().closeToolWidget(toolWidget);
            if (retval)
            {
                bool removed = Widgets.remove(widget); // TODO: check if QT containers support modification while being iterated
                continue;
            }
            else
                return false;
        }
        Q_ASSERT_X(false, qPrintable(__QHERE__), qPrintable(QString("Unknown toConnectionWidget: %1").arg(widget->metaObject()->className())));
    }
    Q_ASSERT_X(Widgets.isEmpty(), qPrintable(__QHERE__), "toConnection::Widgets is not empty");
    return true;
}

namespace
{
    // The session and the start of its last statement, on one line
    QString sessionLabel(toConnectionSub *conn)
    {
        // toQuery puts "#" behind a statement that is over
        QString sql = conn->lastSql().simplified();
        const bool over = sql.endsWith('#');
        while (sql.endsWith('#'))
            sql.chop(1);
        QString label = QCoreApplication::translate("toConnection", "Session %1").arg(conn->sessionId().value(0));
        if (!sql.isEmpty())
            label += (over ? QCoreApplication::translate("toConnection", ", last: ") : QCoreApplication::translate("toConnection", ", running: "))
                     + (sql.size() > 48 ? sql.left(48) + QString::fromUtf8("\xe2\x80\xa6") : sql);
        return label.replace('&', "&&");   // an ampersand in a statement is not a key
    }
}

void toConnection::connectionsMenu(QMenu *menu)
{
    menu->clear();
    //menu->disconnect(this);
    for (const auto connectionActions = ConnectionActions; QAction *a : connectionActions)
    {
        bool removed = ConnectionActions.remove(a);
        delete a;
    }

    QMutexLocker clock(&ConnectionLock);
    QMenu *active = menu->addMenu(tr("Active connections"));
    active->setDisabled(true);
    for (const auto lentConnections = LentConnections; toConnectionSub*conn : lentConnections)
    {
        QMenu *sess = menu->addMenu(sessionLabel(conn));
        QAction *cancel = new QAction(tr("Cancel the statement of this database session"), this);
        cancel->setData(VPtr<toConnectionSub>::asQVariant(conn));
        sess->addAction(cancel);
        ConnectionActions.insert(cancel);
        connect(sess, &QMenu::triggered, this, &toConnection::commandCallback);
    }
    menu->addSeparator();
    QMenu *inactive = menu->addMenu(tr("Inactive connections"));
    inactive->setDisabled(true);
    for (const auto connectionsCopy = Connections; toConnectionSub*conn : connectionsCopy)
    {
        QMenu *sess = menu->addMenu(sessionLabel(conn));
        QAction *close = new QAction(tr("Close this database session"), this);
        close->setData(VPtr<toConnectionSub>::asQVariant(conn));
        sess->addAction(close);
        ConnectionActions.insert(close);
        connect(sess, &QMenu::triggered, this, &toConnection::commandCallback);
    }
}

void toConnection::commandCallback(QAction *act)
{
	try {
		QString actionStr = act->text();
		toConnectionSub *conn = VPtr<toConnectionSub>::asPtr(act->data());
		if ( LentConnections.contains(conn))
		{
			conn->cancel();
		}
		else if ( Connections.contains(conn))
		{
			closeConnection(conn);
		}
		else
		{
			Q_ASSERT_X(false, qPrintable(__QHERE__), "Invalid QAction pointing onto unknown toConnectionSub");
		}
	} catch (toConnection::exception const& e) {
		Utils::toStatusMessage(e);
	}
}

QString toConnection::description(bool version) const
{
    QString ret(User);
    ret += QString::fromLatin1("@");

    if (!providerIs("QMYSQL"))
        ret += Database;

    if (!Host.isEmpty() && Host != "SQL*Net")
    {
        if (!providerIs("QMYSQL"))
            ret += QString::fromLatin1(".");
        ret += Host;
    }

    if (version)
    {
        if (!Version.isEmpty())
        {
            ret += QString::fromLatin1(" [");
            ret += Version;
            ret += QString::fromLatin1("]");
        }
    }
    return ret;
}

QString toConnection::ownSchema()
{
    if (!OwnSchema.isEmpty())
        return OwnSchema;
    if (providerIs("QMYSQL"))
        OwnSchema = database();
    else if (providerIs("Oracle") || providerIs("SapDB"))
        OwnSchema = user().toUpper();
    else if (providerIs("QPSQL"))
    {
        try
        {
            toConnectionSubLoan c(*this);
            toQuery query(c, QString::fromLatin1("SELECT current_schema()"), toQueryParams());
            if (!query.eof())
                OwnSchema = (QString) query.readValue();
        }
        catch (...)
        {
            TLOG(1, toDecorator, __HERE__) << "	current_schema() not read" << std::endl;
        }
        if (OwnSchema.isEmpty())
            return QString::fromLatin1("public");
    }
    else
        OwnSchema = user();
    return OwnSchema;
}

/** Set connection's current schema. */
void toConnection::setDefaultSchema(QString const & schema)
{
    Schema = schema;
}

toConnection& toConnection::currentConnection(QObject *cur)
{
    while (cur)
    {
        toConnectionWidget *conn = dynamic_cast<toConnectionWidget *>(cur);
        if (conn)
            return conn->connection();
        cur = cur->parent();
    }
    throw qApp->translate("toConnection::currentConnection", "Couldn't find parent connection. Internal error.");
}

toConnectionSub* toConnection::borrowSub()
{
    QMutexLocker clock(&ConnectionLock);
    if (!Connections.empty())
    {
        toConnectionSub* retval = *(Connections.begin());
        Connections.remove(retval);
        LentConnections.insert(retval);
        LoanCnt.fetchAndAddAcquire(1);
        Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");
        return retval;
    }
    else
    {
        toConnectionSub* retval = addConnection();
        LoanCnt.fetchAndAddAcquire(1);
        LentConnections.insert(retval);
        Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");
        return retval;
    }
}

void toConnection::putBackSub(toConnectionSub *conn)
{
    QMutexLocker clock(&ConnectionLock);
    Q_ASSERT_X( !Connections.contains(conn) , qPrintable(__QHERE__), "Invalid use of toConnectionSubLoan");
    LoanCnt.deref();
    bool removed = LentConnections.remove(conn);
    Q_ASSERT_X(removed, qPrintable(__QHERE__), "Lent connection not found");
    Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");

    // its ping is still out: returned when the ping is over
    if (Pinging.contains(conn))
    {
        ReturnedWhilePinging.insert(conn);
        return;
    }
    returnSub(conn);
}

void toConnection::returnSub(toConnectionSub *conn)
{
    if (conn->isBroken())
    {
        // Given up (the debugger's session, or one in a state not known):
        // closed without asking it anything first, where a question can
        // only fail (ORA-06543 after a debug run). What it may still hold
        // is rolled back if it can be; a failure there is nobody's concern.
        try
        {
            conn->rollback();
        }
        catch (...)
        {
        }
        delete conn;
        return;
    }

    // A session is lent again only when it is known to hold nothing of its
    // last borrower. One whose rollback failed is in a state nobody knows:
    // it is closed, whatever the reason. (The smoke test can have this
    // cleanup fail.)
    bool clean = false;
    try
    {
        if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_POOL_ROLLBACK_FAILS"))
            throw QStringLiteral("the test had the rollback of a returned session fail");
        if (conn->transactionOpen())
            conn->rollback();
        clean = true;
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
    }
    catch (...)
    {
    }

    if (!clean || conn->isBroken() || conn->isAltered()
            || (conn->schemaSwitched() && getTraits().schemaResetSQL(*this).isEmpty()))
    {
        delete conn;
    }
    else if (Connections.size() >= toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt())
    {
        delete conn;
    }
    else
        Connections.insert(conn);
}

void toConnection::startKeepAlive()
{
    KeepAliveTimer = new QTimer(this);
    // looked at every minute; the interval of the preference is counted in
    // rounds of it, so that a change applies without a restart
    KeepAliveTimer->setInterval(60 * 1000);
    connect(KeepAliveTimer, &QTimer::timeout, this, &toConnection::keepAlive);
    KeepAliveTimer->start();
}

void toConnection::keepAlive()
{
    using namespace ToConfiguration;
    if (!toConfigurationNewSingle::Instance().option(Database::FirewallModeBool).toBool())
        return;
    // the interval in seconds, at least a minute
    const qint64 interval = qMax(60, toConfigurationNewSingle::Instance().option(Database::ConnTestIntervalInt).toInt());
    if (LastKeepAlive.isValid() && LastKeepAlive.elapsed() < (interval - 30) * 1000)
        return;
    keepAliveNow();
}

void toConnection::keepAliveNow()
{
    // the last round still out (a server slow to answer)
    if (KeepAliveThread)
    {
        if (!KeepAliveThread->isFinished())
            return;
        delete KeepAliveThread;
        KeepAliveThread = nullptr;
    }
    LastKeepAlive.start();

    // the idle sessions of the pool, taken out of it meanwhile, and the lent
    // ones no query of TOra's is on (a worksheet holding its session)
    QList<toConnectionSub*> pooled, lent;
    {
        QMutexLocker clock(&ConnectionLock);
        for (toConnectionSub *conn : std::as_const(Connections))
            pooled << conn;
        Connections.clear();
        for (toConnectionSub *conn : std::as_const(LentConnections))
            if (!conn->query())
                lent << conn;
        for (toConnectionSub *conn : std::as_const(pooled))
            Pinging.insert(conn);
        for (toConnectionSub *conn : std::as_const(lent))
            Pinging.insert(conn);
    }
    if (pooled.isEmpty() && lent.isEmpty())
        return;

    KeepAliveThread = QThread::create([this, pooled, lent]
    {
        for (toConnectionSub *conn : pooled + lent)
        {
            if (Abort)
                break;
            try
            {
                conn->keepAlive();
            }
            catch (...)
            {
            }
        }
        QMutexLocker clock(&ConnectionLock);
        for (toConnectionSub *conn : pooled)
        {
            Pinging.remove(conn);
            // closed by the server all the same: a new one is opened when needed
            if (conn->isBroken())
                delete conn;
            else
                Connections.insert(conn);
        }
        for (toConnectionSub *conn : lent)
        {
            Pinging.remove(conn);
            // given back meanwhile: returned where TOra's messages may be shown
            if (ReturnedWhilePinging.remove(conn))
                QMetaObject::invokeMethod(this, [this, conn]
                {
                    QMutexLocker lock(&ConnectionLock);
                    returnSub(conn);
                }, Qt::QueuedConnection);
        }
    });
    KeepAliveThread->start();
}

void toConnection::allExecute(QString const& sql)
{
#if 0
    try
    {
        for (const auto connections = Connections; toConnectionSub *con : connections)
        {
            //TODO
            toQuery q(*con, sql, toQueryParams());
            q.eof();
        }
    }
    TOCATCH
#endif
}
