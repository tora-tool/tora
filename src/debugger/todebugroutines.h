// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#pragma once

#include "debugger/todebugcall.h"

class toConnectionSubLoan;

/** The overloads of a routine as ALL_ARGUMENTS lists them, each with its
 * parameters in order (and a function's value at position 0). A routine
 * that has none listed (one without parameters) comes back as one routine
 * with no parameters. A database call: never on the UI thread.
 */
QList<toDebugRoutine> toDebugRoutines(toConnectionSubLoan &loan, const QString &owner, const QString &package, const QString &name);

class toConnection;
/** The statement toDebugRoutines() reads, for those who read it in the
 * background themselves: binds owner, name, package; ten values a row.
 */
QString toDebugRoutinesSql(toConnection &connection);
/** The overloads made of the rows of that statement, as toDebugRoutines() gives them */
QList<toDebugRoutine> toDebugRoutinesOf(const QList<QStringList> &rows, const QString &owner, const QString &package, const QString &name);
