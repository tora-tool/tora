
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

#include "core/toeventquery.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toeventqueryworker.h"
//#include "widgets/toresultstats.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/toconnectiontraits.h"

// The statements that run: entered by start(), taken out when one is over
// (its end, its error, a stop, its deletion). Only the main thread touches it.
static QSet<toEventQuery*> &runningQueries()
{
    static QSet<toEventQuery*> set;
    return set;
}

static void setRunning(toEventQuery *query, bool on)
{
    const bool changed = on ? !runningQueries().contains(query) : runningQueries().contains(query);
    if (on)
        runningQueries().insert(query);
    else
        runningQueries().remove(query);
    if (changed)
        emit toEventQueryWatch::instance().changed();
}

toEventQueryWatch &toEventQueryWatch::instance()
{
    static toEventQueryWatch watch;
    return watch;
}

QList<QPointer<toEventQuery> > toEventQuery::running(const toConnection &conn)
{
    QList<QPointer<toEventQuery> > of;
    for (toEventQuery *query : std::as_const(runningQueries()))
        if (&query->connection() == &conn)
            of << QPointer<toEventQuery>(query);
    return of;
}

const toConnection &toEventQuery::connection() const
{
    return Connection->ParentConnection;
}

toEventQuery::toEventQuery(QObject *parent
                           , toConnection &conn
                           , QString const& sql
                           , toQueryParams const& param
                           , FETCH_MODE mode
                           , QList<QString> const &init
                           //, toResultStats *stats
                          )
    : QObject(parent)
    , SQL(sql)
    , Param(param)
    , ColumnCount(0)
    , Processed(0L)
    //, Statistics(stats)
    , Thread(NULL)
    , Worker(NULL)
    , Started(false)
    , WorkDone(false)
    , Requested(false)
    , Connection(new toConnectionSubLoan(conn))
    , CancelCondition(new toEventQuery::WaitConditionWithMutex())
    , Mode(mode)
{
    /* BIG FAT WARNING QThread's parent must be  NULL, so it is not disposed when toEventQuery is deleted.
     * Theoretically (and practically) it can be freed after ~toEventQuery is processed
     */
    Thread = new BGThread(NULL);
    Thread->setObjectName("toEventQuery");
    TLOG(7, toDecorator, __HERE__) << "toEventQuery created" << std::endl;
}

toEventQuery::toEventQuery(QObject *parent
                           , QSharedPointer<toConnectionSubLoan> &conn
                           , QString const& sql
                           , toQueryParams const& param
                           , FETCH_MODE mode
                           , QList<QString> const &init
                           //, toResultStats *stats
                          )
    : QObject(parent)
    , SQL(sql)
    , Param(param)
    , ColumnCount(0)
    , Processed(0L)
    //, Statistics(stats)
    , Thread(NULL)
    , Worker(NULL)
    , Started(false)
    , WorkDone(false)
    , Requested(false)
    , Connection(conn)
    , CancelCondition(new toEventQuery::WaitConditionWithMutex())
    , Mode(mode)
{
    /* BIG FAT WARNING QThread's parent must be  NULL, so it is not disposed when toEventQuery is deleted.
     * Theoretically (and practically) it can be freed after ~toEventQuery is processed
     */
    Thread = new BGThread(NULL);
    Thread->setObjectName("toEventQuery");
    TLOG(7, toDecorator, __HERE__) << "toEventQuery created" << std::endl;
}

toEventQuery::~toEventQuery()
{
    TLOG(7, toDecorator, __HERE__) << "~toEventQuery a" << std::endl;
    // we request bg thread to stop, but do not really wait for thread finish
    stop();
    setRunning(this, false);
}

void toEventQuery::start()
{
    if ( Worker || Started || WorkDone )
        throw tr("toEventQuery::start - can not restart already stared query");

    Worker = new toEventQueryWorker(this, Connection, CancelCondition, SQL, Param);
    Worker->moveToThread(Thread);
    Thread->Slave = Worker;

    // Connect to Worker's API
    connect(Worker, &toEventQueryWorker::headers,      //  BG -> main
            this, &toEventQuery::slotDesc);

    connect(Worker, &toEventQueryWorker::data,                      //  BG -> main
            this, &toEventQuery::slotData);

    connect(Worker, &toEventQueryWorker::error,        //  BG -> main
            this, &toEventQuery::slotError);

    connect(Worker, &toEventQueryWorker::workDone,                                    //  BG -> main
            this, &toEventQuery::slotFinished);

    connect(Worker, &toEventQueryWorker::rowsProcessed,                  //  BG -> main
            this, &toEventQuery::slotRowsProcessed);

    connect(this,   &toEventQuery::dataRequested,  Worker, &toEventQueryWorker::slotRead);   // main -> BG

    connect(this,   &toEventQuery::consumed,       Worker, &toEventQueryWorker::slotRead);   // main -> BG

    // Connect to QThread's API
    //  error handling
    connect(Worker, &toEventQueryWorker::error         //  BG -> main
            , this, &toEventQuery::slotError);
    //  initization
    connect(Thread, &QThread::started,        Worker, &toEventQueryWorker::init);       // main -> BG
    connect(Worker, &toEventQueryWorker::started,        this,   &toEventQuery::slotStarted);// BG   -> main
    //  finish
    connect(Worker, &toEventQueryWorker::finished,       Thread, &QThread::quit);          // BG -> BG?? (quit event loop)
    connect(Worker, &toEventQueryWorker::finished,       Worker, &QObject::deleteLater);   // BG -> BG
    connect(Thread, &QThread::finished,       Thread, &QObject::deleteLater);   // BG -> main
    connect(Thread, &QObject::destroyed,      this,   &toEventQuery::slotThreadEnd); // main -> main
    connect(this,   &toEventQuery::stopRequested,  Worker, &toEventQueryWorker::slotStop);      // main -> BG

    TLOG(7, toDecorator, __HERE__) << "toEventQuery start" << std::endl;
    setRunning(this, true);
    // finally start the thread
    Thread->start();
}

void toEventQuery::setFetchMode(FETCH_MODE m)
{
    if (Mode == READ_FIRST && m == READ_ALL)
    {
        Requested = true;
        if (Started && !WorkDone)
            setRunning(this, true);
        emit dataRequested();
    }
    Mode = m;
}

void toEventQuery::requestMore()
{
    if (Requested == false && Mode == READ_FIRST) // READ_ALL already should have a way how to request more data
    {
        Requested = true;
        setRunning(this, true);
        emit dataRequested();
    }
}

toQColumnDescriptionList const& toEventQuery::describe(void) const
{
    return Description;
}

unsigned toEventQuery::columnCount(void) const
{
    return ColumnCount;
}

unsigned long toEventQuery::rowsProcessed(void) const
{
    return Processed;
}

unsigned int toEventQuery::rowsAvaiable() const
{
    if (ColumnCount == 0)
        return 0;

    return Values.size() / ColumnCount;
}

/* Call stask for this function:
 * Async thread toEventQueryWorker emits signal data()
 * the rest is processed in the main thread
 * the slot taskData receives data (runs within the main thread context)
 * taskData emits signal dataAvailable
 * toEventQuery parent(toResulModel for example) receives signal
 * and then calls toEventQeury::readValue
 */
toQValue toEventQuery::readValue()
{
    if (Values.isEmpty())
        throw tr("Read past end of query");

    if (Mode == READ_ALL && Values.size() == ColumnCount && !eof())
    {
        Requested = true;
        emit dataRequested();
    }

    return Values.takeFirst();
}

bool toEventQuery::eof(void) const
{
    if (hasMore())
        return false;
    return WorkDone;
}

QString const& toEventQuery::sql(void) const
{
    return SQL;
}

bool toEventQuery::hasMore(void) const
{
    return !Values.isEmpty();
}

void toEventQuery::stop(void)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery stop a" << std::endl;
    setRunning(this, false);
    if (WorkDone)
        return;
    Stopped = true;

    // a statement that failed is over: its worker has closed and its thread
    // is leaving, so nobody would answer, and the whole second was waited,
    // in the main thread, for every statement that failed
    if (Thread && Thread->isRunning() && !Failed)
    {
        Utils::toBusy busy;
        TLOG(7, toDecorator, __HERE__) << "toEventQuery stop Thread is running" << std::endl;
        CancelCondition->Mutex.lock();
        emit stopRequested();
        bool succeeded = CancelCondition->WaitCondition.wait(&CancelCondition->Mutex, 1000); // possible wait for 1 sec
        CancelCondition->Mutex.unlock();
        // a statement that failed is over: cancelling it threw its error once
        // more, into TOra's window of warnings, after a second's wait
        if (!succeeded && !Failed)
        {
            TLOG(7, toDecorator, __HERE__) << "toEventQuery stop bg did not respond" << std::endl;
            if (Connection->ParentConnection.getTraits().hasAsyncBreak())
            {
                // the break, then wait until the statement has come back
                // with its ORA-01013 (the worker then takes its queued
                // slotStop and wakes us): the session is idle before the
                // next statement uses it. Over a network the next one ran
                // while the break was on its way and failed with ORA-01013
                CancelCondition->Mutex.lock();
                bool broken = false;
                try
                {
                    (*Connection)->cancel();
                    broken = true;
                }
                TOCATCH;
                if (broken)
                    CancelCondition->WaitCondition.wait(&CancelCondition->Mutex, 10000);
                CancelCondition->Mutex.unlock();
            }
        }
        //Thread->wait();
    }
    WorkDone = true;
}

// private slots

void toEventQuery::slotStarted()
{
    Started = true;
    Requested = true;
    emit dataRequested();             // request 1st chunk of rows
}

// warning: values is a reference only bg thread's stack
void toEventQuery::slotData(const ValuesList &values)
{
    Requested = false;
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot data" << std::endl;
    Values << values;

    if (Mode == READ_ALL)
    {
        Requested = true;
        emit consumed();
    }
    else
        // its first rows are here and nobody asked for more: an open cursor
        // that waits is not a statement that runs
        setRunning(this, false);

    // TODO: this signal can also be emitted asynchronically
    // from QTime - once per second
    emit dataAvailable(this);
}

void toEventQuery::slotDesc(toQColumnDescriptionList &desc, int columns)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot desc" << std::endl;
    Started = true;
    Description = desc;
    Q_ASSERT_X(columns >= 0 , qPrintable(__QHERE__), " invalid number of columns for a result");
    ColumnCount = columns;
    emit descriptionAvailable(this);
}

namespace
{
    typedef std::function<bool(toEventQuery &, const QString &)> ErrorFilter;
    QList<ErrorFilter> &errorFilters()
    {
        static QList<ErrorFilter> filters;
        return filters;
    }
    // the first that takes the error
    bool errorTaken(toEventQuery &query, const QString &message)
    {
        for (const ErrorFilter &filter : std::as_const(errorFilters()))
            if (filter && filter(query, message))
                return true;
        return false;
    }
}

void toEventQuery::setErrorFilter(std::function<bool(toEventQuery &, const QString &)> filter)
{
    errorFilters() << std::move(filter);
}

void toEventQuery::slotError(const toConnection::exception &msg)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot error" << std::endl;
    // the statement is over: stop() (which the receivers call, as a rule)
    // has nothing to cancel
    Failed = true;
    setRunning(this, false);
    // a statement given up on (a new one in the same editor while this one
    // still fetched, a closed result) reported its cancel in TOra's window
    // of warnings: seen on the Mac against a database over the network
    if (Stopped)
    {
        TLOG(7, toDecorator, __HERE__) << "toEventQuery error after stop, dropped" << std::endl;
        return;
    }
    if (errorTaken(*this, msg))
    {
        // taken care of: over, with no rows
        WorkDone = true;
        disconnect(this, &toEventQuery::consumed, nullptr, nullptr);
        disconnect(this, &toEventQuery::dataRequested, nullptr, nullptr);
        emit done(this, Processed);
        return;
    }
    emit error(this, msg);
}

void toEventQuery::slotFinished()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot finish" << std::endl;
    setRunning(this, false);
    WorkDone = true;
    disconnect(this, &toEventQuery::consumed, nullptr, nullptr);
    disconnect(this, &toEventQuery::dataRequested, nullptr, nullptr);
    emit done(this, Processed);
}

void toEventQuery::slotRowsProcessed(unsigned long rows)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot rows" << std::endl;
    Processed = rows;
}

void toEventQuery::slotThreadEnd()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery thread end" << std::endl;
    Thread = NULL;
    Worker = NULL;
}
