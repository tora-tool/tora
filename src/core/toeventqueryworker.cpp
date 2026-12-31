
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

#include "core/toeventqueryworker.h"
#include "core/toeventquery.h"
#include "core/utils.h"
#include "core/tologger.h"
//stat #include "widgets/toresultstats.h"
#include "core/totool.h"
#include "core/toconfiguration.h"
#include "core/toquery.h"
#include "core/toconnectionlife.h"
#include "core/toqvalue.h"
#include "core/todatabaseconfig.h"
#include "core/toconnectiontraits.h"
#include "core/torowsmessage.h"

#include "widgets/toworkspace.h"
#include "widgets/totoolwidget.h"

#include <QApplication>
#include <algorithm>
#include <QtCore/QMutexLocker>
#include <QtCore/QTimer>

/* It is not allowed to throw an exception from event slot.
 * So let's catch all the possible errors in slot handlers
 */
// The driver's statement is ended before the error is told: whoever hears
// it may start the session's next statement at once.
#define CATCH_ALL                                   \
    catch(const toConnection::exception &str) {     \
        TLOG(7,toDecorator,__HERE__) << "What: " << str << std::endl;\
        Stopped=true;                               \
        release();                                  \
        emit error(str);                            \
        close();                                    \
    }                                               \
    catch(const QString &str) {                     \
        TLOG(7,toDecorator,__HERE__) << "What: " << str << std::endl;\
        Stopped=true;                               \
        release();                                  \
        emit error(str);                            \
        close();                                    \
    }                                               \
    catch(std::exception const &e) {                \
        TLOG(7,toDecorator,__HERE__) << "what: " << e.what() << std::endl;\
        Stopped=true;                               \
        release();                                  \
        emit error(QString(e.what()));              \
        close();                                    \
    }                                               \
    catch(...) {                                    \
        TLOG(7,toDecorator,__HERE__) << "	Ignored exception." << std::endl; \
        Stopped=true;                               \
        release();                                  \
        emit error(tr("Unknown exception."));       \
        close();                                    \
    }

void toEventQueryWorker::toQueryPriv::init()
{
    try
    {
        // Restore the login schema before resolving unqualified names for a
        // borrower without a schema. Discard the session if reset fails.
        if (m_ConnectionSubLoan.Schema.isEmpty() && m_ConnectionSubLoan->schemaSwitched())
        {
            const QString sql = m_ConnectionSubLoan.ParentConnection.getTraits().schemaResetSQL(m_ConnectionSubLoan.ParentConnection);
            try
            {
                if (sql.isEmpty())
                    throw QString("The session is on another schema and cannot be put back.");
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                toSchemaStatement own(*m_ConnectionSubLoan);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            catch (...)
            {
                m_ConnectionSubLoan->setBroken();
                throw;
            }
            m_ConnectionSubLoan->setSchemaSwitched(false);
            m_ConnectionSubLoan->setSchema(QString());
        }

        // Try to switch the current db schema
        if (m_ConnectionSubLoan.SchemaInitialized == false && !m_ConnectionSubLoan.Schema.isEmpty())
        {
            QString sql = m_ConnectionSubLoan.ParentConnection.getTraits().schemaSwitchSQL(m_ConnectionSubLoan.Schema);
            if (!sql.isEmpty())
            {
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                toSchemaStatement own(*m_ConnectionSubLoan);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            m_ConnectionSubLoan.SchemaInitialized = true;
            m_ConnectionSubLoan->setSchema(m_ConnectionSubLoan.Schema); // assign value in toConnectionSub from toConnectionSubLoan
            m_ConnectionSubLoan->setSchemaSwitched(true);
        }

        // Try to switch the current NLS_SETTINGS (not implemented yet)
        if ( m_ConnectionSubLoan->isInitialized() == false)
        {
            for (const auto initStrings = m_ConnectionSubLoan.initStrings(); const QString &sql : initStrings)
            {
                if (sql.isEmpty())
                    continue;
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            m_ConnectionSubLoan->setInitialized(true);
        }
#if defined(TORA_EXPERIMENTAL) && 0
// This breaks Mysql, PostgreSQL, ODBC
        {
            toToolWidget *widget = toWorkSpaceSingle::Instance().currentTool();
            QString title = widget ? widget->windowTitle() : "no window";
            m_Query = m_ConnectionSubLoan->createQuery(this);
            m_ConnectionSubLoan->setQuery(this);
            m_Query->execute(QString("begin DBMS_APPLICATION_INFO.SET_MODULE('%1','%2'); end;").arg(title).arg(this->m_SQLName));
            delete m_Query;
            m_Query = NULL;
        }
#endif
        toTestBarrier::failAt("query.start");
        toTestBarrier::at("query.started");
        m_Query = m_ConnectionSubLoan->createQuery(this);
        m_ConnectionSubLoan->setQuery(this);
        m_Query->execute();
    }
    catch (...)
    {
        if (m_Query)
            delete m_Query;
        m_ConnectionSubLoan->setQuery(NULL);
        m_Query = NULL;
        throw;
    }
}

toEventQueryWorker::toEventQueryWorker(toEventQuery *c
                                       , QSharedPointer<toConnectionSubLoan> &conn
                                       , QSharedPointer<toEventQuery::WaitConditionWithMutex> &wait
                                       , QString &sql
                                       , toQueryParams &params)
    : Consumer(c)
    , SQL(sql)
    , Params(params)
    , Connection(conn)
    , CancelCondition(wait)
    , ColumnCount(0)
    , Stopped(false)
    , Closed(false)
    , Commit(c->CommitWhenDone)
    , Query(*Connection, SQL, Params)
{
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker created" << std::endl;
    connect(this, &toEventQueryWorker::readRequested, this, &toEventQueryWorker::slotRead);
    Query.setKept(c->Kept);
    Query.setOneStatement(c->OneStatement);
    First = c->First;
    Query.moveToThread(c->Thread);
}

toEventQueryWorker::~toEventQueryWorker()
{
    TLOG(7, toDecorator, __HERE__) << "~toEventQueryWorker" << std::endl;
}

void toEventQueryWorker::init()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker init a" << std::endl;
    try
    {
        if (!First.isEmpty())
        {
            QString value;
            try
            {
                toQuery ask(*Connection, First, toQueryParams());
                if (!ask.eof())
                    value = ask.readValue().displayData();
            }
            catch (...)
            {
            }
            emit first(value);
        }
        Query.init();
        emit started();
        toQColumnDescriptionList desc = Query.describe();
        ColumnCount = Query.columns();
        //QThread::sleep(5); // to simulate slow query
        emit headers(desc, ColumnCount);

        if (Query.eof())
        {
            // emit empty result
            // ValuesList values;
            // emit data(values);
            Stopped = true;
            commitAtEnd();
            close();
        }
        else if (Query.streams() && ColumnCount > 0)
        {
            // read to the end in the background, so that the statement's
            // transaction does not wait for the grid to be scrolled
            Store = toResultStore::make(int(ColumnCount), toResultStore::fromSettings());
            Keeping = true;
            emit keeping(Store);
            SinceTold.start();
            QMetaObject::invokeMethod(this, &toEventQueryWorker::slotFetch, Qt::QueuedConnection);
        }
    }
    CATCH_ALL;
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker init b" << std::endl;
}

void toEventQueryWorker::slotStop()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker syncStop" << std::endl;
    Stopped = true;
    // the statement is off the session before whoever stopped it goes on
    close();
}

void toEventQueryWorker::release()
{
    try
    {
        Query.release();
    }
    catch (...)
    {
    }
}

void toEventQueryWorker::tellRemarks()
{
    if (RemarksTold)
        return;
    try
    {
        const toQueryRemarks remarks = Query.remarks();
        if (remarks.isEmpty())
            return;
        RemarksTold = true;
        emit remarked(remarks);
    }
    catch (...)
    {
    }
}

void toEventQueryWorker::commitAtEnd()
{
    if (!Commit)
        return;
    Commit = false;
    // the driver's statement first: the session takes one at a time
    Query.release();
    if ((*Connection)->hasTransaction())
        (*Connection)->commit();
}

void toEventQueryWorker::close()
{
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker close a" << std::endl;
    if (Closed)
        return;

    unsigned long p = Query.rowsProcessed();
    tellRemarks();
    // The consumer may start the session's next statement on hearing that
    // this one is done: the driver's statement is ended here first, on the
    // thread that ran it.
    try
    {
        Query.release();
    }
    catch (...)
    {
    }
    if (p > 0)
        emit rowsProcessed(p);

    emit workDone();

    Closed = true;
    emit finished();
    {
        // Said under the mutex, which stop() holds until it waits: a stop
        // that waits is woken, and one that comes later finds it said. This
        // worker is deleted next and would never answer.
        QMutexLocker lock(&CancelCondition->Mutex);
        CancelCondition->Over = true;
        CancelCondition->WaitCondition.wakeAll();
    }
    toTestBarrier::at("query.over");
    TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker close b" << std::endl;
}

namespace
{
    // a nonzero size never reads as 0 MiB
    QString sizeOf(qint64 bytes)
    {
        if (bytes < (qint64(1) << 20))
            return QObject::tr("%L1 KiB").arg(std::max<qint64>(1, (bytes + 1023) >> 10));
        return QObject::tr("%L1 MiB").arg(bytes >> 20);
    }

    QString stoppedAt(toResultStore::Added added, const toResultStore &store)
    {
        const QString rows = QObject::tr("%1 received; the result is not complete. The statement was canceled; "
                                         "anything it had changed is undone.").arg(Utils::toRows(store.rows()));
        switch (added)
        {
            case toResultStore::Added::ResultLimit:
                return QObject::tr("Stopped at %1 of stored rows: %2 To read more, raise \"Disk space for one result\" in "
                                   "Preferences, Database, and run the statement again.").arg(sizeOf(store.diskBytes())).arg(rows);
            case toResultStore::Added::TotalLimit:
                return QObject::tr("Stopped at the disk space for all results: %1 Close other results, or raise \"Disk space for "
                                   "all results\" in Preferences, Database, and run the statement again.").arg(rows);
            case toResultStore::Added::Reserve:
                return QObject::tr("Stopped: the disk holding the results has less free space than \"Free disk space to leave\" "
                                   "allows. %1").arg(rows);
            default:
                return store.failure() + QLatin1Char(' ') + rows;
        }
    }
}

void toEventQueryWorker::slotFetch()
{
    if (Stopped || Closed)
        return;
    try
    {
        try
        {
            QElapsedTimer slice;
            slice.start();
            QVector<QVariant> row;
            row.resize(qsizetype(ColumnCount));
            while (!Query.eof() && slice.elapsed() < 50)
            {
                for (unsigned i = 0; i < ColumnCount; i++)
                    row[int(i)] = Query.readValue().toQVariant();
                const toResultStore::Added added = Store->append(row);
                if (added != toResultStore::Added::Stored)
                {
                    stopAt(added, row);
                    return;
                }
            }
            if (!Store->publish())
            {
                endFetch(int(toEventQuery::Fetch::Failed), toResultStore::Added::WriteFailed);
                return;
            }
            const bool over = Query.eof();
            // the first rows at once, then twice a second
            if (over || !ToldFirst || SinceTold.elapsed() >= 500)
            {
                ToldFirst = true;
                SinceTold.restart();
                emit stored(Store->rows());
            }
            if (over)
            {
                endFetch(int(toEventQuery::Fetch::Complete), toResultStore::Added::Stored);
                return;
            }
            toTestBarrier::at("fetch.slice");
        }
        catch (...)
        {
            // a late error: the rows before it stay readable
            Store->publish();
            emit stored(Store->rows());
            throw;
        }
        QMetaObject::invokeMethod(this, &toEventQueryWorker::slotFetch, Qt::QueuedConnection);
    }
    CATCH_ALL
}

void toEventQueryWorker::stopAt(toResultStore::Added added, const QVector<QVariant> &row)
{
    // asked twice: when the limit is met and again just before a cancel
    QString why = Query.mayHaveWritten();
    if (why.isEmpty())
        why = Query.mayHaveWritten();
    if (why.isEmpty())
    {
        // a limit stops the reading; a file that could not be written fails it
        endFetch(int(added == toResultStore::Added::WriteFailed || added == toResultStore::Added::UnknownKind
                     ? toEventQuery::Fetch::Failed : toEventQuery::Fetch::Stopped), added);
        return;
    }
    // never canceled without the user: the rest stays on the server
    Store->publish();
    Held = row;
    Paused = true;
    emit stored(Store->rows());
    // what happened on the first line, why TOra waits on the second
    const QString where = added == toResultStore::Added::ResultLimit
                          ? tr("Paused at the limit for one result (%1 stored)").arg(sizeOf(Store->diskBytes()))
                          : added == toResultStore::Added::TotalLimit
                          ? tr("Paused at the disk space for all results")
                          : added == toResultStore::Added::Reserve
                          ? tr("Paused: the disk holding the results is nearly full")
                          : tr("Paused: %1").arg(Store->failure());
    const QString verb = toRowsVerb(SQL);
    const QString what = verb.isEmpty() ? tr("This statement") : tr("This %1").arg(verb);
    emit fetchPaused(tr("%1 · %2 received\n%3 may have changed data (%4). The transaction remains open. TOra will wait "
                        "for your choice before canceling.")
                     .arg(where).arg(Utils::toRows(Store->rows())).arg(what).arg(why),
                     added == toResultStore::Added::ResultLimit);
}

void toEventQueryWorker::slotChoose(int choice)
{
    if (Stopped || Closed)
        return;
    if (choice == int(toEventQuery::Choice::PauseSkipping))
    {
        // Stop while skipping: TOra stops reading; nothing goes to the server
        if (!Skipping)
            return;
        Skipping = false;
        Paused = true;
        emit skipping(Skipped);
        emit fetchPaused(tr("Skipping paused · %1 kept, %L2 read and not kept\nThe statement still runs on the server; "
                            "its transaction remains open. TOra will wait for your choice.").arg(Utils::toRows(Store->rows())).arg(Skipped), false);
        return;
    }
    // Stop of a statement that may have written ends as Cancel and Undo
    // while its rows still come, between two slices
    if (!Paused && !(choice == int(toEventQuery::Choice::CancelAndUndo) && Keeping && Store && !Skipping))
        return;
    Paused = false;
    try
    {
        if (choice == int(toEventQuery::Choice::KeepAndSkip))
        {
            if (!Held.isEmpty())
            {
                Held.clear();
                Skipped++;
            }
            Skipping = true;
            SinceTold.restart();
            emit skipping(Skipped);
            QMetaObject::invokeMethod(this, &toEventQueryWorker::slotSkip, Qt::QueuedConnection);
        }
        else if (choice == int(toEventQuery::Choice::ReadRemaining) && Skipped == 0)
        {
            // on past the limit for one result, up to the total and the reserve
            Store->liftResultLimit();
            const QVector<QVariant> row = std::exchange(Held, {});
            const toResultStore::Added added = Store->append(row);
            if (added != toResultStore::Added::Stored)
            {
                stopAt(added, row);
                return;
            }
            SinceTold.restart();
            QMetaObject::invokeMethod(this, &toEventQueryWorker::slotFetch, Qt::QueuedConnection);
        }
        else
        {
            Held.clear();
            if (Skipped > 0)
                Store->skipped(Skipped);
            Store->publish();
            // said only when the undo is confirmed: the last row may have
            // come already, and the statement with it
            QString why;
            if ((Undone = Query.undo(why)))
                endFetch(int(toEventQuery::Fetch::Stopped), toResultStore::Added::Stored,
                         tr("Canceled and undone at your choice: %1 received; the result is not complete. Anything the "
                            "statement had changed is undone; earlier work in the transaction is kept.").arg(Utils::toRows(Store->rows())));
            else
                endFetch(int(toEventQuery::Fetch::Failed), toResultStore::Added::Stored,
                         tr("Canceled at your choice, but the statement could not be undone (%1). What it changed may still "
                            "wait in the transaction: roll back before you commit.").arg(why));
        }
    }
    CATCH_ALL
}

void toEventQueryWorker::slotSkip()
{
    if (Stopped || Closed || !Skipping)
        return;
    try
    {
        try
        {
            QElapsedTimer slice;
            slice.start();
            while (!Query.eof() && slice.elapsed() < 50)
            {
                for (unsigned i = 0; i < ColumnCount; i++)
                    Query.readValue();
                Skipped++;
            }
            if (Query.eof())
            {
                Skipping = false;
                Store->skipped(Skipped);
                emit skipping(Skipped);
                endFetch(int(toEventQuery::Fetch::Partial), toResultStore::Added::Stored,
                         tr("%1 kept; %2 read and not kept, so the result is not complete. The statement ran to "
                            "its end; its changes stand.").arg(Utils::toRows(Store->rows()), Utils::toRows(Skipped)));
                return;
            }
            if (SinceTold.elapsed() >= 500)
            {
                SinceTold.restart();
                emit skipping(Skipped);
            }
        }
        catch (...)
        {
            Store->skipped(Skipped);
            emit skipping(Skipped);
            throw;
        }
        QMetaObject::invokeMethod(this, &toEventQueryWorker::slotSkip, Qt::QueuedConnection);
    }
    CATCH_ALL
}

void toEventQueryWorker::endFetch(int end, toResultStore::Added why, const QString &own)
{
    // the statement is ended on the session first: canceled and undone
    // alone when rows were left
    tellRemarks();
    Query.release();
    const bool sealed = Store->seal();
    if (!sealed)
        end = int(toEventQuery::Fetch::Failed);
    // after the seal, which counts the last rows written
    const QString said = !sealed ? Store->failure() : !own.isEmpty() ? own
                         : why == toResultStore::Added::Stored ? QString() : stoppedAt(why, *Store);
    emit stored(Store->rows());
    emit fetchEnded(end, said, Undone, Query.rowsProcessed());
    Stopped = true;
    // a Partial end is a statement that worked: only its result is short
    if (end != int(toEventQuery::Fetch::Complete) && end != int(toEventQuery::Fetch::Partial))
    {
        emit error(toConnection::exception(said));
        close();
        return;
    }
    commitAtEnd();
    close();
}

void toEventQueryWorker::slotRead()
{
    // a kept result is read from its store
    if (Keeping)
        return;
    try
    {
        //TLOG(7, toDecorator, __HERE__) << "toEventQueryWorker slot read" << std::endl;
        // told to stop: the stop itself is next in the queue, and nothing more is asked of the session here
        const auto told = [this]() { return CancelCondition->Told.load(); };
        if (told())
            return;
        if (Query.eof() || ColumnCount == 0 || Stopped)
        {
            if (!Stopped)
                commitAtEnd();
            Stopped = true;
            close();
            return;
        }

        unsigned maxRead = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::InitialFetchInt).toInt();
        // (a test has the rows arrive one at a time, and holds the reader between two)
        if (toTestBarrier::armed("read.batch"))
            maxRead = 1;
        ValuesList values;
        for (unsigned row = 0; row < maxRead && !told(); row++)
        {
            // (a row is given whole or not at all)
            const qsizetype whole = values.size();
            unsigned i = 0;
            for (; i < ColumnCount && !told() && !Query.eof(); i++)
                values.append(Query.readValue());
            if (i < ColumnCount && told())
                values.resize(whole);
        }

        if (values.size() > 0)
        {
            //QThread::sleep(5); // to simulate slow query
            emit data(values);    // must not access after this line
        }

        if (told())
            return;
        if (Query.eof())
        {
            Stopped = true;
            commitAtEnd();
            close();
        }
        else
            toTestBarrier::at("read.batch");
    }
    CATCH_ALL
}
