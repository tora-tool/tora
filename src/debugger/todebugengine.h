// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugtypes.h"

#include <QtCore/QObject>

#include <atomic>

/** One way of debugging PL/SQL: DBMS_DEBUG_JDWP, DBMS_DEBUG, or the scripted
 * engine of the tests. (docs/DEBUGGER-PLAN.md, "Engine interface")
 *
 * An engine belongs to a toDebugSession, which moves it to a thread of its
 * own (the controller thread) and is the only caller. Every slot runs in
 * that thread and may block there for as long as the database takes; the
 * engine runs the user's call in a second thread it makes itself (the target
 * thread). Nothing here is ever called from the UI thread except the three
 * functions marked "any thread", which never block.
 *
 * The session lets one request through at a time, so a slot is not called
 * while the answer to the one before is owed; breakpoint changes and stop()
 * are the exceptions and may come at any time.
 *
 * Every signal carries the number of the run it belongs to, as start() got
 * it, so that the session can drop what a run that is over still sends.
 */
class toDebugEngine : public QObject
{
    Q_OBJECT

public:
    toDebugEngine();
    ~toDebugEngine() override;

    /** For the status line and the log. Any thread. */
    virtual QString name() const = 0;
    /** Whether running code can be halted (JDWP) or not (DBMS_DEBUG). Any thread. */
    virtual bool canPause() const = 0;
    /** Whether a breakpoint can be changed while the target runs; if not,
     * the session keeps the change until the target next halts. Any thread.
     */
    virtual bool breakpointsWhileRunning() const = 0;

    /** Asks the target to give up what it is doing, a running SQL statement
     * included (OCIBreak), and marks the run as being stopped. Any thread,
     * never blocks. The session calls stop() as well, which does the rest
     * in the engine's thread when that is free.
     */
    void requestStop();

    /** The target did not come back in time: nothing more is to be reported
     * for it and its database session is to be closed, not reused. Any
     * thread, never blocks.
     */
    void abandon();

    bool stopRequested() const
    {
        return m_stopRequested.load();
    }
    bool abandoned() const
    {
        return m_abandoned.load();
    }

public slots:
    /** Starts a run; calls start(). Answered by started() or finished(). */
    void begin(quint64 run, const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints);

    /** Answered by breakpointSet() or breakpointFailed(). Setting one that
     * exists replaces it (line, enabled, hit count).
     */
    virtual void setBreakpoint(const toDebugBreakpoint &breakpoint) = 0;
    virtual void clearBreakpoint(int id) = 0;

    /** Each answered by stopped() or finished(), whenever the target gets there */
    virtual void resume() = 0;
    virtual void stepInto() = 0;
    virtual void stepOver() = 0;
    virtual void stepOut() = 0;
    virtual void runTo(const toDebugUnit &unit, int line) = 0;

    /** Halts running code at its next line; answered by stopped() then, which
     * can be long after: not while a SQL statement runs.
     */
    virtual void pause() = 0;

    /** Ends the run: answered by finished() with Stopped. requestStop() has
     * been called before.
     */
    virtual void stop() = 0;

    /** Only while the target is halted; each answered by its signal or by requestFailed() */
    virtual void requestStack() = 0;
    virtual void requestVariables(int frame) = 0;
    virtual void requestChildren(qint64 variable) = 0;
    virtual void evaluate(int frame, const QString &name) = 0;
    virtual void setValue(qint64 variable, const QString &text) = 0;

    /** Between runs only: ends the transaction the target session holds,
     * committed or rolled back as the user chose. Answered by
     * transactionEnded().
     */
    virtual void endTransaction(bool commit) = 0;

    /** The session is going away: ends the target thread, waiting no longer
     * than a few seconds for it. Blocks; the engine's thread ends after it.
     */
    virtual void shutdown() = 0;

signals:
    void started(quint64 run);
    void stopped(quint64 run, const toDebugStop &stop);
    void finished(quint64 run, const toDebugOutcome &outcome);

    void stack(quint64 run, const QList<toDebugFrame> &frames);
    void variables(quint64 run, int frame, const QList<toDebugValue> &values);
    void children(quint64 run, qint64 variable, const QList<toDebugValue> &values);
    void evaluated(quint64 run, int frame, const QString &name, const toDebugValue &value);
    void valueSet(quint64 run, qint64 variable, const toDebugValue &value);
    /** A request that reads or sets could not be done; the target is still halted */
    void requestFailed(quint64 run, const QString &request, const QString &why);

    /** Lines of DBMS_OUTPUT */
    void output(quint64 run, const QStringList &lines);
    /** The exception the target last halted for was caught by a handler at this line */
    void handled(quint64 run, const QString &error, const toDebugUnit &unit, int line);
    /** The running target is inside a SQL statement; what says what it waits
     * for where that can be read, else it is empty
     */
    void runningSql(quint64 run, const QString &what);

    void breakpointSet(quint64 run, int id, int line);
    /** Answer to endTransaction(); error is empty when it was done */
    void transactionEnded(bool commit, const QString &error);
    void breakpointFailed(quint64 run, int id, const QString &why);

protected:
    /** The run the engine is in or was last in */
    quint64 run() const
    {
        return m_run;
    }

    /** Runs the call; the breakpoints are those to begin with */
    virtual void start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints) = 0;

    /** The part of requestStop() the engine does: any thread, never blocks */
    virtual void interruptTarget() = 0;
    /** The part of abandon() the engine does: any thread, never blocks */
    virtual void abandonTarget() = 0;

private:
    quint64 m_run = 0;
    std::atomic<bool> m_stopRequested{false};
    std::atomic<bool> m_abandoned{false};
};
