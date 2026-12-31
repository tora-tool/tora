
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
    static const int registered = qRegisterMetaType<toResultStorePtr>() + qRegisterMetaType<toQueryRemarks>();
    Q_UNUSED(registered);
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
    connect(Worker, &toEventQueryWorker::remarked, this, &toEventQuery::slotRemarked);   // BG -> main
    connect(Worker, &toEventQueryWorker::first, this, &toEventQuery::firstRead);         // BG -> main
    connect(Worker, &toEventQueryWorker::keeping, this, &toEventQuery::slotKeeping);  // BG -> main
    connect(Worker, &toEventQueryWorker::stored, this, &toEventQuery::slotStored);    // BG -> main
    connect(Worker, &toEventQueryWorker::fetchEnded, this, &toEventQuery::slotFetchEnded); // BG -> main
    connect(Worker, &toEventQueryWorker::fetchPaused, this, &toEventQuery::slotFetchPaused); // BG -> main
    connect(Worker, &toEventQueryWorker::skipping, this, &toEventQuery::slotSkipping);      // BG -> main
    connect(this, &toEventQuery::fetchChoice, Worker, &toEventQueryWorker::slotChoose);     // main -> BG

    connect(this,   &toEventQuery::dataRequested,  Worker, &toEventQueryWorker::slotRead);   // main -> BG

    connect(this,   &toEventQuery::consumed,       Worker, &toEventQueryWorker::slotRead);   // main -> BG

    // Connect to QThread's API
    //  (the worker's error is connected above, once: a second connection
    //  told every error twice)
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
    if (Store)
    {
        Mode = m;
        deliverLater();
        return;
    }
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
    // a kept result: the rows are in the store or on their way to it
    if (Store)
    {
        deliverLater();
        return;
    }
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
    if (Store)
        return unsigned(Store->rows() - NextRow);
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
    if (Store)
    {
        if (Row.isEmpty())
        {
            if (NextRow >= Store->rows())
                throw tr("Read past end of query");
            QVector<QVariant> values;
            QString problem;
            if (!Reader->read(NextRow, values, &problem))
                throw problem;
            ++NextRow;
            for (const QVariant &value : std::as_const(values))
                Row << toQValue::fromVariant(value);
        }
        return Row.takeFirst();
    }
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
    if (Store)
        return !Row.isEmpty() || NextRow < Store->rows();
    return !Values.isEmpty();
}

void toEventQuery::stop(void)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery stop a" << std::endl;
    setRunning(this, false);
    if (WorkDone)
        return;
    Stopped = true;
    CancelCondition->Told = true;
    fetchEnds(Fetch::Stopped, QString());

    // a statement that failed is over: its worker has closed and its thread
    // is leaving, so nobody would answer, and the whole second was waited,
    // in the main thread, for every statement that failed
    if (Thread && Thread->isRunning() && !Failed)
    {
        Utils::toBusy busy;
        TLOG(7, toDecorator, __HERE__) << "toEventQuery stop Thread is running" << std::endl;
        // with the mutex held: until the worker says that its statement is
        // off the session, or the time is up
        const auto over = [this](int milliseconds)
        {
            const QDeadlineTimer limit(milliseconds);
            while (!CancelCondition->Over && CancelCondition->WaitCondition.wait(&CancelCondition->Mutex, limit))
                ;
            return CancelCondition->Over;
        };
        CancelCondition->Mutex.lock();
        // a statement that ended by itself has said so, and its worker is
        // not asked: it may be gone, and nobody would answer
        bool succeeded = CancelCondition->Over;
        if (!succeeded)
        {
            emit stopRequested();
            succeeded = over(1000); // possible wait for 1 sec
        }
        CancelCondition->Mutex.unlock();
        // a statement that failed is over: cancelling it threw its error once
        // more, into TOra's window of warnings, after a second's wait
        if (!succeeded && !Failed)
        {
            TLOG(7, toDecorator, __HERE__) << "toEventQuery stop bg did not respond" << std::endl;
            if (Connection->ParentConnection.getTraits().hasAsyncBreak())
            {
                // Wait for the worker to handle ORA-01013 and signal from
                // slotStop. A delayed break could otherwise cancel the next
                // statement on this session.
                CancelCondition->Mutex.lock();
                bool broken = false;
                // ended since the wait: a break now would find no statement
                if (!CancelCondition->Over)
                {
                    try
                    {
                        (*Connection)->cancel();
                        broken = true;
                    }
                    TOCATCH;
                }
                if (broken)
                    over(10000);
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
    fetchEnds(Fetch::Failed, msg);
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
        DoneSaid = true;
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
    // an error that was taken care of has said "done" already
    if (DoneSaid)
        return;
    disconnect(this, &toEventQuery::consumed, nullptr, nullptr);
    disconnect(this, &toEventQuery::dataRequested, nullptr, nullptr);
    emit done(this, Processed);
}

void toEventQuery::slotRemarked(const toQueryRemarks &remarks)
{
    Remarks = remarks;
}

void toEventQuery::slotRowsProcessed(unsigned long rows)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery slot rows" << std::endl;
    Processed = rows;
}

void toEventQuery::slotKeeping(toResultStorePtr store)
{
    Store = std::move(store);
    Reader = Store->reader();
    FetchState = Fetch::Reading;
    emit fetchChanged(this);
}

void toEventQuery::slotStored(qint64 rows)
{
    Q_UNUSED(rows);
    emit fetchChanged(this);
    if (Store && hasMore())
        emit dataAvailable(this);
}

void toEventQuery::slotFetchEnded(int end, const QString &text, bool undone, qulonglong processed)
{
    if (FetchState == Fetch::Reading || FetchState == Fetch::Paused || FetchState == Fetch::Skipping)
    {
        Undone = undone;
        // the count is told with the end: what the statement came to
        Processed = processed;
    }
    fetchEnds(Fetch(end), text);
}

// The first end told is the end: an error the worker sends after a stop at
// a limit, or a stop pressed while the end is on its way, changes nothing.
void toEventQuery::slotFetchPaused(const QString &text, bool offerRead)
{
    if (FetchState != Fetch::Reading && FetchState != Fetch::Skipping)
        return;
    FetchState = Fetch::Paused;
    EverPaused = true;
    FetchText = text;
    // a dropped row never comes back: once skipping began, reading on
    // would leave a hole in the result
    OffersRead = offerRead && Skipped == 0;
    emit fetchChanged(this);
}

void toEventQuery::slotSkipping(qint64 rows)
{
    Skipped = rows;
    emit fetchChanged(this);
}

void toEventQuery::choose(Choice choice)
{
    if (choice == Choice::PauseSkipping)
    {
        // the state changes when the worker has paused
        if (FetchState == Fetch::Skipping)
            emit fetchChoice(int(choice));
        return;
    }
    if (FetchState != Fetch::Paused || (choice == Choice::ReadRemaining && !OffersRead))
    {
        // Stop of a statement that may have written, while rows still come
        if (choice == Choice::CancelAndUndo && FetchState == Fetch::Reading)
            emit fetchChoice(int(choice));
        return;
    }
    FetchState = choice == Choice::KeepAndSkip ? Fetch::Skipping : Fetch::Reading;
    FetchText.clear();
    emit fetchChoice(int(choice));
    emit fetchChanged(this);
}

bool toEventQuery::stopByUndo()
{
    if (WorkDone || !Worker || !(FetchState == Fetch::Paused || (FetchState == Fetch::Reading && MayWrite)))
        return false;
    choose(Choice::CancelAndUndo);
    return true;
}

void toEventQuery::fetchEnds(Fetch end, const QString &text)
{
    if (FetchState != Fetch::Reading && FetchState != Fetch::Paused && FetchState != Fetch::Skipping)
        return;
    FetchState = end;
    FetchText = text;
    emit fetchChanged(this);
}

qint64 toEventQuery::received() const
{
    return Store ? Store->rows() : 0;
}

void toEventQuery::deliverLater()
{
    // asked for from inside the reader's own reading: told after it
    if (Delivering)
        return;
    Delivering = true;
    QMetaObject::invokeMethod(this, [this]
    {
        Delivering = false;
        if (Store && hasMore())
            emit dataAvailable(this);
    }, Qt::QueuedConnection);
}

void toEventQuery::slotThreadEnd()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQuery thread end" << std::endl;
    Thread = NULL;
    Worker = NULL;
}
