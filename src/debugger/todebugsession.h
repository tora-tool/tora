// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugtypes.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QMap>
#include <QtCore/QObject>
#include <QtCore/QTimer>

class QThread;
class toDebugEngine;

/** One debugger window's side of a debug session: lives in the thread of
 * its maker (the UI thread), owns the engine and the thread the engine
 * works in, and never blocks. (docs/DEBUGGER-PLAN.md, "Threads and
 * connections" and "One request at a time")
 *
 * It keeps no queue of requests. It is either free or busy with one
 * request, and one that comes while it is busy is refused at once: the
 * function returns false, refused() says why, and the log has it. The
 * state is kept here, on the caller's side, and not in the engine's thread,
 * because a request on its way to another thread is already in a queue.
 * Breakpoints and stop() are taken in every state.
 */
class toDebugSession : public QObject
{
    Q_OBJECT

public:
    enum State
    {
        Idle,      // no run; start() is possible
        Starting,  // start() given, the engine has not answered
        Running,   // the target runs
        Paused,    // the target is halted; reading and stepping are possible
        Stopping,  // stop() given, the run has not ended
        Dead       // the target was abandoned: this session takes nothing more
    };
    Q_ENUM(State)

    /** Takes the engine over and moves it to a new thread */
    explicit toDebugSession(toDebugEngine *engine, QObject *parent = nullptr);
    /** Stops a run and ends the engine's thread; waits for that two seconds
     * at most, then leaves the thread to end by itself
     */
    ~toDebugSession() override;

    State state() const
    {
        return m_state;
    }
    /** The request not yet answered ("step over", "stack", ...), or empty */
    QString busyWith() const
    {
        return m_busyWith;
    }
    /** How long that request has been out, for "Waiting for the database... (Ns)" */
    int busySeconds() const;

    QString engineName() const;
    bool canPause() const;

    /** How long a stop may take before the target is abandoned */
    void setStopLimit(int milliseconds)
    {
        m_stopLimitMs = milliseconds;
    }

    /** Each returns whether the request was taken; if not and why is given, it says why */
    bool start(const toDebugCall &call, QString *why = nullptr);
    bool resume(QString *why = nullptr);
    bool stepInto(QString *why = nullptr);
    bool stepOver(QString *why = nullptr);
    bool stepOut(QString *why = nullptr);
    bool runTo(const toDebugUnit &unit, int line, QString *why = nullptr);
    bool pause(QString *why = nullptr);
    bool requestStack(QString *why = nullptr);
    bool requestVariables(int frame, QString *why = nullptr);
    bool requestChildren(qint64 variable, QString *why = nullptr);
    bool evaluate(int frame, const QString &name, QString *why = nullptr);
    bool setValue(qint64 variable, const QString &text, QString *why = nullptr);

    /** Between runs: ends the debugged session's transaction; answered by transactionEnded() */
    bool commit(QString *why = nullptr);
    bool rollback(QString *why = nullptr);

    /** Taken whenever there is a run; false only without one */
    bool stop();

    /** Breakpoints live here across runs. A change is sent to the engine at
     * once when it can take it, else when the target next halts.
     */
    int setBreakpoint(const toDebugUnit &unit, int line, int hitCount = 0);
    /** A breakpoint on an error (an ORA number, as 1476): halts where it is raised */
    int setErrorBreakpoint(int error);
    void enableBreakpoint(int id, bool on);
    void clearBreakpoint(int id);
    QList<toDebugBreakpoint> breakpoints() const
    {
        return m_breakpoints.values();
    }

signals:
    void stateChanged(toDebugSession::State state, toDebugSession::State before);
    void refused(const QString &request, const QString &why);

    void stopped(const toDebugStop &stop);
    void finished(const toDebugOutcome &outcome);
    void stack(const QList<toDebugFrame> &frames);
    void variables(int frame, const QList<toDebugValue> &values);
    void children(qint64 variable, const QList<toDebugValue> &values);
    void evaluated(int frame, const QString &name, const toDebugValue &value);
    void valueSet(qint64 variable, const toDebugValue &value);
    void requestFailed(const QString &request, const QString &why);
    void output(const QStringList &lines);
    /** The exception of the last halt was caught by a handler at this line */
    void handled(const QString &error, const toDebugUnit &unit, int line);
    void runningSql(const QString &what);
    void breakpointSet(int id, int line);
    void breakpointFailed(int id, const QString &why);
    void transactionEnded(bool commit, const QString &error);

private:
    enum Needs
    {
        NeedsIdle,
        NeedsPaused
    };
    bool take(const QString &request, Needs needs, State next, QString *why);
    bool refuse(const QString &request, const QString &reason, QString *why);
    void setState(State state);
    void answered(const QString &what);
    bool current(quint64 run, const char *what, bool whileStopping = false) const;
    void sendBreakpoint(const toDebugBreakpoint &breakpoint);
    void sendPending();
    void stopLimitPassed();

    void engineStarted(quint64 run);
    void engineStopped(quint64 run, const toDebugStop &stop);
    void engineFinished(quint64 run, const toDebugOutcome &outcome);

    toDebugEngine *m_engine;
    QThread *m_thread;
    State m_state = Idle;
    QString m_busyWith;
    QElapsedTimer m_busySince;
    quint64 m_run = 0;
    bool m_pauseAsked = false;
    int m_stopLimitMs = 30000;
    QTimer m_stopLimit;

    QMap<int, toDebugBreakpoint> m_breakpoints;
    int m_nextBreakpoint = 1;
    QList<int> m_pendingBreakpoints;  // ids changed or cleared while the engine could not take it
};
