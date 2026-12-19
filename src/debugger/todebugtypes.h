// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QMetaType>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** What crosses between the debugger's interface and an engine: plain data
 * only. Nothing here holds a handle of OCI or of the JDWP connection, so
 * every value may be copied to another thread. (docs/DEBUGGER-PLAN.md)
 */

/** A unit of PL/SQL as the dictionary names it */
struct toDebugUnit
{
    QString owner;
    QString name;
    QString type;  // PROCEDURE, FUNCTION, PACKAGE BODY, TRIGGER, ... or empty for an anonymous block

    bool operator==(const toDebugUnit &other) const = default;
    QString text() const
    {
        return owner.isEmpty() ? name : owner + QLatin1Char('.') + name;
    }
};

/** What a debug run executes: an anonymous block, which calls the routine
 * with the arguments the user gave
 */
struct toDebugCall
{
    QString text;
    toDebugUnit unit;  // the routine the block was written for, if any: for messages
    /** Values of the block's bind variables that are read (in, inout), by
     * name; a name missing or a null string is NULL
     */
    QMap<QString, QString> values;
    /** Halt where an exception is raised (Toad's default), except for the
     * errors listed (ORA numbers, as 1403): those go on without a halt.
     * A breakpoint on an error halts for it either way
     */
    bool breakOnExceptions = true;
    QList<int> ignoredErrors;
    /** The schema the block runs in (CURRENT_SCHEMA); empty: the login's own */
    QString schema;
    /** The text shown when the run halts in the block itself; empty: the
     * block has no source tab (a call made for a routine)
     */
    QString source;
};

/** Where a run from the SQL Editor halts on entry: the header line of a
 * stored routine the block calls (docs/DEBUG-FROM-EDITOR.md)
 */
struct toDebugEntry
{
    toDebugUnit unit;
    int line = 0;
    QString routine;  // as the user knows it: owner.name or owner.package.routine
};

/** What a bind variable of the call gave back (out, inout) */
struct toDebugResult
{
    QString name;
    QString text;
    bool isNull = false;
};

struct toDebugBreakpoint
{
    int id = 0;  // given by toDebugSession, never 0 once set
    toDebugUnit unit;
    int line = 0;
    bool enabled = true;
    int hitCount = 0;  // stop at the n-th time only, 0 = every time
    /** Not a line: halt where this error (an ORA number, as 1476) is raised; unit and line are empty */
    int error = 0;
};

struct toDebugFrame
{
    int index = 0;  // 0 = where the code is now
    toDebugUnit unit;
    QString routine;
    int line = 0;
    bool hasSource = true;  // false: wrapped, or compiled without debug information
};

struct toDebugValue
{
    qint64 id = 0;  // the engine's name for it, valid until the target runs again
    QString name;
    QString type;
    QString text;
    bool isNull = false;
    bool available = true;  // false: text says why it cannot be read
    bool hasChildren = false;
    bool changeable = false;
    QString note;  // what to know about the text: that it is only the start of a CLOB
};

/** Why the target halted */
struct toDebugStop
{
    enum Reason
    {
        Breakpoint,
        Step,
        Pause,
        Exception
    };
    Reason reason = Step;
    toDebugUnit unit;
    int line = 0;
    int frames = 0;
    int breakpoint = 0;  // its id, with Breakpoint
    QString exception;   // its text, with Exception
};

/** How a run ended */
struct toDebugOutcome
{
    enum Kind
    {
        Completed,  // the call returned
        Failed,     // the user's code raised an error that nothing handled
        Stopped,    // by the user
        EngineLost, // the engine or one of its connections failed; hint says what to do
        Abandoned   // the target did not answer a stop in time: its session is given up
    };
    Kind kind = Completed;
    QString error;  // Failed, EngineLost
    QString hint;
    // EngineLost before the call ran, because the database could not connect
    // back to TOra: an engine that needs no such connection may still work
    bool callbackFailed = false;
    // The user's call had been sent to the database: its code may have run,
    // in part or whole, whatever the outcome says
    bool callRan = false;
    toDebugUnit unit;  // where the error was raised, if known
    int line = 0;
    bool uncommitted = false;
    QList<toDebugResult> results;  // Completed: the call's out binds, in the order written
};

Q_DECLARE_METATYPE(toDebugUnit)
Q_DECLARE_METATYPE(toDebugCall)
Q_DECLARE_METATYPE(toDebugBreakpoint)
Q_DECLARE_METATYPE(toDebugFrame)
Q_DECLARE_METATYPE(toDebugValue)
Q_DECLARE_METATYPE(toDebugStop)
Q_DECLARE_METATYPE(toDebugOutcome)

/** Makes the types above known to queued connections; call once, from any thread */
void toDebugRegisterTypes();
