// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QtCore/QObject>
#include <QtCore/QSemaphore>
#include <QtCore/QThread>
#include <future>
#include <type_traits>

// A pooled session outlives its borrowers. Qt requires the driver and all
// its queries to stay on the thread that opened it, even between loans.
// Calls finish before returning to the borrower, so its arguments stay live
// and exceptions travel back to the calling code, never through Qt.
class toSqlSessionThread final : private QThread
{
    public:
        toSqlSessionThread()
        {
            setObjectName(QStringLiteral("TOra SQL session"));
            start();
            ready.acquire();
        }

        ~toSqlSessionThread() override
        {
            quit();
            wait();
        }

        bool here() const { return QThread::currentThread() == this; }

        template<class Function>
        auto call(Function function) -> std::invoke_result_t<Function>
        {
            if (here())
                return function();
            using Result = std::invoke_result_t<Function>;
            std::packaged_task<Result()> task(std::move(function));
            auto answer = task.get_future();
            if (!QMetaObject::invokeMethod(receiver, [&task] { task(); }, Qt::BlockingQueuedConnection))
                throw QStringLiteral("The SQL session thread is unavailable.");
            return answer.get();
        }

    private:
        void run() override
        {
            QObject target;
            receiver = &target;
            ready.release();
            exec();
        }

        QSemaphore ready;
        QObject *receiver = nullptr;
};
