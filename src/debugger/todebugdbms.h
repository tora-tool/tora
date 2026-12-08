// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugtypes.h"

#include <QtCore/QList>
#include <QtCore/QString>

/** What the DBMS_DEBUG engine knows of the package, without a database:
 * its codes, what an event means for the debugger, and the texts the
 * engine reads back. The values are those of SYS.DBMS_DEBUG's
 * specification (rdbms/admin/dbmspb.sql), the same since Oracle 8i.
 */
namespace toDebugDbms
{
enum Reason
{
    ReasonNone = 0,
    ReasonInterpreterStarting = 2,
    ReasonBreakpoint = 3,
    ReasonSql = 4,
    ReasonEnter = 6,
    ReasonReturn = 7,
    ReasonFinish = 8,
    ReasonLine = 9,
    ReasonInterrupt = 10,
    ReasonException = 11,
    ReasonWatch = 14,
    ReasonExit = 15,
    ReasonHandler = 16,
    ReasonTimeout = 17,
    ReasonUnhandled = 19,
    ReasonInstantiate = 20,
    ReasonAbort = 21,
    ReasonKnlExit = 25
};

enum Result
{
    Success = 0,
    ErrorBogusFrame = 1,
    ErrorNoDebugInfo = 2,
    ErrorNoSuchObject = 3,
    ErrorUnknownType = 4,
    ErrorIllegalValue = 5,
    ErrorIllegalNull = 6,
    ErrorValueMalformed = 7,
    ErrorOther = 8,
    ErrorNameIncomplete = 11,
    ErrorIllegalLine = 12,
    ErrorNoSuchBreakpoint = 13,
    ErrorIdleBreakpoint = 14,
    ErrorStaleBreakpoint = 15,
    ErrorBadHandle = 16,
    ErrorUnimplemented = 17,
    ErrorIndexedTable = 18,
    ErrorIllegalIndex = 19,
    ErrorDeferred = 27,
    ErrorException = 28,
    ErrorCommunication = 29,
    ErrorTimeout = 31,
    ErrorNullValue = 32,
    ErrorNullCollection = 40
};

enum Break
{
    Run = 0,
    BreakException = 2,
    BreakAnyCall = 12,
    BreakReturn = 16,
    BreakNextLine = 32,
    BreakAnyReturn = 512,
    BreakHandler = 2048,
    AbortExecution = 8192
};

enum Namespace
{
    NamespaceCursor = 0,
    NamespaceSpecOrTopLevel = 1,
    NamespaceBody = 2,
    NamespaceTrigger = 3,
    NamespaceNone = 255
};

/** The flags of CONTINUE for each way of going on */
constexpr int StepIntoFlags = BreakNextLine | BreakAnyCall;
constexpr int StepOverFlags = BreakNextLine;
constexpr int StepOutFlags = BreakAnyReturn;

/** For the log */
QString reasonName(int reason);
QString resultName(int result);

/** What an event the target reported means for the debugger */
enum class Event
{
    Halt,      // show it: the target waits at a line
    GoOn,      // not for the user: continue with the flags in force
    Ending     // the interpreter is leaving the call: continue, the call returns
};
Event classify(int reason, bool terminated);
/** For a Halt: why, as the interface says it */
toDebugStop::Reason stopReason(int reason);

/** The unit type the dictionary uses for a LibunitType, empty for an anonymous block or a cursor */
QString unitType(int libunitType);
/** The namespace a breakpoint or a package variable of a unit of this type is in */
int unitNamespace(const QString &type);

/** A value that could not be read, in words, from the result of GET_VALUE
 * or GET_INDEXES; empty for the results that are values (success, null)
 */
QString valueProblem(int result);

/** A cursor's value ("flags:1, rowcount:3, knlflags:0") in words: "open, 3 rows fetched" */
QString cursorText(const QString &value);

/** One frame of PRINT_BACKTRACE as the engine's statement returns it: fields
 * separated by character 31, frames by character 30, outermost first
 */
QList<toDebugFrame> parseBacktrace(const QString &text);

/** Where an error was raised, from its message stack: the first
 * "ORA-06512: at ..." line. Line 0 if none is given.
 */
struct Place
{
    toDebugUnit unit;
    int line = 0;
};
Place raisedAt(const QString &error);
/** The first line of an error message stack, without the line end */
QString firstMessage(const QString &error);

/** What GET_VALUE gives for a LOB ("open=F, temp=T, length=100,
 * chunksize=16300, data=xxxx..."): its text and length; other text as it is */
QString lobText(const QString &value);

/** An error of a run without what the database driver adds about TOra's
 * own block around the call ("error at SQL position ...", "last SQL
 * statement ..."), nor the last frame when it is TOra's block ("ORA-06512:
 * at line 2" after a stored unit's frame): the ORA- lines */
QString runError(const QString &error);

/** The assignment SET_VALUE executes to give a variable of a type a value
 * typed by the user. Characters and dates are quoted; numbers, booleans and
 * NULL go as they are, after a check. False and why if the text is not a
 * value of the type.
 */
bool assignment(const QString &target, const QString &type, const QString &text, QString *statement, QString *why);
}
