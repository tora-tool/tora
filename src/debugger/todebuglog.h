// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

#include <functional>

/** The debugger's log: every request, reply and change of state of its
 * threads, one line each, with the time to the millisecond and the id of the
 * thread that wrote it, so that a hang can be read from the log alone.
 *
 * Off by default and switched at run time; a line that is not wanted costs
 * one test of an atomic flag (use the macro, which does not build the text
 * then). May be called from any thread.
 *
 * Never logged: bind values, source text, passwords. Values of variables are
 * cut with toDebugLog::cut().
 */
namespace toDebugLog
{
bool enabled();
void setEnabled(bool on);

/** Where the lines go; the program sets this once at its start (the Logging
 * docklet's store), a test sets its own. Called with a lock held: one line at
 * a time, in the order written.
 */
void setSink(std::function<void(const QString &line)> sink);

/** Writes "hh:mm:ss.zzz [thread] debugger <who>: <text>" */
void write(const QString &who, const QString &text);

/** A value for the log: at most 80 characters, line ends shown as "\n" */
QString cut(const QString &value);
}

#define TODEBUGLOG(who, text)                        \
    do                                               \
    {                                                \
        if (toDebugLog::enabled())                   \
            toDebugLog::write((who), (text));        \
    } while (false)
