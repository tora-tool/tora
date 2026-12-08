// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugenginejdwp.h"

#include <QString>

class toConnection;

/** What Preferences, PL/SQL Debugger keeps about the engine, and what the
 * debugger has learned about a connection
 */
namespace toDebugSettings
{
    enum Engine
    {
        Automatic,  // JDWP; DBMS_DEBUG where the database cannot connect back
        Jdwp,
        DbmsDebug
    };
    Engine engine();
    void setEngine(Engine engine);

    /** Where the database is told to connect to: Preferences, or what was
     * set for this connection alone
     */
    toDebugEngineJdwp::Callback callback(const toConnection &connection);
    toDebugEngineJdwp::Callback callback();
    void setCallback(const toDebugEngineJdwp::Callback &callback);
    bool hasOwnCallback(const toConnection &connection);
    /** set false: the connection uses Preferences again */
    void setOwnCallback(const toConnection &connection, bool set, const toDebugEngineJdwp::Callback &callback = toDebugEngineJdwp::Callback());

    /** Why this connection debugs with DBMS_DEBUG under Automatic: the
     * database could not connect back the last time. Empty: it has not
     * failed, or a test has passed since.
     */
    QString fallback(const toConnection &connection);
    void setFallback(const toConnection &connection, const QString &why);

    /** Which engine a new debug session of the connection uses */
    bool usesJdwp(const toConnection &connection);
}
