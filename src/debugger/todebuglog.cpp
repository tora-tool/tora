// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebuglog.h"

#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QTime>

#include <atomic>

namespace
{
std::atomic<bool> on{false};
QMutex lock;
std::function<void(const QString &)> sink;
}

bool toDebugLog::enabled()
{
    return on.load(std::memory_order_relaxed);
}

void toDebugLog::setEnabled(bool enable)
{
    on.store(enable);
}

void toDebugLog::setSink(std::function<void(const QString &)> to)
{
    QMutexLocker locker(&lock);
    sink = std::move(to);
}

void toDebugLog::write(const QString &who, const QString &text)
{
    // The time is taken under the lock, so that the lines are in the order of their times
    QMutexLocker locker(&lock);
    if (!sink)
        return;
    sink(QStringLiteral("%1 [%2] debugger %3: %4")
             .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")))
             .arg(quintptr(QThread::currentThreadId()), 0, 16)
             .arg(who, text));
}

QString toDebugLog::cut(const QString &value)
{
    QString text = value;
    text.replace(QLatin1Char('\r'), QString());
    text.replace(QLatin1Char('\n'), QLatin1String("\\n"));
    if (text.size() > 80)
        text = text.left(77) + QLatin1String("...");
    return text;
}
