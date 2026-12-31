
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

#ifndef TOCONNECTION_H
#define TOCONNECTION_H

#include "core/tora_export.h"
#include "core/topasswordmask.h"
#include "core/toconfenum.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionlife.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <functional>
#include <QtCore/QSet>
#include <QtCore/QMap>
#include <QtCore/QMetaType>
#include <QtCore/QMutex>
#include <QtCore/QTimer>
#include <QtCore/QThread>
#include <QtCore/QElapsedTimer>
#include <QtCore/QVariant>
#include <QtCore/QDateTime>
#include <QtCore/QAtomicInt>
#include <QtCore/QVariant>
#include <QtCore/QMutex>

#include <atomic>

class QWidget;
class QAction;
class QMenu;

class toConnectionSub;
class toConnectionTraits;
class toCache;           // defined in tocache.h
class toQuery;           // defined in toquery.h
class queryImpl;         // defined in toqueryimpl.h
class toConnectionSubLoan;
class toSQL;

/** Represent a database connection in TOra. Observe that this can mean several actual
 * connections to the database as queries that are expected to run a long time are sometimes
 * executed in their own connection to make sure the interface doesn't lock up for a long time.
 *
 * NOTE: this class has no virtual methods and is not designed to be sub-classed.
 * Insted of this it uses helper class @ref toConnetionsImpl. Sub-class of toConnectionImpl is provided by @ref toConnectionProvider.
 *
 * This class serves as a wrapper around multiple instances of @ref toConnectionSub. An instance of @ref toConnectionSub
 * is returned by sub-class of @ref toConnetionsImpl.
 */
class toConnection : public QObject
{
        Q_OBJECT;

        friend class toQueryAbstr;
        friend class toCache;
        friend class toCacheWorker;
        friend class toResultModel;
    signals:
        /** The connection is about to go, and everything of it still works:
         *  sessions borrowed from it are to be given back now, at once.
         *  (QObject::destroyed comes too late for that: the connection is
         *  gone by then.) */
        void closing();
    public:
        /** Create a new connection.
         * @param provider Which database provider to use for this connection.
         * (See @ref to toDatabaseConnection)
         * @param user User to connect to the database with.
         * @param password Password to connect with.
         * @param host Host to connect to the database with.
         * @param database Database to connect to.
         * @param schema Default schema to switch to.
         * @param color Highlighting color for GUI widgets
         * @param options Options used to connect to the database with.
         */
        toConnection(const QString &provider, const QString &user, const QString &password,
                     const QString &host, const QString &database, const QString &schema,
                     const QString &color,
                     const QSet<QString> &options);

        toConnection(const toConnectionOptions &opts);

        /** Create a copy of a connection. Will not cache objects, so objects will never be available
         *  in a subconnection (not needed anymore)
         * @param conn Connection to copy.
         */
        toConnection(const toConnection &conn) = delete;

        /** Destroy connection.
         */
        virtual ~toConnection();

        // GETTERS
        /** Get provider name of connection. */
        inline QString const& provider() const
        {
            return Provider;
        }
        /** MariaDB, through the MySQL provider: its version names it */
        inline bool mariaDb() const
        {
            return Provider == QLatin1String("QMYSQL") && Version.contains(QLatin1String("MariaDB"), Qt::CaseInsensitive);
        }

        inline bool providerIs(const char* prov) const
        {
            return Provider == prov;
        }

        /** Get the options for the connection. */
        inline QSet<QString> const& options() const
        {
            return Options;
        }

        /** Get the options for the connection. */
        inline toConnectionOptions const& connectionOptions() const
        {
            return ConnectionOptions;
        }

        /** Get username of connection. */
        inline QString const& user() const
        {
            return User;
        }

        /** Get password of connection.  */
        QString password() const
        {
            QMutexLocker lock(&PasswordLock);
            return Password;
        }

        /** Get host of connection. */
        inline QString const& host() const
        {
            return Host;
        }

        /** Get database of connection. */
        inline QString const& database() const
        {
            return Database;
        }

        /** Get schema of connection. */
        inline QString const& defaultSchema() const
        {
            return Schema;
        }

        /** The schema a session works in when none was chosen: the user on
         *  Oracle, the database connected to on MySQL, current_schema() on
         *  PostgreSQL (the first schema of the search path that exists,
         *  public as a rule: no schema there need bear the user's name).
         *  Asked of the database once, then kept. */
        QString ownSchema();

        /** Get color name for connection. */
        inline QString const& color() const
        {
            return Color;
        }

        /** The name the user gave the connection, empty when none. */
        inline QString const& name() const
        {
            return ConnectionOptions.name;
        }

        inline void setName(QString const& name)
        {
            ConnectionOptions.name = name.simplified();
        }

        /** What to show the user for this connection: its name, else its
         *  description. Never a key: settings, the keychain and the local
         *  index go by the address. */
        QString label(bool version = false) const;

        /** Get version string for connection. */
        inline const QString &version() const
        {
            return Version;
        }

        /** Get a description of this connection.
         * @version Include version in returned string.
         */
        QString description(bool version = true) const;

        /** Get a list of currently running SQLs */
        QList<QString> running(void) const;

        /** Return the connection most closely associated with a widget. Currently connections are
        * only stored in toToolWidgets.
        * @return Reference toConnection object closest to the current.
        */
        static toConnection& currentConnection(QObject *widget);

        inline toCache& getCache()
        {
            return *pCache;
        }

        inline toCache const& getCache() const
        {
            return *pCache;
        }

        /** How a session of this connection reads text when nothing has
         *  changed its settings: toScriptSplit::TextMode flags */
        int textModes() const
        {
            return pConnectionImpl ? pConnectionImpl->textModes() : 0;
        }

        inline toConnectionTraits const& getTraits() const
        {
            return *pTrait;
        }

        // SETTERS

        /** Change password of connection. */
        inline void setPassword(QString const& pwd)
        {
            QMutexLocker lock(&PasswordLock);
            Password = pwd;
            ConnectionOptions.password = pwd;
        }

        /** The user's password was changed at the server, on the interface
         * thread: new sessions log in with it, those of other open
         * connections of the same login too, and where the keychain holds
         * the old one it gets the new one. */
        TORA_EXPORT void passwordChanged(const QString &fresh);

        /** Set connection's current (default) schema. */
        void setDefaultSchema(QString const & schema);

        /** set connections' color */
        inline void setColor(QString const& color)
        {
            Color = color;
        }

        // ACTIONS
        /** Execute a statement without caring about the result.
         * @param sql SQL to execute
         * @param params Parameters to pass to query.
         */
        void allExecute(QString const& sql);

        /** Commit connection implementation */
        void commit(toConnectionSub *sub);

        /** Commit all connections. */
        void commit(void);

        /** Rollback connection implementation */
        void rollback(toConnectionSub *rollback);

        /** Try to close all the widgets associated with this connection.
         * @return True if all widgets agreed to close.
         */
        bool closeWidgets(void);

        /** Starts what a connection does by itself (keep-alive, what the
         *  login can read). Called once the connection is accepted. */
        void activate();

        /** Ends the connection: closes its tools, lets nothing new start,
         *  ends its idle sessions. The object is deleted when its last use
         *  is gone. False, and nothing changed, when a tool refused. */
        bool retire();

        /** Sessions lent or on their way back. */
        int sessionsOut() const;

        /** Where its sessions are and how many uses it has, for a log line. */
        QString sessionsWhere() const;

        /** Sessions, in any state, not yet ended. */
        int sessionsLeft() const;

        std::shared_ptr<toConnectionLife> life() const
        {
            return Life;
        }

        /**
         * Add a object that uses this connection. This is needed to ensure that all widgets
         * that make use of a connection are destroyed when the connection is closed. Usually
         * tool windows need to call this function.
         *
         * @param widget The widget to add to the connection.
         */
        void addWidget(QWidget *widget);

        /**
         * Remove a widget from this connection. Should be called by the destructor of the
         * widget that has called addWidget.
         *
         * @see addWidget
         * @param widget Widget to remove from the widget list.
         */
        void delWidget(QWidget *widget);

        /**
         * Something that is not a tool but may hold the user's work on this
         * connection (a dialog with rows not committed) is asked before the
         * connection closes, with the tools: when it answers false the
         * connection stays open.
         *
         * @param owner the question is asked while this object lives
         * @param ask closes what there is to close; false when the user says no
         */
        void askBeforeClose(QObject *owner, std::function<bool()> ask);

        void connectionsMenu(QMenu*);

        /** Try to stop all running queries. */
        void cancelAll(void);

        // NESTED CLASSES - types

        /** Class that could be used to throw exceptions in connection errors. Must use if you
         * want to indicate error offset.
         */
        class exception : public QString
        {
                int Offset, Line, Column;
            public:
                /** What the error did to the session's transaction, where
                 *  the server tells: RolledBack, undone as a whole (the
                 *  victim of a deadlock); Ended, the session had one before
                 *  and has none now, and the server does not say which way
                 *  it went (a statement that commits before it runs, then
                 *  fails). */
                enum Transaction { NotSaid, RolledBack, Ended };
            private:
                Transaction How = NotSaid;
                QString State;
                bool LockWaitEnded = false;
            public:
                /** Create an empty exception */
                inline exception() : QString(), Offset(-1), Line(-1), Column(-1) {}

                /** Create an exception with a string description. */
                inline exception(const QString &str, int offset = -1, int line = -1, int column = -1)
                    : QString(toPasswordMask::mask(str)) // an error quotes its statement: no password in it
                    , Offset(offset)
                    , Line(line)
                    , Column(column)
                {}

                /** Get the offset of the error of the current statement. */
                inline int offset(void) const
                {
                    return Offset;
                }

                inline int line() const
                {
                    return Line;
                }

                inline int column() const
                {
                    return Column;
                }

                Transaction transaction() const
                {
                    return How;
                }

                /** The SQLSTATE the server gave with the error, where the
                 *  provider has it: asked in place of a search of the text,
                 *  which holds the server's own words. Empty otherwise. */
                const QString &sqlState() const
                {
                    return State;
                }

                exception &state(const QString &code)
                {
                    State = code;
                    return *this;
                }

                /** Whether the server gave up waiting for a lock that another
                 *  session holds: said by the provider, from the server's
                 *  own code for it. */
                bool lockWaitEnded() const
                {
                    return LockWaitEnded;
                }

                exception &lockWaitEnded(bool ended)
                {
                    LockWaitEnded = ended;
                    return *this;
                }

                /** The sentence that says it; empty for NotSaid. */
                static QString endedText(Transaction how);

                /** Notes it and adds the sentence, on a line of its own:
                 *  whoever shows the error shows it too. */
                exception &ended(Transaction how)
                {
                    How = how;
                    if (how != NotSaid)
                        append(QLatin1Char('\n') + endedText(how));
                    return *this;
                }
        };

        /** This class is an abstract baseclass to actually implement the communication with the
         * database(@ref toConnectionProvider).
         * (See also @ref toQueryAbstr::queryImpl and @ref toConnectionProvider)
         */
        class connectionImpl
        {
                toConnection &_pConnection;
            public:
                /** Get the parent connection object of this connection. */
                toConnection& parentConnection(void)
                {
                    return _pConnection;
                }

                /** Create a new connection implementation for a connection.
                 * @param conn Connection to implement.
                 */
                connectionImpl(toConnection &conn) : _pConnection(conn) {}

                /** Destructor. */
                virtual ~connectionImpl() {}

                /** Create a new connection to the database. */
                virtual toConnectionSub* createConnection(void) = 0;

                /** Close a connection to the database. */
                virtual void closeConnection(toConnectionSub *) = 0;

                /** toConnectionSub::textModes() of a session as it is opened */
                virtual int textModes() const
                {
                    return 0;
                }
        };

    protected:
        std::atomic<bool> Abort;
        mutable QMutex ConnectionLock;

    private slots:
        /** Firewall Mode: pings the sessions of this connection that are
         *  idle, in a thread of their own */
        void keepAlive();
        /** One round of pings at once, whatever the preference and the
         *  time of the last round (the smoke test) */
        void keepAliveNow();

    private:
        void startKeepAlive();
        /** A session given back: rolled back, then kept for later or ended.
         *  Called without the pool's lock, the session counted in InTransit. */
        void returnSub(toConnectionSub *conn);
        /** Interface thread: returns and ends what waits for it; on a sealed
         *  connection ends the idle sessions too and lets go when none is left. */
        void settle();
        void askSettle();
        QTimer *KeepAliveTimer = nullptr;
        std::atomic<bool> KeepAliveRunning{false};
        QElapsedTimer LastKeepAlive;
        // Under ConnectionLock a session is in exactly one of Connections,
        // LentConnections, PingedIdle, ReturnedWhilePinging, ToReturn, ToEnd,
        // or counted in InTransit. Pinging marks lent sessions being pinged.
        QSet<toConnectionSub*> Tracing;
        QSet<toConnectionSub*> Pinging, PingedIdle, ReturnedWhilePinging, ToReturn, ToEnd;
        int InTransit = 0;
        bool Sealed = false;
        int IdleAtSeal = 0;         // what the pool would hold had it not been sealed
        std::shared_ptr<toConnectionLife> Life;
        toConnectionUse SettleUse;  // held from retire until no session is left

    private slots:
        void commandCallback(QAction *);

    private:

        // Utility class to store any pointer inside QVariant
        // http://blog.bigpixel.ro/2010/04/storing-pointer-in-qvariant/
        // TODO move this into Utils namespace
        template <class T> class VPtr
        {
            public:
                static T* asPtr(QVariant v)
                {
                    return  (T *) v.value<void *>();
                }

                static QVariant asQVariant(T* ptr)
                {
                    return QVariant::fromValue((void *) ptr);
                }
        };

        toConnectionSub* borrowSub(bool fresh = false);
        void putBackSub(toConnectionSub*);
        friend class toConnectionSubLoan;

        toConnectionSub* addConnection(void);
        void closeConnection(toConnectionSub *sub);

        QString Provider;
        QString User;
        QString Password;
        mutable QMutex PasswordLock;    // read by the threads that open a session
        QString Host;
        QString Database;
        QString Schema;
        QString OwnSchema;   // ownSchema(), once known
        QString Version;
        QString Color;
        QSet<QWidget*> Widgets;
        QList<QPair<QPointer<QObject>, std::function<bool()>>> CloseAsks;
        QSet<QString> Options;
        QSet<toConnectionSub*> Connections, LentConnections;
        connectionImpl *pConnectionImpl;
        toConnectionTraits *pTrait;
        toConnectionOptions ConnectionOptions;
        toCache *pCache;
        QAtomicInt LoanCnt;
        QSet<QAction*> ConnectionActions;
}; // toConnection

Q_DECLARE_METATYPE(toConnection::exception);

#endif

