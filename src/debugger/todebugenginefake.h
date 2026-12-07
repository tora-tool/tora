// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugengine.h"

#include <QtCore/QPointer>

#include <memory>

class QThread;

/** A statement of the scripted program the fake engine "debugs" */
struct toDebugFakeStatement
{
    enum Kind
    {
        Assign,  // name := text; a name "r.a" is member a of record r
        Call,    // calls the unit called name
        Sql,     // sits in the SQL engine for ms: no line is reached, only a break ends it early
        Spin,    // PL/SQL that takes ms: can be paused
        Raise,   // raises text, which nothing handles
        Output   // a line of DBMS_OUTPUT
    };
    int line = 0;
    Kind kind = Assign;
    QString name;
    QString text;
    int ms = 0;
    bool ignoresBreak = false;  // Sql: the session that does not come back
};

struct toDebugFakeUnit
{
    toDebugUnit unit;
    QString routine;
    QList<toDebugFakeStatement> statements;
};

struct toDebugFakeOptions
{
    bool canPause = true;
    bool breakpointsWhileRunning = true;
    int controllerDelayMs = 0;  // every request takes this long in the engine's thread, as a database call would
    int shutdownWaitMs = 2000;
    QString startError;  // if set, the run cannot begin (no listener, no privilege)
};

/** The engine without a database: a real target thread walks a scripted
 * program, a real controller thread answers the requests, with the same
 * waits and races the real engines have. For the tests of toDebugSession
 * and for building the interface before an engine exists.
 */
class toDebugEngineFake : public toDebugEngine
{
    Q_OBJECT

public:
    /** The first unit is the one the call runs */
    explicit toDebugEngineFake(const QList<toDebugFakeUnit> &units, const toDebugFakeOptions &options = toDebugFakeOptions());
    ~toDebugEngineFake() override;

    QString name() const override
    {
        return QStringLiteral("fake");
    }
    bool canPause() const override
    {
        return m_options.canPause;
    }
    bool breakpointsWhileRunning() const override
    {
        return m_options.breakpointsWhileRunning;
    }

    struct State;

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
    void command(int which, const QString &request);
    void delay() const;

    toDebugFakeOptions m_options;
    std::shared_ptr<State> m_state;
    QPointer<QThread> m_target;
};
