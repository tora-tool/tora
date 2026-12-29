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
#include <QtCore/QRegularExpression>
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
#include "core/toconnectionlife.h"
#include "core/toconnectionregistry.h"
#include "core/tosavedpasswords.h"
#include <QtCore/QThread>
#include <QMenu>

QString toConnection::exception::endedText(Transaction how)
{
    switch (how)
    {
        case RolledBack:
            return QCoreApplication::translate("toConnection", "The server rolled back the session's whole transaction with this error: "
                                               "what it had changed and not committed is undone.");
        case Ended:
            return QCoreApplication::translate("toConnection", "The session has no open transaction after this error: what it had changed "
                                               "before is no longer waiting for a commit or a rollback. Look at the data before you go on.");
        case NotSaid:
            break;
    }
    return QString();
}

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
    , Life(std::make_shared<toConnectionLife>())
{
    toConnectionDispatch::prepare();
    Life->Connection = this;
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

    }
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
    , Life(std::make_shared<toConnectionLife>())
{
    toConnectionDispatch::prepare();
    Life->Connection = this;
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

    }
}

void toConnection::passwordChanged(const QString &fresh)
{
    Q_ASSERT(QThread::currentThread() == thread());
    QSet<QString> saved { ConnectionOptions.savedAs };
    for (const auto connections = toConnectionRegistrySing::Instance().connections(); toConnection *each : connections)
        if (each != this && each->Provider == Provider && each->Host == Host && each->Database == Database
                && each->User.compare(User, Qt::CaseInsensitive) == 0)
        {
            each->setPassword(fresh);
            saved << each->ConnectionOptions.savedAs;
        }
    setPassword(fresh);
    saved.remove(QString());
    for (const QString &key : std::as_const(saved))
        toSavedPasswords::renew(key, fresh);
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
        // the session's own note of its statement: the query object is its
        // thread's and may go at any moment
        QString text = conn->lastSql();
        const bool over = text.endsWith('#') || text.isEmpty() || !conn->query();
        ret << sql.arg(conn->sessionId().first()).arg(over ? QString("None") : text);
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
    // (one that may have written and waits for a choice is not canceled
    // without that choice; its skipping is paused, as Stop pauses it)
    for (const QPointer<toEventQuery> &query : toEventQuery::running(*this))
        if (query && query->fetch() == toEventQuery::Fetch::Skipping)
            query->choose(toEventQuery::Choice::PauseSkipping);
        else if (query && query->fetch() != toEventQuery::Fetch::Paused && !query->stopByUndo())
            query->stop();
}

void toConnection::activate()
{
    if (KeepAliveTimer)
        return;
    startKeepAlive();
    // what the login can read, and the instances: asked in the background
    toOracleFacts::start(*this);
    if (pCache && toConfigurationNewSingle::Instance().option(ToConfiguration::Database::ObjectCacheInt).toInt() == toCache::ON_CONNECT)
        pCache->readCache();
}

bool toConnection::retire()
{
    Q_ASSERT(QThread::currentThread() == thread());
    {
        QMutexLocker life(&Life->Lock);
        if (Life->Sealed)
            return true;
    }
    // A tool may post, commit and borrow while it closes, and the user may
    // cancel: nothing is sealed before every tool has agreed.
    if (!closeWidgets())
        return false;

    {
        QMutexLocker life(&Life->Lock);
        Life->Sealed = true;
    }
    {
        QMutexLocker lock(&ConnectionLock);
        Sealed = true;
        IdleAtSeal = Connections.size() + PingedIdle.size();
    }
    Abort = true;
    toOracleFacts::forget(*this);
    emit closing();
    Utils::toBusy busy;
    if (KeepAliveTimer)
        KeepAliveTimer->stop();
    if (pCache)
        pCache->writeDiskCacheIfFree();
    // what belongs to the connection and reads through it (the local index)
    // ends now: its loans would keep the connection for good
    for (const auto children = findChildren<QObject*>(QString(), Qt::FindDirectChildrenOnly); QObject *child : children)
        if (child != KeepAliveTimer)
            delete child;

    // The tools closed just now may be waiting to be deleted, their queries
    // with them: the ordinary close ends every session before it returns.
    // A session on its way back is rolled back without the pool's lock:
    // it counts as out until it has arrived.
    for (int waited = 0; sessionsOut() != 0 && waited < 3000; waited += 10)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (sessionsOut() != 0)
            QThread::msleep(10);
    }

    SettleUse = toConnectionUse::another(Life);
    {
        QMutexLocker life(&Life->Lock);
        Life->Closed = true;
    }
    settle();

    bool busyStill;
    {
        QMutexLocker life(&Life->Lock);
        busyStill = Life->Uses > 1;     // more than the maker's
    }
    if (busyStill)
        Utils::toStatusMessage(tr("Disconnected. Background work on this connection is still finishing."), false, false);
    // the maker's use: the object may be deleted from here on
    toConnectionUse makers = toConnectionUse::adopt(Life);
    makers.drop();
    return true;
}

int toConnection::sessionsOut() const
{
    QMutexLocker lock(&ConnectionLock);
    return LentConnections.size() + InTransit;
}

QString toConnection::sessionsWhere() const
{
    int uses;
    {
        QMutexLocker life(&Life->Lock);
        uses = Life->Uses;
    }
    QMutexLocker lock(&ConnectionLock);
    return QString::fromLatin1("idle %1, lent %2, pinged idle %3, returned while pinged %4, to return %5, to end %6, in transit %7, uses %8")
           .arg(Connections.size()).arg(LentConnections.size()).arg(PingedIdle.size()).arg(ReturnedWhilePinging.size())
           .arg(ToReturn.size()).arg(ToEnd.size()).arg(InTransit).arg(uses);
}

int toConnection::sessionsLeft() const
{
    QMutexLocker lock(&ConnectionLock);
    return Connections.size() + LentConnections.size() + PingedIdle.size() + ReturnedWhilePinging.size()
           + ToReturn.size() + ToEnd.size() + InTransit;
}

void toConnection::askSettle()
{
    // the caller holds a use; the call carries its own
    toConnectionUse use = toConnectionUse::another(Life);
    toConnection *self = this;
    toConnectionDispatch::post([self, use] { self->settle(); });
}

void toConnection::settle()
{
    Q_ASSERT(QThread::currentThread() == thread());
    for (;;)
    {
        toConnectionSub *back = nullptr;
        QSet<toConnectionSub*> end;
        {
            QMutexLocker lock(&ConnectionLock);
            if (!ToReturn.isEmpty())
            {
                back = *ToReturn.begin();
                ToReturn.remove(back);
                ++InTransit;
            }
            else
            {
                end.swap(ToEnd);
                if (Sealed)
                    end.unite(Connections), Connections.clear();
                InTransit += end.size();
            }
        }
        if (back)
        {
            returnSub(back);
            continue;
        }
        if (end.isEmpty())
            break;
        for (toConnectionSub *sub : std::as_const(end))
        {
            toTestBarrier::at("session.end");
            delete sub;
        }
        QMutexLocker lock(&ConnectionLock);
        InTransit -= end.size();
    }
    if (SettleUse.held() && sessionsLeft() == 0)
        SettleUse.drop();
}

toConnection::~toConnection()
{
    // Only for a connection deleted without retire(), which nothing in TOra
    // does: what its pool holds is not left open on the server.
    {
        QMutexLocker life(&Life->Lock);
        Life->Sealed = Life->Closed = true;
        Life->Connection = nullptr;
    }
    for (QSet<toConnectionSub*> *set : { &Connections, &ToEnd, &ToReturn, &PingedIdle })
    {
        for (toConnectionSub *sub : std::as_const(*set))
            delete sub;
        set->clear();
    }
    delete pCache;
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

void toConnection::askBeforeClose(QObject *owner, std::function<bool()> ask)
{
    CloseAsks.append({ QPointer<QObject>(owner), std::move(ask) });
}

bool toConnection::closeWidgets(void)
{
    // what is not a tool is asked first: an answer may end it, so a copy is gone through
    for (const auto asks = CloseAsks; const auto &each : asks)
        if (each.first && !each.second())
            return false;
    CloseAsks.removeIf([](const auto &each) { return !each.first; });

    //for (QList<QPointer<QWidget> >::iterator i = Widgets.begin(); i != Widgets.end();  i++)
    QList<QPointer<QWidget>> widgets;
    for (auto *widget : std::as_const(Widgets))
        widgets.append(widget);
    for (const auto &guard : widgets)
    {
        QWidget *widget = guard.data();
        if (!widget || !Widgets.contains(widget))
            continue;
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
    QString sessionLabel(toConnectionSub *conn, quint64 &statement)
    {
        bool over = false;
        QString sql = conn->statement(statement, over).simplified();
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
        quint64 statement = 0;
        QMenu *sess = menu->addMenu(sessionLabel(conn, statement));
        QAction *cancel = new QAction(tr("Cancel the statement of this database session"), this);
        cancel->setData(VPtr<toConnectionSub>::asQVariant(conn));
        cancel->setProperty("session", conn->serial());
        cancel->setProperty("statement", statement);
        cancel->setProperty("cancels", true);
        sess->addAction(cancel);
        ConnectionActions.insert(cancel);
        connect(sess, &QMenu::triggered, this, &toConnection::commandCallback);
    }
    menu->addSeparator();
    QMenu *inactive = menu->addMenu(tr("Inactive connections"));
    inactive->setDisabled(true);
    for (const auto connectionsCopy = Connections; toConnectionSub*conn : connectionsCopy)
    {
        quint64 statement = 0;
        QMenu *sess = menu->addMenu(sessionLabel(conn, statement));
        QAction *close = new QAction(tr("Close this database session"), this);
        close->setData(VPtr<toConnectionSub>::asQVariant(conn));
        close->setProperty("session", conn->serial());
        close->setProperty("cancels", false);
        sess->addAction(close);
        ConnectionActions.insert(close);
        connect(sess, &QMenu::triggered, this, &toConnection::commandCallback);
    }
}

void toConnection::commandCallback(QAction *act)
{
    // The menu was made a while ago: the action is carried out only on the
    // session it was made for, and only if that session is still what the
    // menu showed: idle, or running the statement the menu named.
    toConnectionSub *wanted = VPtr<toConnectionSub>::asPtr(act->data());
    const int serial = act->property("session").toInt();
    const bool cancels = act->property("cancels").toBool();
    toConnectionSub *idle = nullptr;
    try
    {
        QMutexLocker lock(&ConnectionLock);
        const QSet<toConnectionSub*> &among = cancels ? LentConnections : Connections;
        // beginCancel: from here to endCancel the session starts no other
        // statement and is not given back, so the pool's lock is not held
        // while the server is told
        if (!among.contains(wanted) || wanted->serial() != serial
                || (cancels && !wanted->beginCancel(act->property("statement").toULongLong())))
        {
            lock.unlock();
            Utils::toStatusMessage(cancels ? tr("That statement is over by now.") : tr("That session is in use or closed by now."), false, false);
            return;
        }
        if (cancels)
        {
            lock.unlock();
            struct Ends
            {
                toConnectionSub *Session;
                ~Ends() { Session->endCancel(); }
            } ends{wanted};
            wanted->cancel();
        }
        else
        {
            Connections.remove(wanted);
            idle = wanted;
        }
    }
    catch (toConnection::exception const &e)
    {
        Utils::toStatusMessage(e);
    }
    catch (QString const &e)
    {
        Utils::toStatusMessage(e);
    }
    if (idle)
    {
        try
        {
            idle->close();
        }
        catch (...)
        {
        }
        delete idle;
    }
}

QString toConnection::label(bool version) const
{
    return name().isEmpty() ? description(version) : name();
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
            // PostgreSQL's and Oracle's are kept as toSQL compares them, "1807", "2300": shown as 18.7, 23.0
            static const QRegularExpression four("^\\d{4}$");
            if ((providerIs("QPSQL") || providerIs("Oracle")) && four.match(Version).hasMatch() && Version != QLatin1String("0000"))
                ret += QString::number(Version.left(2).toInt()) + QLatin1Char('.') + QString::number(Version.mid(2).toInt());
            else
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

toConnectionSub* toConnection::borrowSub(bool fresh)
{
    {
        QMutexLocker clock(&ConnectionLock);
        if (Sealed)
            throw qApp->translate("toConnection", "This connection is closed.");
        if (!fresh && !Connections.empty())
        {
            toConnectionSub* retval = *(Connections.begin());
            Connections.remove(retval);
            LentConnections.insert(retval);
            LoanCnt.fetchAndAddAcquire(1);
            Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");
            return retval;
        }
        ++InTransit;
    }
    // the login runs without the pool's lock
    toConnectionSub* retval = nullptr;
    try
    {
        toTestBarrier::at("session.login");
        if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_LOGIN_FAILS"))
            throw QStringLiteral("the test had the login fail");
        retval = addConnection();
    }
    catch (...)
    {
        bool sealed;
        {
            QMutexLocker clock(&ConnectionLock);
            --InTransit;
            sealed = Sealed;
        }
        // a closing connection waits for what is in transit
        if (sealed)
            askSettle();
        throw;
    }
    QMutexLocker clock(&ConnectionLock);
    --InTransit;
    if (Sealed)
    {
        // closed during the login: ended by the thread that opened it
        clock.unlock();
        delete retval;
        askSettle();
        throw qApp->translate("toConnection", "This connection is closed.");
    }
    LoanCnt.fetchAndAddAcquire(1);
    LentConnections.insert(retval);
    Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");
    return retval;
}

void toConnection::putBackSub(toConnectionSub *conn)
{
    {
        QMutexLocker clock(&ConnectionLock);
        Q_ASSERT_X( !Connections.contains(conn) , qPrintable(__QHERE__), "Invalid use of toConnectionSubLoan");
        LoanCnt.deref();
        Tracing.remove(conn);
        bool removed = LentConnections.remove(conn);
        Q_ASSERT_X(removed, qPrintable(__QHERE__), "Lent connection not found");
        Q_ASSERT_X(LoanCnt.loadAcquire() == LentConnections.size(), qPrintable(__QHERE__), "Invalid number of lent toConnectionSub(s)");

        // its ping is still out: returned when the ping is over
        if (Pinging.contains(conn))
        {
            ReturnedWhilePinging.insert(conn);
            return;
        }
        ++InTransit;
    }
    toTestBarrier::at("session.return");
    returnSub(conn);
}

void toConnection::returnSub(toConnectionSub *conn)
{
    // What happens to the session: ended here, as a session that is not kept
    // always was, or kept. A kept session of a closing connection is ended
    // by the interface thread, which is where the pool's sessions end.
    bool keep = false;
    // a cancel sent from the Session menu is still on its way
    conn->waitCancel();
    if (conn->isBroken())
    {
        // Sessions of unknown state are not probed (ORA-06543 after
        // debugging). Rollback is best effort because the session will close.
        try
        {
            conn->rollback();
        }
        catch (...)
        {
        }
    }
    else
    {
        // A failed rollback leaves the transaction state unknown. Smoke
        // tests can inject this failure.
        bool clean = false;
        try
        {
            if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_POOL_ROLLBACK_FAILS"))
                throw QStringLiteral("the test had the rollback of a returned session fail");
            toTestBarrier::at("session.rollback");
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
        keep = clean && !conn->isBroken() && !conn->isAltered()
               && !(conn->schemaSwitched() && getTraits().schemaResetSQL(*this).isEmpty());
    }

    bool sealed = false;
    {
        QMutexLocker clock(&ConnectionLock);
        const int limit = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt();
        if (keep && (Sealed ? IdleAtSeal : Connections.size()) >= limit)
            keep = false;
        if (keep && Sealed)
        {
            ++IdleAtSeal;
            ToEnd.insert(conn);
        }
        else if (keep)
            Connections.insert(conn);
        --InTransit;
        sealed = Sealed;
    }
    if (!keep)
    {
        delete conn;
    }
    if (sealed)
        askSettle();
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
    if (KeepAliveRunning.load())
        return;
    // the round keeps the connection until it has put every session back
    toConnectionUse round = toConnectionUse::ifOpen(*this);
    if (!round.held())
        return;
    LastKeepAlive.start();

    // the idle sessions of the pool, taken out of it meanwhile, and the lent
    // ones no query of TOra's is on (a worksheet holding its session)
    QList<toConnectionSub*> pooled, lent;
    {
        QMutexLocker clock(&ConnectionLock);
        for (toConnectionSub *conn : std::as_const(Connections))
            pooled << conn;
        PingedIdle.unite(Connections);
        Connections.clear();
        for (toConnectionSub *conn : std::as_const(LentConnections))
            if (!conn->query() && !Tracing.contains(conn))
                lent << conn;
        for (toConnectionSub *conn : std::as_const(lent))
            Pinging.insert(conn);
    }
    if (pooled.isEmpty() && lent.isEmpty())
        return;

    KeepAliveRunning = true;
    toConnection *self = this;
    QThread *thread = QThread::create([self, round, pooled, lent]
    {
        for (toConnectionSub *conn : pooled + lent)
        {
            if (self->Abort)
                break;
            try
            {
                conn->keepAlive();
            }
            catch (...)
            {
            }
        }
        toTestBarrier::at("ping.done");
        QList<toConnectionSub*> gone;
        {
            QMutexLocker clock(&self->ConnectionLock);
            for (toConnectionSub *conn : pooled)
            {
                self->PingedIdle.remove(conn);
                // closed by the server all the same: a new one is opened when needed
                if (conn->isBroken())
                    gone << conn;
                else if (self->Sealed)
                    self->ToEnd.insert(conn);
                else
                    self->Connections.insert(conn);
            }
            for (toConnectionSub *conn : lent)
            {
                self->Pinging.remove(conn);
                // given back meanwhile: returned where TOra's messages may be shown
                if (self->ReturnedWhilePinging.remove(conn))
                    self->ToReturn.insert(conn);
            }
            self->InTransit += gone.size();
        }
        for (toConnectionSub *conn : std::as_const(gone))
        {
            delete conn;
        }
        if (!gone.isEmpty())
        {
            QMutexLocker clock(&self->ConnectionLock);
            self->InTransit -= gone.size();
        }
        self->KeepAliveRunning = false;
        self->askSettle();
        toTestBarrier::at("ping.queued");
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void toConnection::allExecute(QString const& sql)
{
}
