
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

#ifndef TOEVENTQUERYTASK_H
#define TOEVENTQUERYTASK_H


#include "core/toconnection.h"
#include "core/toquery.h"
#include "core/toqvalue.h"
#include "core/tocache.h"
#include "core/toeventquery.h"
#include "core/toresultstore.h"
#include "core/utils.h"

#include <QtCore/QElapsedTimer>

#include <QtCore/QObject>
#include <QtCore/QThread>
#include <QtCore/QPointer>
#include <QtCore/QMetaType>
#include <QtCore/QEvent>
#include <QtCore/QMutex>
#include <QtCore/QList>

class toResultStats;
class toEventQuery;
class toEventQueryWorker;

/* This class is just a temporary wrapper for QThread */
class BGThread : public QThread
{
        Q_OBJECT;
    public:
        BGThread(QObject* parent) : QThread(parent), Slave(NULL), Parent((toEventQuery*)parent) {};
        ~BGThread() {};
        // These two pointers are for debugging purposes only
        toEventQueryWorker* Slave;
        toEventQuery* Parent;

        static void msleep (unsigned long s)
        {
            QThread::msleep(s);
        }
    protected:
        void run(void)
        {
            Utils::toSetThreadName(*this);
            QThread::run();
        }
};


class toEventQueryWorker : public QObject
{
        friend class toEventQuery;
        Q_OBJECT;
    public:
        toEventQueryWorker(toEventQuery*
                           , QSharedPointer<toConnectionSubLoan> &
                           , QSharedPointer<toEventQuery::WaitConditionWithMutex> &
                           , QString &
                           , toQueryParams&);

        virtual ~toEventQueryWorker();

    public slots:
        void init(void);

        void slotStop();

    signals:
        /** started */
        void started();

        /**
        * A read was requested
        */
        void readRequested();

        /**
        * Error message
        */
        void error(toConnection::exception const &msg);

        /**
        * Result headers
        *
        * @param desc list of header values
        * @param columns number of columns in result
        */
        void headers(toQColumnDescriptionList &desc, int columns);

        /** toEventQuery::setFirst(): what its statement gave, before headers() */
        void first(const QString &value);

        // must be careful when defining signals. passing by reference
        // will share memory between threads.
        // also QObject's will have it's affinity set to background thread
        // and should be disposed within the context of the main thread
        /**
        * Data read from query
        */
        void data(const ValuesList &values);

        /**
        * Emitted when sql query is done
        */
        void workDone();
        void finished();

        /**
        * Emitted if query.rowsProcessed() > 0. Number of affected rows.
        */
        void rowsProcessed(unsigned long rows);
        /** What the server remarked on the statement (warnings): told when
         * there is something, before the count, the end and an error. */
        void remarked(const toQueryRemarks &remarks);
        /** The result is kept whole: its rows go to this store, read from
         * there, and no data() follows. */
        void keeping(toResultStorePtr store);
        /** Rows readable in the store so far. */
        void stored(qint64 rows);
        /** A kept result's reading ended: toEventQuery::Fetch as an int, and
         * why when it did not complete, and the rows the statement processed
         * (its count is known once it is ended on the session). Told before
         * the error and the end. */
        void fetchEnded(int end, const QString &text, bool undone, qulonglong processed);
        /** The fetch stopped at a limit and waits for the user's choice: the
         * statement may have written, and a cancel would undo it. */
        void fetchPaused(const QString &text, bool offerRead);
        /** Rows read and dropped so far (Keep Changes, Skip Remaining Rows). */
        void skipping(qint64 rows);

    protected:
        class toQueryPriv : public toQueryAbstr {
        public:
        	toQueryPriv(toConnectionSubLoan &conn, const toSQL &sql, toQueryParams const& params)
        		: toQueryAbstr(conn, sql, params)
        	{
        	}

        	toQueryPriv(toConnectionSubLoan &conn, QString const& sql, toQueryParams const& params)
        		: toQueryAbstr(conn, sql, params)
        	{
        	}
        	void init();
        };
    private slots:
        void slotRead();
        /** One slice of a kept result's rows into the store. */
        void slotFetch();
        /** One slice of the remaining rows, read and dropped. */
        void slotSkip();
    public slots:
        /** The user's choice for a fetch paused at a limit
         * (toEventQuery::Choice as an int). */
        void slotChoose(int choice);

    private:
        /** Ends the driver's statement; the worker itself goes on to close() */
        void release();
        void close(void);
        /** toEventQuery::setCommitWhenDone: after the last row */
        void commitAtEnd();
        /** Tells what the server remarked on the statement, once. */
        void tellRemarks();
        bool RemarksTold = false;
        /** toEventQuery::setFirst() */
        QString First;
        /** The end of a kept result: the driver's statement first, then the
         * store sealed, then the commit asked for. `why` says why the rows
         * end before the last one; `own` is said in its place. */
        void endFetch(int end, toResultStore::Added why, const QString &own = QString());
        /** A row could not be stored: a statement that may have written
         * pauses, one that only read is canceled. */
        void stopAt(toResultStore::Added added, const QVector<QVariant> &row);
        toResultStorePtr Store;
        bool Keeping = false;
        QElapsedTimer SinceTold;
        bool ToldFirst = false;
        bool Paused = false;
        // Cancel and Undo was confirmed on the session
        bool Undone = false;
        QVector<QVariant> Held;   // the row that met the limit, not stored
        bool Skipping = false;
        qint64 Skipped = 0;

        toEventQuery *Consumer;

        // sql and bind parameters
        QString SQL;
        toQueryParams Params;

        QSharedPointer<toConnectionSubLoan> Connection;
        QSharedPointer<toEventQuery::WaitConditionWithMutex> CancelCondition;

        unsigned ColumnCount;

        bool Stopped, Closed;
        bool Commit;

        // the real query object
        toQueryPriv Query;
};

#endif
