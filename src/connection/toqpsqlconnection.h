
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

#ifndef __QPSQL_CONNECTION__
#define __QPSQL_CONNECTION__

#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "connection/toqsqlconnection.h"

#include <QtCore/QMutex>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtSql/QSqlDatabase>
#include <atomic>

class toQPSqlConnectionImpl: public toQSqlConnectionImpl
{
        friend class toQPSqlProvider;
    protected:
        toQPSqlConnectionImpl(toConnection &conn);
    public:
        /** Create a new connection to the database. */
        virtual toConnectionSub *createConnection(void);

        /** Close a connection to the database. */
        virtual void closeConnection(toConnectionSub *);
    private:
};

#ifdef TORA_HAVE_LIBPQ
struct pg_conn;
struct pg_cancel;
#endif

/** A session of PostgreSQL. TOra's sessions work as on Oracle: what a
 *  statement changes waits for Commit or Rollback, and a failed statement
 *  undoes itself alone.
 *
 *  PostgreSQL runs each statement by itself unless the client opens a
 *  transaction, and after an error in a transaction it refuses everything
 *  until a ROLLBACK. So a statement that may change something opens one
 *  with BEGIN when none is open, and in an open transaction each statement
 *  runs behind a savepoint that is rolled back to if it fails. A statement
 *  that only reads runs by itself when no transaction is open: it holds no
 *  snapshot and leaves nothing to commit.
 *
 *  DDL is a statement like any other, as PostgreSQL has it: it joins the
 *  transaction and waits for the commit. A session of the pool rolls back
 *  when it is given back, so a tool that runs DDL commits it.
 *
 *  What the user types to control the transaction (BEGIN, COMMIT,
 *  SAVEPOINT ...) is passed on untouched, and statements PostgreSQL
 *  refuses in a transaction (VACUUM, CREATE DATABASE ...) open none. */
class toQPSqlConnectionSub : public toQSqlConnectionSub
{
        friend class toQPSqlConnectionImpl;
        typedef toQSqlConnectionSub super;
    public:
        toQPSqlConnectionSub(toConnection const& parent, QString const& dbname);
        ~toQPSqlConnectionSub();

        /** Stops the statement running in this session: through libpq's
         *  cancel request where TOra was built with libpq, else with
         *  pg_cancel_backend() from a session of its own. Never takes this
         *  session's lock. */
        void cancel(void) override;

        /** Close connection. */
        void close(void) override
        {
            throw QString("Not implemented yet: toQPSqlConnectionSub::close");
        }

        void commit() override;
        void rollback() override;
        /** A transaction is open that holds work to commit. TOra opens one
         *  before every statement, as psql does with AUTOCOMMIT off; one
         *  opened for a statement that reads is ended again once the server
         *  says that nothing was written in it (see afterRead). */
        bool hasTransaction() override;
        void keepAlive() override;

        /** RAISE NOTICE and the server's other notices, as libpq passes
         *  them on (TOra built with libpq; else none) */
        QStringList takeNotices() override;

        /** The session's first schema. A server from 18 on reports its
         *  search path when it changes, and the schema is asked for only
         *  then; an older one is asked after each statement of a session
         *  lent for a schema. Not asked while the transaction has failed.
         *  TOra built with libpq; else not known. */
        QString schemaNow(bool lentForSchema) override;

        QString version() override;
        toQueryParams sessionId() override;

    private:
        queryImpl* driverQuery(toQueryAbstr *query) override;
    public:

        toQAdditionalDescriptions* decribe(toCache::ObjectRef const&) override
        {
            throw QString("Not implemented yet: toQPSqlConnectionSub::describe");
        }

        /** Before a statement runs, under the session lock: BEGIN or a
         *  savepoint, as the class comment says */
        void beforeStatement(QSqlDatabase &db, const QString &sql);
        /** After it ran, under the session lock: a failed statement is
         *  undone alone */
        /** @return not empty: the statement ran, and this is to be said as
         *  its failure (a COMMIT the server answered with a rollback) */
        QString afterStatement(QSqlDatabase &db, bool failed, const QString &sql);

        /** The rows of a statement ended in an error, or were given up
         *  with a cancel: the statement is undone alone, as one that failed
         *  when it started, also when the cancel came after it ended on the
         *  server. Under the session lock.
         * @param statement statement() as it was when the statement started;
         *        nothing is done when another has started since
         * @param failed an error ended the rows */
        void afterRows(QSqlDatabase &db, quint64 statement, bool failed);
        /** The user's Cancel and Undo: the statement is rolled back alone,
         * whether or not its rows had all come. False, with why, when that
         * could not be done or was not confirmed. */
        bool undoStatement(QSqlDatabase &db, quint64 statement, QString &why);
#ifdef TORA_HAVE_LIBPQ
        /** libpq's connection under Qt's, or null */
        pg_conn *handle();
#endif
        quint64 statement() const
        {
            return Statement;
        }

        /** The rows of a statement are read, or it had none. A transaction
         *  TOra opened for a statement that looks like a read is ended when
         *  the server has assigned it no transaction id: nothing was written
         *  in it, whatever the statement called. Else it stays open, to
         *  commit or roll back. Under the session lock. */
        void afterRead(QSqlDatabase &db, quint64 statement);

        /** The rows of the statement running met a limit: why it may have
         *  written, so that a cancel could undo something, or empty when
         *  canceling it undoes nothing. Called on the thread running the
         *  statement, without the session's lock (the session is busy);
         *  whether its transaction has an id is asked from a session of
         *  its own, and a question that fails counts as a write. */
        QString mayHaveWritten(const QString &sql);

        /** Whether the server closed the session (the connection is bad,
         *  terminated, idle_session_timeout, idle_in_transaction_session_timeout).
         *  The session is then marked broken and holds no transaction */
        bool gone(const QSqlError &error);

    private:
        enum Status { Idle, Busy, InTransaction, Failed };
        /** Where the session stands: from libpq where TOra has it, else
         *  as TOra kept count */
        Status status();

        int nativeVersion();
        int nativeSessionId();

        bool Open = false;        // a transaction is open (as TOra kept count)
        bool Aborted = false;     // ... and failed: PostgreSQL waits for a ROLLBACK
        bool Savepoint = false;   // TOra's savepoint of the statement before is set
        bool Began = false;       // TOra opened the transaction for the statement running
        bool Guarded = false;     // the statement running is behind TOra's savepoint
        std::atomic<bool> Earlier{false};     // the statement running has work before it in the transaction
        quint64 Statement = 0;    // counts the statements started
        bool WasFailed = false;   // the transaction had failed when the statement running began
        // PostgreSQL undoes a SET with the transaction, or the part of it,
        // that it was made in. TOra's own statements that put the session on
        // a schema or back (the traits' two forms; what the user types to
        // set a path is the user's, and left to the server) are counted in
        // the open transaction, the last one kept to be run again.
        QString PathSql;
        int PathCount = 0;
        // the user's savepoints that stand, oldest first, each with
        // PathCount as it was when the savepoint was set
        QList<QPair<QString, int> > Savepoints;
        static QString savepointName(const QStringList &tokens);
        /** The transaction is over.
         * @param undone by a rollback: the session is put where TOra takes it to be */
        void pathAtEnd(QSqlDatabase &db, bool undone);
        /** The server takes a SET of the user's back with a rollback, and a
         * SET LOCAL with any end: the schema known of the session is asked anew. */
        void schemaAtEnd();
        /** After ROLLBACK TO a savepoint of the user's */
        void pathAfterRollbackTo(QSqlDatabase &db, const QString &savepoint);
        void pathAgain(QSqlDatabase &db);
        /** A COMMIT the server refused: the transaction is over, rolled back */
        void endedByServer(QSqlDatabase &db);
        bool Unsettled = false;   // TOra opened the transaction for a statement that looks like a read:
                                  // whether it wrote is asked of the server when its rows are read
        /** Asks, and ends the transaction that wrote nothing */
        void settle(QSqlDatabase &db);
        void afterStatementNoted(QSqlDatabase &db, bool failed, const QString &sql);
        static QString outsideName(const QStringList &words);
        static QString rolledBackAtCommit();
        QString SaidAfter;
        bool UserBegan = false;   // the user opened the transaction (BEGIN, START TRANSACTION)
#ifdef TORA_HAVE_LIBPQ
        pg_cancel *Cancel = nullptr;
        // libpq's notice processor: called in the thread running the statement
        static void noticed(void *session, const char *message);
#endif
        QMutex NoticeLock;
        QStringList Notices;  // at most MostNotices, the oldest dropped
        static constexpr int MostNotices = 10000;
};

#endif
