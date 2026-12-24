// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugengine.h"
#include "core/toqvalue.h"

#include <QtCore/QSet>
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QPointer>

#include <memory>

class QThread;
class toConnection;
class toConnectionSubLoan;
struct toDebugScope;

/** The engine on SYS.DBMS_DEBUG (docs/DEBUGGER-PLAN.md, "The DBMS_DEBUG
 * engine"). It needs no grant from a DBA beyond DEBUG CONNECT SESSION and
 * no network path back to the PC, so it is the one that works everywhere;
 * it cannot halt running code.
 *
 * Two sessions of the connection's pool, neither given back while the
 * engine lasts: the target, which a thread of the engine's own uses to run
 * the user's call with debugging on, and the controller, which this
 * object uses in the engine's thread to attach to the target and drive it
 * (SYNCHRONIZE, CONTINUE, GET_VALUE, ...). While the target runs the
 * controller waits in SYNCHRONIZE a second at a time, so that Stop and the
 * end of the call are seen between two waits.
 *
 * Both sessions are kept from one run to the next (the target holds what
 * the run left uncommitted) and closed, not given back to the pool, when
 * the engine goes: debugging leaves settings in a session that nobody
 * else should get.
 */
class toDebugEngineDbmsDebug : public toDebugEngine
{
    Q_OBJECT

public:
    explicit toDebugEngineDbmsDebug(toConnection &connection);
    /** How long a session halted with no debugger left waits before it
     * ends its run by itself (seconds; an hour unless a test sets it) */
    static void setTargetTimeoutForTests(int seconds);
    ~toDebugEngineDbmsDebug() override;

    QString name() const override;
    bool canPause() const override
    {
        return false;
    }
    bool breakpointsWhileRunning() const override
    {
        return false;
    }

    /** What the target thread and the engine share; public for the thread's function only */
    struct Target;

public slots:
    void setBreakpoint(const toDebugBreakpoint &breakpoint) override;
    void clearBreakpoint(int id) override;
    void resume() override;
    void stepInto() override;
    void stepOver() override;
    void stepOut() override;
    void runTo(const toDebugUnit &unit, int line) override;
    void pause() override;
    void stop() override;
    void requestStack() override;
    void requestVariables(int frame) override;
    void requestChildren(qint64 variable) override;
    void evaluate(int frame, const QString &name) override;
    void setValue(qint64 variable, const QString &text) override;
    void endTransaction(bool commit) override;
    void shutdown() override;

protected:
    void start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints) override;
    void interruptTarget() override;
    void abandonTarget() override;

private:
    /** What SYNCHRONIZE and CONTINUE say of the target */
    struct Info
    {
        int result = 0;
        int reason = 0;
        int line = 0;
        bool terminated = false;
        int breakpoint = 0;  // Oracle's number
        int depth = 0;
        toDebugUnit unit;
        int oer = 0;         // the error of an exception event
        QString oerText;     // and its message
    };

    /** A value shown to the user: how to read it again */
    struct Held
    {
        enum Kind
        {
            Scalar,
            Cursor,
            Record,      // fields known from a declared type
            RowType,     // fields read from the dictionary
            Collection,
            Unknown      // a record whose fields cannot be known (FOR r IN (SELECT ...))
        };
        Kind kind = Scalar;
        int frame = 0;
        toDebugUnit unit;  // set for a package variable, read through a handle
        int unitNamespace = 0;
        QString expression;  // what GET_VALUE is given
        QString shown;
        QString type;
        QList<QPair<QString, QString>> fields;  // Record
        QString element;                        // Collection: the type of an element; RowType: the table
        std::shared_ptr<const toDebugScope> scope;  // for the types the fields and elements name
    };

    /** One value as the batch statement read it */
    struct Read
    {
        int result = 0;
        int length = 0;
        QString text;
    };

    static void runTarget(const std::shared_ptr<Target> &target, const toDebugCall &call);
    static bool callTarget(Target &target, const toDebugCall &call, QString *callError, QStringList *lines, bool *uncommitted, QList<toDebugResult> *results);

    void finishRun(const toDebugOutcome &outcome, const QStringList &lines);
    void report(const toDebugOutcome &outcome, const QStringList &lines);
    void controllerLost(const QString &error);
    void dropController();

    void schedulePoll(int ms = 0);
    void poll();
    void handle(const Info &info);
    Info runtime(int flags);
    void go(int flags, const QString &request);

    void armBreakpoints();
    int placeBreakpoint(const toDebugBreakpoint &breakpoint, QString *why);
    void removeBreakpoint(int oracle);

    bool readStack(QString *why);
    QString sourceOf(const toDebugUnit &unit);
    std::shared_ptr<const toDebugScope> scopeOf(int frame, QString *why);
    Held held(const std::shared_ptr<const toDebugScope> &scope, int frame, const QString &name, const QString &type, int declaredKind) const;
    QList<toDebugValue> show(const QList<Held> &list);
    QList<Read> readValues(int frame, const toDebugUnit &unit, int unitNamespace, const QStringList &expressions);
    toDebugValue value(const Held &given, const Read &read);
    /** Elements of a collection, from GET_INDEXES; *result is its answer */
    /** Rows of SQLIndexes, by a block where the server fails it as a query */
    QStringList indexRows(const toQueryParams &params);
    int countOf(const Held &held, int *result);

    toConnection &m_connection;
    std::shared_ptr<Target> m_target;
    QPointer<QThread> m_thread;
    std::unique_ptr<toConnectionSubLoan> m_controller;
    bool m_valuesOneByOne = false;   // the server fails DBMS_DEBUG called from a query
    QString m_attachedTo;

    toDebugCall m_call;
    bool m_active = false;     // a run goes on: polled until the target is done
    bool m_reported = false;   // finished() was sent for this run
    bool m_halted = false;
    bool m_armed = false;      // the breakpoints are set in the target
    int m_flags = 0;           // CONTINUE's flags for the last command
    int m_haltDepth = 0;       // stack depth at the last halt
    int m_stepDepth = 0;       // depth a step over or out began at
    int m_exceptionFlags = 0;  // BreakException when the run halts on exceptions or has breakpoints on errors
    QSet<int> m_ignored;       // errors that go on without a halt
    QString m_raised;          // the error of the last halt for an exception, until a handler is reached
    int m_passed = 0;          // exceptions gone on from without a halt, this run (for the log)
    int m_next = -1;           // the flags of the CONTINUE the next poll sends; -1: SYNCHRONIZE
    bool m_sqlSaid = false;
    bool m_offStarted = false;  // DEBUG_OFF has begun in the target
    bool m_offDone = false;     // and ended: nothing more is debugged in this run
    QElapsedTimer m_since;

    QMap<int, toDebugBreakpoint> m_breakpoints;  // by TOra's id
    QMap<int, int> m_oracle;                     // TOra's id -> Oracle's number
    QMap<int, int> m_hits;
    int m_runTo = 0;  // Oracle's number of the breakpoint of Run to
    QList<int> m_placed;  // Oracle's numbers of all set: they outlive a run in the target session

    QList<toDebugFrame> m_frames;  // read while halted, else empty
    QMap<int, std::shared_ptr<const toDebugScope>> m_scopes;
    QHash<QString, QString> m_sources;  // for the run
    QList<Held> m_values;               // id - 1 -> how to read it; valid while halted
};
