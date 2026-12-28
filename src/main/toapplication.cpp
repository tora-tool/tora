// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "main/toapplication.h"

#include "core/toquestion.h"
#include "core/utils.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>

#include <atomic>
#include <cstdio>
#include <exception>

namespace
{
    std::atomic<int> Caught(0);
}

toApplication::toApplication(int &argc, char **argv)
    : QApplication(argc, argv)
{
}

int toApplication::caught()
{
    return Caught.load();
}

bool toApplication::notify(QObject *receiver, QEvent *event)
{
    const toQuestion::Dispatch handled(event);
    if (toQuestion::tooSoon(receiver, event))
        return true;
    try
    {
        return QApplication::notify(receiver, event);
    }
    catch (const QString &text)
    {
        report(text);
    }
    catch (const std::exception &error)
    {
        report(QString::fromLocal8Bit(error.what()));
    }
    catch (...)
    {
        report(QCoreApplication::translate("toApplication", "An error of an unknown kind ended what was being done."));
    }
    return false;
}

void toApplication::report(const QString &text) noexcept
{
    try
    {
        ++Caught;
        fprintf(stderr, "TOra: an error ended at the event loop: %s\n", qPrintable(text));
        fflush(stderr);
        // thrown at every tick of a timer or every repaint, it is said once
        {
            static QMutex guard;
            static QString last;
            static QElapsedTimer since;
            const QMutexLocker locked(&guard);
            if (text == last && since.isValid() && since.elapsed() < 2000)
                return;
            last = text;
            since.start();
        }
        // by the interface thread and after this event: the event may be one
        // of a worker thread, or a repaint
        QMetaObject::invokeMethod(qApp, [text]()
        {
            try
            {
                Utils::toStatusMessage(text);
            }
            catch (...)
            {
            }
        }, Qt::QueuedConnection);
    }
    catch (...)
    {
    }
}
