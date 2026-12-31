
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

#ifndef TOEVENTQUERY_H
#define TOEVENTQUERY_H

#include "core/toquery.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
//#include "widgets/toresultstats.h"
#include "core/toqvalue.h"
#include "core/toresultstore.h"

#include <atomic>
#include <functional>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QSharedPointer>
#include <QtCore/QWaitCondition>

class toResultStats;
class toEventQueryWorker;
class BGThread;

/**
 * Says when the set of statements that run in the background changes
 * (File > Stop All Queries is lit by it). One instance, in the main thread.
 */
class toEventQueryWatch : public QObject
{
        Q_OBJECT;
    public:
        static toEventQueryWatch &instance();
    signals:
        void changed();
};

/**
 * Run a query in the background without blocking. This class should
 * always be in the main thread, it uses toEventQueryWorker to actually
 * run the sql.
 */
class toEventQuery : public QObject
{
        Q_OBJECT;

        friend class toEventQueryWorker;
    public:
        enum FETCH_MODE
        {
            READ_FIRST,
            READ_ALL
        };

        class Client
        {
            protected:
                virtual ~Client() {};

                /**
                 * Emitted when header descriptions are available
                 */
                virtual void eqDescriptionAvailable(toEventQuery*) {};

                /**
                 * Emitted when data has been read.
                 * @param rows Number of rows to be read
                 */
                virtual void eqDataAvailable(toEventQuery*) = 0;

                /**
                 * Emitted with error string
                 */
                virtual void eqError(toEventQuery*, const toConnection::exception &) = 0;

                /**
                 * Emitted when done
                 */
                virtual void eqDone(toEventQuery*) = 0;
        };

        class WaitConditionWithMutex
        {
            public:
                QMutex Mutex;
                QWaitCondition WaitCondition;
                // under Mutex: the worker has ended its statement on the
                // session, by a stop or by itself, and answers no more
                bool Over = false;
                // the reader is to stop: looked at between two values, where
                // a stop queued behind the reading is not heard
                std::atomic<bool> Told { false };
        };

        /**
         * Create a new query.
         *
         * @param conn Connection to run on.
         * @param sql SQL to execute.
         * @param param Parameters to pass to query.
         * @param statistics Optional statistics widget to update with values from query.
         */
        toEventQuery(QObject *parent
                     , toConnection &conn
                     , QString const &sql
                     , toQueryParams const &param
                     , FETCH_MODE
                     , QList<QString> const &init = QList<QString>()
                             //, toResultStats *statistics = NULL
                    );

        /**
         * Create a new query.
         *
         * @param conn already leased Connection to run on.
         * @param sql SQL to execute.
         * @param param Parameters to pass to query.
         * @param statistics Optional statistics widget to update with values from query.
         */
        toEventQuery(QObject *parent
                     , QSharedPointer<toConnectionSubLoan> &conn
                     , QString const &sql
                     , toQueryParams const &param
                     , FETCH_MODE
                     , QList<QString> const &init = QList<QString>()
                             //, toResultStats *statistics = NULL
                    );

        virtual ~toEventQuery();

        /**
         * The statements started and not yet over, of one connection. Main
         * thread only, as the whole class.
         */
        static QList<QPointer<toEventQuery> > running(const toConnection &conn);

        /**
         * A look at every error before it is reported: when a filter says
         * true the statement ends as one that gave no rows (done), and its
         * error is shown to nobody. Each call adds a filter, for the life of
         * the program; they run in the main thread, in the order they were
         * added. Used for the cluster statements of an Oracle database,
         * which are read again from the V$ views when a GV$ view fails
         * (tools/tooraclecluster.h), and for the Data tab's query of a table
         * that gives no ROWID (result/toresulttabledata.cpp).
         */
        static void setErrorFilter(std::function<bool(toEventQuery &, const QString &)> filter);

        /**
         * Before start(): the session is committed on the query's thread
         * when its last row is read, and a commit that fails is the
         * query's error. For a tool's own statement on a session of the
         * pool, which rolls back when it is given back. A query that is
         * stopped or fails commits nothing.
         */
        void setCommitWhenDone()
        {
            CommitWhenDone = true;
        }
        /** The result is kept whole by TOra: a provider that can reads it
         * one row at a time (PostgreSQL). Only result grids ask for it; set
         * before start(). */
        void setKept()
        {
            Kept = true;
        }
        /** A statement run on the query's session just before the query
         * itself: firstRead() gives its first value, ahead of the
         * description. A statement that fails gives an empty value and is
         * said to nobody. Set before start(). */
        void setFirst(const QString &sql)
        {
            First = sql;
        }
        /** The text is one statement: where a server takes several in one
         * text (PostgreSQL, MySQL, MariaDB) and finds more in it, it refuses
         * the text and runs none of them. Set before start(). */
        void setOneStatement()
        {
            OneStatement = true;
        }

        /** Where the background reading of a kept result stands: None for a
         * result read as the grid asks (Oracle, MySQL). */
        enum class Fetch { None, Reading, Complete, Stopped, Failed, Paused, Skipping, Partial };
        /** What the user chose for a fetch Paused at a limit; PauseSkipping
         * is Stop while the remaining rows are skipped. */
        enum class Choice { ReadRemaining = 1, KeepAndSkip = 2, CancelAndUndo = 3, PauseSkipping = 4 };
        /** Rows read from the server and not kept. */
        qint64 skipped() const
        {
            return Skipped;
        }
        /** Paused: whether reading on into the store is offered (the limit
         * for one result was met; past the others it is not possible). */
        bool offersRead() const
        {
            return OffersRead;
        }
        /** Carries out the user's choice for a Paused fetch. */
        void choose(Choice choice);
        /** The statement may have changed data: Stop ends its reading with
         * Cancel and Undo, whose outcome the end says, and not with a bare
         * cancel. Set by the owner from the main thread. */
        void setMayWrite()
        {
            MayWrite = true;
        }
        /** The statement may have changed data: so set, or it paused at a
         * limit, which only such a statement does. */
        bool mayWrite() const
        {
            return MayWrite || EverPaused;
        }
        /** Stop for a reading whose statement may have written: Cancel and
         * Undo is asked of the worker and the end comes later. False when
         * this reading is to be stopped as any other. */
        bool stopByUndo();
        /** The end of the reading was Cancel and Undo, and the undo was
         * confirmed on the session. */
        bool undone() const
        {
            return Undone;
        }
        Fetch fetch() const
        {
            return FetchState;
        }
        /** Every row of a kept result; null when the rows are not kept. */
        toResultStorePtr store() const
        {
            return Store;
        }
        /** Rows held by the store: those received before a stop or failure. */
        qint64 received() const;
        /** Why a fetch ended Stopped or Failed, when TOra knows; empty for Stop. */
        const QString &fetchText() const
        {
            return FetchText;
        }

        /** The connection the statement runs on */
        const toConnection &connection() const;

        /**
         * Start the query.
         * First connect all the slots and then call start
         * Must be called prior to any other function,
         */
        void start(void);

        void setFetchMode(FETCH_MODE);

        void requestMore();

        /**
         * Get description of columns.
         * @return Description of columns list.
         */
        toQColumnDescriptionList const& describe(void) const;

        /**
         * Get column count
         */
        unsigned columnCount(void) const;

        /**
         * Get the number of rows processed.
         * @return Number of rows processed.
         */
        unsigned long rowsProcessed(void) const;

        /** What the server remarked on the statement (warnings): complete
         * when done() is said. */
        toQueryRemarks remarks() const
        {
            return Remarks;
        }

        /**
         * number of rows fetched in one bulk operation
         */
        unsigned int rowsAvaiable() const;

        /**
         * Read the next value from the query.
         * @return The next available value.
         */
        toQValue readValue(void);

        /**
         * Check if at end of query.
         * @return True if query is done.
         */
        bool eof(void) const;

        /**
         * return query's sql command
         */
        QString const& sql(void) const;

        /** The values the statement was given for its binds */
        toQueryParams const& params(void) const { return Param; }

        /**
         * Returns true if more data is available for readValue()
         */
        bool hasMore(void) const;

    public slots:
        /**
         * Stop reading query
         */
        void stop(void);

    signals:
        /**
         * Emitted when header descriptions are available
         */
        void descriptionAvailable(toEventQuery*);
        /** setFirst(): what its statement gave */
        void firstRead(const QString &value);

        /**
         * Emitted when data has been read.
         * @param rows Number of rows to be read
         */
        void dataAvailable(toEventQuery*);

        /**
         * Emitted with error string
         */
        void error(toEventQuery*, const toConnection::exception &);

        /**
         * Emitted when done
         */
        void done(toEventQuery*, unsigned long);

        /**
         * Signals to be sent to Worker
         */
        void consumed(void);
        void dataRequested(void);
        void stopRequested(void);
        /** The fetch's state or its count of received rows changed. */
        void fetchChanged(toEventQuery*);
        /** To the worker: the user's choice. */
        void fetchChoice(int choice);

    private slots:
        /**
         * Messages received from Worker thread
         */
        void slotStarted();

        // handle worker's data() signal. emits dataAvailable()
        void slotData(const ValuesList &values);

        // handle worker's headers() signal emits descriptionAvailable()
        void slotDesc(toQColumnDescriptionList &desc, int columns);

        // handle worker's error() signal
        void slotError(const toConnection::exception &msg);

        // handle worker's finish
        void slotFinished(void);

        // sets Processed. signal is sent if > 0
        void slotRowsProcessed(unsigned long rows);
        void slotRemarked(const toQueryRemarks &remarks);

        // emitted immediately before the Thread is destroyed
        void slotThreadEnd();
        void slotKeeping(toResultStorePtr store);
        void slotStored(qint64 rows);
        void slotFetchEnded(int end, const QString &text, bool undone, qulonglong processed);
        void slotFetchPaused(const QString &text, bool offerRead);
        void slotSkipping(qint64 rows);

    private:
        /** Undefined copy contructor.Don't clone me. */
        toEventQuery(toEventQuery const& other);

        ValuesList Values;

        // SQL to execute.
        QString SQL;

        // Bind parameters
        toQueryParams Param;

        // Number of columns in Description
        unsigned ColumnCount;

        // Number of rows processed.
        unsigned long Processed;
        toQueryRemarks Remarks;

        // Description of result
        toQColumnDescriptionList Description;

        // reference to a BG producer thread, these are deleted from event loop
        BGThread *Thread;
        toEventQueryWorker *Worker;

        bool Started;
        bool CommitWhenDone = false;
        bool Kept = false;
        bool OneStatement = false;
        QString First;
        // a kept result: rows read from the store, the next one by number
        toResultStorePtr Store;
        std::unique_ptr<toResultStore::Reader> Reader;
        qint64 NextRow = 0;
        Fetch FetchState = Fetch::None;
        QString FetchText;
        bool OffersRead = false;
        qint64 Skipped = 0;
        bool MayWrite = false;
        bool EverPaused = false;
        bool Undone = false;
        void fetchEnds(Fetch end, const QString &text);
        ValuesList Row;
        bool Delivering = false;
        void deliverLater();
        bool WorkDone;
        bool DoneSaid = false;   // done() was emitted for an error that was taken care of
        // the statement failed (slotError): stop() has nothing to cancel
        bool Failed = false;
        // stop() was called: the statement is abandoned, and the error its
        // cancel brings back (ORA-01013) is for nobody
        bool Stopped = false;
        bool Requested;

        // connection for this query
        QSharedPointer<toConnectionSubLoan> Connection;

        QSharedPointer<WaitConditionWithMutex> CancelCondition;

        FETCH_MODE Mode;
};

#endif
