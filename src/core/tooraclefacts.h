// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/tora_export.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

class toConnection;

/** What TOra asks an Oracle database once for each connection, in the
 * background: which DBA_ dictionary views the login can read (todbaviews.h),
 * how many instances the database has and which one the connection is on,
 * and whether the GV$ views can be read (tools/tooraclecluster.h).
 *
 * The questions are statements, so they are never asked by the thread of
 * the interface: start() hands them to a thread of the pool when the
 * connection is made. Until they are answered the interface's thread is
 * told "not known yet" (and goes on as for a login that can read the ALL_
 * views of one instance only); any other thread waits for the answer.
 */
namespace toOracleFacts
{
    struct Facts
    {
        QStringList DbaViews;       // of toDbaViews::views(), those the login can read
        int Instances = 0;          // open instances of the database; 0 when GV$INSTANCE cannot be read
        QString OwnInstance;        // the instance of this connection ("1")
        bool GlobalViews = false;   // every GV$ view of globalViews() can be read
        QString GlobalViewsError;   // the database's answer when not
        QString CharacterSet;       // the set the database stores CHAR, VARCHAR2 and CLOB in ("AL32UTF8")
    };

    /** The GV$ views TOra reads on a cluster database. */
    TORA_EXPORT const QStringList &globalViews();

    /** Asks in the background. Called when the connection has been made;
     * does nothing for other databases than Oracle. */
    TORA_EXPORT void start(toConnection &connection);

    /** The answers. False while they are not there: for the interface's
     * thread at once, for any other thread never (it waits). False as well
     * for other databases than Oracle. */
    TORA_EXPORT bool get(const toConnection &connection, Facts *facts);

    /** Whether the answers are there (true for other databases than Oracle). */
    TORA_EXPORT bool known(const toConnection &connection);

    /** The connection is going away: waits for its questions to end and
     * drops what was known of it. */
    TORA_EXPORT void forget(const toConnection &connection);

    /** How many of the questions were asked by the interface's thread since
     * the program started: none, as it should be. */
    TORA_EXPORT int askedOnInterfaceThread();
}
