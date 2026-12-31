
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

#pragma once

#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QSet>
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "connection/toqsqlconnection.h"

#include <QtCore/QString>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>

#include <atomic>
#include <memory>

// MySQL datatypes (From mysql_com.h)
enum enum_field_types { FIELD_TYPE_DECIMAL, FIELD_TYPE_TINY,
                        FIELD_TYPE_SHORT, FIELD_TYPE_LONG,
                        FIELD_TYPE_FLOAT, FIELD_TYPE_DOUBLE,
                        FIELD_TYPE_NULL, FIELD_TYPE_TIMESTAMP,
                        FIELD_TYPE_LONGLONG, FIELD_TYPE_INT24,
                        FIELD_TYPE_DATE, FIELD_TYPE_TIME,
                        FIELD_TYPE_DATETIME, FIELD_TYPE_YEAR,
                        FIELD_TYPE_NEWDATE,
                        FIELD_TYPE_ENUM = 247,
                        FIELD_TYPE_SET = 248,
                        FIELD_TYPE_TINY_BLOB = 249,
                        FIELD_TYPE_MEDIUM_BLOB = 250,
                        FIELD_TYPE_LONG_BLOB = 251,
                        FIELD_TYPE_BLOB = 252,
                        FIELD_TYPE_VAR_STRING = 253,
                        FIELD_TYPE_STRING = 254
                      };

// The stored functions the login sees: one list for all sessions of a
// connection.
struct toQMySqlFunctions
{
    QMutex Lock;
    QSet<QString> Names;    // in upper case
    QElapsedTimer Read;     // since they were read, or since that failed
    bool Known = false;     // false: they could not be read
};

class toQMySqlConnectionImpl: public toQSqlConnectionImpl
{
        friend class toQMySqlProvider;
    protected:
        toQMySqlConnectionImpl(toConnection &conn);
    public:
        /** Create a new connection to the database. */
        virtual toConnectionSub *createConnection(void);

        /** Close a connection to the database. */
        virtual void closeConnection(toConnectionSub *);

        int textModes() const override
        {
            return OpenedWith;
        }
    private:
        // the text modes the last session was opened with (the server's default for the login)
        std::atomic<int> OpenedWith { 0 };
        std::shared_ptr<toQMySqlFunctions> Functions { std::make_shared<toQMySqlFunctions>() };
};

class toQMySqlConnectionSub : public toQSqlConnectionSub
{
        friend class toQMySqlConnectionImpl;
    public:
        toQMySqlConnectionSub(toConnection const& parent, QString const& dbname)
            : toQSqlConnectionSub(parent, dbname)
        {
        }

        /** Stops the statement running in this session: KILL QUERY with its
         *  connection id, sent through another session of the connection.
         *  Called while the statement runs, so it never takes this session's
         *  lock. A user may kill the statements of their own sessions
         *  without any privilege. */
        void cancel(void) override;

        /** Close connection. */
        void close(void) override
        {
            throw QString("Not implemented yet: toQMySqlConnectionSub::close");
        }

    private:
        queryImpl* driverQuery(toQueryAbstr *query) override;
    public:

        toQAdditionalDescriptions* decribe(toCache::ObjectRef const&) override
        {
            throw QString("Not implemented yet: toQMySqlConnectionSub::describe");
        }

        /** TOra's sessions run with autocommit off, as on Oracle: what a
         *  statement changes waits for Commit or Rollback */
        void commit() override;
        void rollback() override;
        /** On MariaDB a routine's or block's COMMIT is seen through
         *  @@in_transaction, read after such a statement (see Unsure) */
        bool hasTransaction() override;
        int serverTransaction() override;
        /** Left as it is where the server writes its binary log as
         *  statements: there it refuses a write at this level. */
        void readCommittedNext() override;
        /** The database the server last named as the session's, which
         *  comes with its answers: no statement is sent. */
        QString schemaNow(bool lentForSchema) override;
        /** The number of warnings and notes of the statement answered last,
         *  which comes with the answer: no statement is sent. -1: this
         *  driver's library does not say. */
        int warningsNow();
        /** Why a statement the driver calls done has no result and no
         *  count: the client library's error, or the session's own answer
         *  to a statement that reads nothing. Not valid when the library
         *  has none and the session answers. */
        QSqlError lostAnswer();
        void keepAlive() override;

        /** With autocommit off a SELECT opens a transaction too: it holds
         *  metadata locks (DDL on its tables waits) and, in REPEATABLE READ,
         *  a snapshot that later reads would see */
        /** ... so a session going back to the pool is always rolled back.
         *  Always, not "when a statement is known to have run": what TOra
         *  notes of the statements is a reading of their text, and MySQL
         *  has no question that tells whether a transaction is open. A
         *  session lent again must never carry another borrower's changes
         *  (one text can hold two statements; a routine can do anything). */
        bool transactionOpen() override
        {
            return true;
        }

        /** From the session's sql_mode: ANSI_QUOTES and NO_BACKSLASH_ESCAPES
         *  change what a quote and a backslash mean in a statement's text */
        int textModes() const override
        {
            return TextModes;
        }
        bool commitsEachStatement() const override
        {
            return AutoCommit;
        }
        /** Asks the session for its sql_mode and whether autocommit is
         *  still off: when it is opened, and after a statement that can have
         *  set either. Under the session lock. */
        void readTextModes();
        /** After a statement that is no query has run: the session's
         *  sql_mode and autocommit as they are now, with a question to the
         *  session only where the statement's text and the server's status
         *  do not tell them. Under the session lock. */
        void sessionAfter(const QString &sql);

        /** Notes what a statement about to run does to the transaction */
        void noteStatement(const QString &sql);

        /** What was noted, to be given to statementFailed() when the
         *  statement noted after it did not run */
        struct Noted { bool Changed, Open, Locked, Explicit; };
        Noted noted() const
        {
            return Noted { Changed, Open, Locked, Explicit };
        }
        /** After the statement noted last has run or failed: the list of
         *  stored functions is read anew when it made, dropped or altered one */
        void statementDone(bool executed);

        /** @param error what the server said: a deadlock undoes the whole
         *  transaction, and DDL that fails has committed before it ran */
        toConnection::exception::Transaction statementFailed(const Noted &before, int openBefore, const QSqlError &error);

        /** Whether the server had a transaction open before the statement
         *  that is sent next: 1, 0, or -1 when its last answer did not say.
         *  Nothing is sent for it. */
        int transactionBefore();

        /** 1 when a transaction is open on the server, 0 when none: by
         *  the status the server sends with its answers, where the driver's
         *  client library gives it, else by asking MariaDB. -1: not to be
         *  had (MySQL without that library). Under the session lock. */
        int transactionOnServer();

        /** Whether the error says the server closed the session (2006 gone
         *  away, 2013 and 2055 lost, 4031 idle longer than wait_timeout).
         *  The session is then marked broken: the pool drops it, and it holds
         *  no transaction any more */
        bool gone(const QSqlError &error);

    private:
        std::atomic<int> TextModes { 0 };
        std::atomic<bool> Changed { false };  // changes wait to be committed
        bool Open = false;     // a statement has run since the transaction last ended
        bool Unsure = false;   // a routine or block ran: it may have committed
        bool Locked = false;   // LOCK TABLES ran: UNLOCK TABLES will commit
        int InTransaction = -1; // whether @@in_transaction can be read (MariaDB): -1 not yet tried, 0 no, 1 yes
        bool AutoCommit = false; // the session's autocommit, as last read: off unless a statement of the user's set it
        bool Status = false;    // the client library gives the server's status, and it was seen to be this session's
        bool Stale = false;     // the last answer was an error, which comes without the status
        std::shared_ptr<toQMySqlFunctions> Functions; // the connection's
        bool Defines = false;   // the statement noted last creates, drops or alters a function
        /** Whether one of the names a statement calls is a stored function.
         *  The list is read in a session of its own: nothing of TOra's is
         *  sent in this one before the user's statement, which may ask
         *  what their last one left (FOUND_ROWS(), ROW_COUNT(), warnings). */
        bool storedAmong(const QStringList &names);
        /** Autocommit as the session has it now */
        void noteAutoCommit(bool on);
        /** The status flags of the server's last answer; -1 when the
         *  client library does not give them */
        int statusNow();
        /** The client library's own connection under Qt's, or null */
        void *client();
        /** MariaDB's own answer (@@in_transaction): 1, 0, or -1 on MySQL,
         *  which has no such variable */
        int transactionAsked();
        bool Explicit = false;  // START TRANSACTION, BEGIN or XA START opened the transaction
};
