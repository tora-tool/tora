// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toconnectionlife.h"
#include "core/toconnection.h"
#include "core/toquestion.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QWaitCondition>

#include <atomic>

namespace
{
    QObject *Dispatcher = nullptr;
    std::atomic<int> Deleted{0};

    void release(std::shared_ptr<toConnectionLife> &life)
    {
        if (!life)
            return;
        bool last = false;
        {
            QMutexLocker lock(&life->Lock);
            --life->Uses;
            Q_ASSERT(life->Uses >= 0);
            if (life->Uses == 0 && life->Closed && !life->Claimed)
                last = life->Claimed = true;
        }
        // from here this thread must not touch the connection
        if (last)
        {
            toTestBarrier::at("use.last");
            toConnectionDispatch::lastUseGone(life);
        }
        life.reset();
    }

    // A question or a modal window may have been opened by code that still
    // holds the connection without a use.
    bool questionOpen()
    {
        return toQuestion::open() != nullptr;
    }

    void reap(const std::shared_ptr<toConnectionLife> &life)
    {
        if (questionOpen())
        {
            QTimer::singleShot(200, Dispatcher, [life] { reap(life); });
            return;
        }
        toConnection *connection = nullptr;
        {
            QMutexLocker lock(&life->Lock);
            std::swap(connection, life->Connection);
        }
        if (connection)
        {
            delete connection;
            ++Deleted;
        }
    }
}

toConnectionUse::toConnectionUse(toConnection &connection)
    : m_life(connection.life())
{
    QMutexLocker lock(&m_life->Lock);
    if (m_life->Sealed)
    {
        lock.unlock();
        m_life.reset();
        throw qApp->translate("toConnection", "This connection is closed.");
    }
    ++m_life->Uses;
}

toConnectionUse toConnectionUse::ifOpen(toConnection &connection)
{
    toConnectionUse use;
    std::shared_ptr<toConnectionLife> life = connection.life();
    QMutexLocker lock(&life->Lock);
    if (!life->Sealed)
    {
        ++life->Uses;
        use.m_life = life;
    }
    return use;
}

toConnectionUse toConnectionUse::another(const std::shared_ptr<toConnectionLife> &life)
{
    toConnectionUse use;
    QMutexLocker lock(&life->Lock);
    Q_ASSERT_X(life->Uses > 0, "toConnectionUse", "a use handed on by code that holds none");
    ++life->Uses;
    use.m_life = life;
    return use;
}

toConnectionUse toConnectionUse::adopt(const std::shared_ptr<toConnectionLife> &life)
{
    toConnectionUse use;
    use.m_life = life;
    return use;
}

toConnectionUse::toConnectionUse(const toConnectionUse &other)
    : m_life(other.m_life)
{
    if (m_life)
    {
        QMutexLocker lock(&m_life->Lock);
        ++m_life->Uses;
    }
}

toConnectionUse &toConnectionUse::operator=(toConnectionUse other) noexcept
{
    std::swap(m_life, other.m_life);
    return *this;
}

toConnectionUse::~toConnectionUse()
{
    release(m_life);
}

void toConnectionUse::drop()
{
    release(m_life);
}

void toConnectionDispatch::prepare()
{
    if (!Dispatcher)
    {
        Q_ASSERT(QThread::currentThread() == QCoreApplication::instance()->thread());
        Dispatcher = new QObject(QCoreApplication::instance());
    }
}

void toConnectionDispatch::post(std::function<void()> call)
{
    QMetaObject::invokeMethod(Dispatcher, std::move(call), Qt::QueuedConnection);
}

void toConnectionDispatch::lastUseGone(const std::shared_ptr<toConnectionLife> &life)
{
    post([life] { reap(life); });
}

int toConnectionDispatch::deleted()
{
    return Deleted.load();
}

namespace
{
    std::atomic<int> Threads{0};
    QMutex TraceLock;
    QList<toSessionTrace::End> Ends;
}

int toSessionTrace::thread()
{
    if (QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread())
        return 0;
    thread_local const int number = ++Threads;
    return number;
}

void toSessionTrace::ended(int openedOn)
{
    static const bool kept = QCoreApplication::instance() && QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
    if (!kept)
        return;
    const int here = thread();
    QMutexLocker lock(&TraceLock);
    if (Ends.size() < 10000)
        Ends.append({openedOn, here});
}

QList<toSessionTrace::End> toSessionTrace::take()
{
    QMutexLocker lock(&TraceLock);
    QList<End> all;
    all.swap(Ends);
    return all;
}

namespace
{
    struct Barrier
    {
        bool open = false;
        int waiting = 0;
    };
    std::atomic<int> Armed{0};
    QMutex BarrierLock;
    QWaitCondition BarrierChanged;
    QHash<QString, Barrier> Barriers;
}

void toTestBarrier::at(const char *point)
{
    if (Armed.load(std::memory_order_relaxed) == 0)
        return;
    // the interface thread runs the test: it is never held
    if (QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread())
        return;
    QMutexLocker lock(&BarrierLock);
    const QString name = QString::fromLatin1(point);
    if (!Barriers.contains(name))
        return;
    ++Barriers[name].waiting;
    BarrierChanged.wakeAll();
    while (!Barriers[name].open)
        BarrierChanged.wait(&BarrierLock);
    --Barriers[name].waiting;
    BarrierChanged.wakeAll();
}

bool toTestBarrier::armed(const char *point)
{
    if (Armed.load(std::memory_order_relaxed) == 0)
        return false;
    QMutexLocker lock(&BarrierLock);
    return Barriers.contains(QString::fromLatin1(point));
}

namespace
{
    std::atomic<int> Failing{0};
    QSet<QString> FailPoints;
}

void toTestBarrier::failNext(const QString &point)
{
    if (!QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")))
        return;
    QMutexLocker lock(&BarrierLock);
    if (!FailPoints.contains(point))
    {
        FailPoints.insert(point);
        ++Failing;
    }
}

void toTestBarrier::failAt(const char *point)
{
    if (Failing.load(std::memory_order_relaxed) == 0)
        return;
    const QString name = QString::fromLatin1(point);
    {
        QMutexLocker lock(&BarrierLock);
        if (!FailPoints.remove(name))
            return;
        --Failing;
    }
    throw QString("A failure the test asked for, at %1.").arg(name);
}

void toTestBarrier::arm(const QString &point)
{
    if (!QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")))
        return;
    QMutexLocker lock(&BarrierLock);
    Barriers.insert(point, Barrier());
    ++Armed;
}

bool toTestBarrier::reached(const QString &point)
{
    QMutexLocker lock(&BarrierLock);
    return Barriers.value(point).waiting > 0;
}

void toTestBarrier::open(const QString &point)
{
    QMutexLocker lock(&BarrierLock);
    if (!Barriers.contains(point))
        return;
    Barriers[point].open = true;
    BarrierChanged.wakeAll();
    while (Barriers[point].waiting > 0)
        BarrierChanged.wait(&BarrierLock);
    Barriers.remove(point);
    --Armed;
}
