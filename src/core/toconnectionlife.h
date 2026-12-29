// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QString>

#include <functional>
#include <memory>

class toConnection;

/** What outlives a connection: the count of its uses and whether it may be
 *  deleted. A thread that lets go of a connection touches only this
 *  afterwards. See docs/CONNECTION-OWNERSHIP.md.
 */
struct toConnectionLife
{
    QMutex Lock;
    int Uses = 1;                   // the maker's, dropped by toConnection::retire
    bool Sealed = false;            // no new use
    bool Closed = false;            // delete with the last use
    bool Claimed = false;           // the deletion is on its way
    toConnection *Connection = nullptr;
};

/** Keeps a connection from being deleted. Taken on the interface thread
 *  before work for another thread is started, and carried into that work by
 *  value; a loan holds one too. A sealed connection gives no new use, a copy
 *  is always given.
 */
class TORA_EXPORT toConnectionUse
{
    public:
        toConnectionUse() = default;
        /** Throws a QString once the connection is closing. */
        explicit toConnectionUse(toConnection &connection);
        /** Holds nothing once the connection is closing. */
        static toConnectionUse ifOpen(toConnection &connection);
        /** For the code that already holds a use and hands one on. */
        static toConnectionUse another(const std::shared_ptr<toConnectionLife> &life);
        /** Takes over a use that is counted already (the maker's). */
        static toConnectionUse adopt(const std::shared_ptr<toConnectionLife> &life);
        toConnectionUse(const toConnectionUse &other);
        toConnectionUse(toConnectionUse &&other) noexcept = default;
        toConnectionUse &operator=(toConnectionUse other) noexcept;
        ~toConnectionUse();

        bool held() const
        {
            return bool(m_life);
        }
        void drop();

    private:
        std::shared_ptr<toConnectionLife> m_life;
};

namespace toConnectionDispatch
{
    /** Made on the interface thread, before the first connection. */
    TORA_EXPORT void prepare();
    /** Runs the call on the interface thread, later. */
    TORA_EXPORT void post(std::function<void()> call);
    /** The last use of a closed connection is gone. */
    void lastUseGone(const std::shared_ptr<toConnectionLife> &life);
    /** Connections deleted so far (the smoke test). */
    TORA_EXPORT int deleted();
}

/** Which thread opened a session and which ended it (the smoke test). */
namespace toSessionTrace
{
    /** A number for the calling thread that no later thread gets again;
     *  0 is the interface thread. */
    TORA_EXPORT int thread();
    TORA_EXPORT void ended(int openedOn);
    struct End
    {
        int openedOn, endedOn;
    };
    /** The sessions ended since the last call. */
    TORA_EXPORT QList<End> take();
}

/** Named points where a thread waits for the smoke test. Unarmed, a point
 *  costs one atomic read.
 */
namespace toTestBarrier
{
    TORA_EXPORT void at(const char *point);
    /** Whether the smoke test has armed the point: read where a test wants
     *  a different pace, not a wait. */
    TORA_EXPORT bool armed(const char *point);
    /** Only with --smoke-test. */
    TORA_EXPORT void arm(const QString &point);
    /** Whether a thread waits at the point now. */
    TORA_EXPORT bool reached(const QString &point);
    /** Lets the waiting thread, and any later one, pass. */
    TORA_EXPORT void open(const QString &point);
    /** Only with --smoke-test: the next thread to come to failAt() of the
     *  point gets an exception there, once. */
    TORA_EXPORT void failNext(const QString &point);
    TORA_EXPORT void failAt(const char *point);
}
