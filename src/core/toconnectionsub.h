#pragma once

#include <atomic>
#include "core/tocache.h"
#include "core/toqvalue.h"
#include "core/tora_export.h"
#include "core/toconnectionlife.h"

#include <QtCore/QWaitCondition>
#include <QtCore/QDateTime>

class queryImpl;
class toQueryAbstr;

/** This class is an abstract definition of an actual connection to a database.
 * Each @ref toConnection object can have one or more actual connections to the
 * database depending on long running queries. Normally you will never need to
 * bother with this class if you aren't creating a new database provider
 * (@ref toConnectionProvider).
 */
class TORA_EXPORT toConnectionSub
{
	friend class toQueryAbstr;
    public:

        /** Create connection to database. */
        toConnectionSub() : Query(NULL), Broken(false), Initialized(false), mutex(), OpenedOn(toSessionTrace::thread()), Serial(NextSerial.fetchAndAddRelaxed(1)) { Open.ref(); }

        /** Close connection. */
        virtual ~toConnectionSub() { Open.deref(); toSessionTrace::ended(OpenedOn); }

        /** How many sessions TOra holds at this moment, over all
         * connections (for the smoke test: a closed connection leaves none). */
        static int open() { return Open.loadAcquire(); }

        // GETTERS

        /** Query current running on connection or NULL. */
        inline toQueryAbstr *query()
        {
            return Query.load();
        }

        /** A number no other session of this run has: an address is used
         * again when a session has gone. */
        int serial() const { return Serial; }

        /** Get time when last query on this connection has finished */
        inline QDateTime lastUsed(void)
        {
            return LastUsed;
        }

        // SETTERS

        /** Set query currently running on connection. NULL means none. */
        inline void setQuery(toQueryAbstr *query)
        {
            Query = query;
        }

        // ACTIONS

        /** Cancel anything running on this sub. */
        virtual void cancel(void) { };

        /** Close connection. */
        virtual void close(void) = 0;

        virtual void commit(void) = 0;
        virtual void rollback(void) = 0;

        virtual QString version() = 0;

        virtual toQueryParams sessionId() = 0;

        virtual bool hasTransaction();

        /** Firewall Mode (Preferences, Database): a small round trip to the
         * server, so that neither the server (MySQL's wait_timeout) nor a
         * firewall closes a session that sits idle. Called in a thread of its
         * own and only while no query of TOra's is on the session; a session
         * busy all the same is left alone. A session found closed is marked
         * broken. Changes nothing: opens no transaction. */
        virtual void keepAlive() {}

        /** How this session reads text now: toScriptSplit::TextMode flags.
         *  MySQL's sql_mode decides it; nothing elsewhere. */
        virtual int textModes() const
        {
            return 0;
        }

        /** Whether the database commits each change of this session as its
         *  statement ends (MySQL's autocommit, switched on in the session
         *  itself; TOra opens its sessions with it off). */
        virtual bool commitsEachStatement() const
        {
            return false;
        }

        /** The transaction this session opens next sees at each statement
         * what is committed then (READ COMMITTED), not the picture its first
         * read took: for that one transaction, the session's own level
         * stays. Called while no transaction is open. Nothing to do where
         * sessions are opened reading so (Oracle, PostgreSQL). */
        virtual void readCommittedNext() {}

        /** What the server itself says of this session's transaction, not a
         * reading of the statements sent: 1 one is open, 0 none is, -1 the
         * server does not say or could not be asked. After an error this
         * tells whether the error took the whole transaction with it. */
        virtual int serverTransaction()
        {
            return -1;
        }

        /** Whether a transaction is open, changes or not: a session given
         * back to the pool with one is rolled back. Where a query holds
         * locks or a snapshot until the transaction ends (MySQL with
         * autocommit off) that is after any statement; else as hasTransaction(). */
        virtual bool transactionOpen()
        {
            return hasTransaction();
        }

        /** The schema the session is in after a statement, as the server
         * has it: what it told the client library, or its answer to a
         * question where nothing else tells and the session was lent for a
         * schema. Empty: not known here.
         * @param lentForSchema a statement may be spent on the answer */
        virtual QString schemaNow(bool lentForSchema)
        {
            Q_UNUSED(lentForSchema);
            return QString();
        }

        /** The messages the server sent this session since the last call,
         * oldest first, and forgets them: PostgreSQL's notices (RAISE
         * NOTICE, INFO, WARNING). Oracle's DBMS_OUTPUT is read with a
         * statement instead; other sessions have none. */
        virtual QStringList takeNotices()
        {
            return QStringList();
        }

        virtual queryImpl* createQuery(toQueryAbstr *query) = 0;

        /** get additional details about db object */
        virtual toQAdditionalDescriptions* decribe(toCache::ObjectRef const&) = 0;

        /** resolve object name (synonym) */
        virtual toCache::ObjectRef resolve(toCache::ObjectRef const& objectName)
        {
            return objectName;
        };

        /** Set time when last query on this connection has finished to "now" */
        inline void setLastUsed(void)
        {
            LastUsed = QDateTime::currentDateTime();
        }

        inline bool isBroken()
        {
            return Broken;
        }

        /** The session is not to be lent again: it is closed when it is given back */
        inline void setBroken()
        {
            Broken = true;
        }

        /** A statement of the user's that changes the state of the session
         * (ALTER SESSION, SET, USE, a PL/SQL block ...) ran in it. Nothing
         * puts a session back as it was, so such a session is never lent
         * to anybody else: it is closed when it is given back.
         * @param altered false only by whoever set it, once the server has
         * confirmed that its one setting is back */
        inline void setAltered(bool altered = true)
        {
            Altered = altered;
        }

        inline bool isAltered() const
        {
            return Altered;
        }

        /** A loan with a schema has switched the session to it, and
         * nothing has put it back since: see toConnectionTraits::schemaResetSQL() */
        inline void setSchemaSwitched(bool switched)
        {
            SchemaSwitched = switched;
        }

        inline bool schemaSwitched() const
        {
            return SchemaSwitched;
        }

        /** True while TOra's own schema statement runs on the session. A
         * user may type the same text; a provider that has to tell the two
         * apart asks here. Set through toSchemaStatement. */
        inline bool schemaStatement() const
        {
            return SchemaStatement;
        }

        inline bool isInitialized()
        {
            return Initialized;
        }

        inline void setInitialized(bool initialized)
        {
            Initialized = initialized;
        }

        inline QString const& schema() const
        {
            return Schema;
        }

        inline void setSchema(QString const& schema)
        {
            Schema = schema;
        }

        QString lastSql() const
        {
			QMutexLocker l(&mutex);
        	return LastSql;
        }

        /** A statement starts: its text for the Session menu. Waits while a
         * cancel meant for the statement before is on its way to the server.
         * @return the number of this statement, for ended() and beginCancel() */
        quint64 started(QString const& sql)
        {
            QMutexLocker l(&mutex);
            while (Canceling)
                CancelOver.wait(&mutex);
            LastSql = sql;
            Over = false;
            return ++Statement;
        }

        /** That statement is over, unless a later one has taken its place */
        void ended(quint64 statement)
        {
            QMutexLocker l(&mutex);
            if (Statement == statement && !Over)
            {
                Over = true;
                LastSql += '#';   // the Session menu reads "#" as "over"
            }
        }

        /** The last statement's text, its number and whether it is over, as of one moment */
        QString statement(quint64 &number, bool &over) const
        {
            QMutexLocker l(&mutex);
            number = Statement;
            over = Over || Statement == 0;
            return LastSql;
        }

        /** A cancel is about to be sent for that statement.
         * @return false when it is over or another has started: nothing is to be sent.
         * After true, endCancel() must follow: no statement starts on the
         * session, and the session is not given back, in between. */
        bool beginCancel(quint64 statement)
        {
            QMutexLocker l(&mutex);
            if (Statement != statement || Over || Canceling)
                return false;
            Canceling = true;
            return true;
        }

        void endCancel()
        {
            QMutexLocker l(&mutex);
            Canceling = false;
            CancelOver.wakeAll();
        }

        void waitCancel()
        {
            QMutexLocker l(&mutex);
            while (Canceling)
                CancelOver.wait(&mutex);
        }

        /** The session runs no query any more, if it was that one */
        void clearQuery(toQueryAbstr *query)
        {
            Query.compare_exchange_strong(query, nullptr);
        }

    protected:
        void setLastSql(QString const& last)
        {
        	QMutexLocker l(&mutex);
        	LastSql = last;
        	LastSql.remove('\'');
        }

        // written by the thread that runs the statement, asked by others
        // whether there is one; the object behind it is that thread's alone
        std::atomic<toQueryAbstr*> Query;
        bool Broken, Initialized;
        bool Altered = false;
        bool SchemaSwitched = false;
        bool SchemaStatement = false;
        friend class toSchemaStatement;
        QString Schema;
        QDateTime LastUsed; // last time this db connection was actually used

        mutable QMutex mutex;
        QWaitCondition CancelOver;
        quint64 Statement = 0;
        bool Over = false;
        bool Canceling = false;
        const int OpenedOn;     // toSessionTrace::thread() of the thread that opened it
        const int Serial;
        static QAtomicInt Open;
        static QAtomicInt NextSerial;
        QString LastSql;
};

/** Marks the statement run while it lives as TOra's own schema statement
 * (toConnectionTraits::schemaSwitchSQL(), schemaResetSQL()). */
class toSchemaStatement
{
    public:
        explicit toSchemaStatement(toConnectionSub &session) : Session(session)
        {
            Session.SchemaStatement = true;
        }
        ~toSchemaStatement()
        {
            Session.SchemaStatement = false;
        }
        toSchemaStatement(const toSchemaStatement &) = delete;
        toSchemaStatement &operator=(const toSchemaStatement &) = delete;
    private:
        toConnectionSub &Session;
};

