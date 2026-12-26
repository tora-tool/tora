// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The debugger's session object on the scripted engine: what it lets
// through, what it refuses, what it does when the target does not come
// back, and what the log holds. No database.

#include "debugger/todebugenginefake.h"
#include "debugger/todebuglog.h"
#include "debugger/todebugsession.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>

#include <functional>
#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what.toStdString() << "\n";
        ++failures;
    }
}

QMutex logLock;
QStringList logLines;

QStringList takeLog()
{
    QMutexLocker locker(&logLock);
    QStringList lines = logLines;
    logLines.clear();
    return lines;
}

int indexOf(const QStringList &lines, const QString &part, int from = 0)
{
    if (from < 0)
        return -1;  // the part before was not found
    for (int i = from; i < lines.size(); ++i)
    {
        if (lines.at(i).contains(part))
            return i;
    }
    return -1;
}

const toDebugUnit Main{QStringLiteral("HR"), QStringLiteral("MAIN_PROC"), QStringLiteral("PROCEDURE")};
const toDebugUnit Helper{QStringLiteral("HR"), QStringLiteral("HELPER"), QStringLiteral("FUNCTION")};

toDebugFakeStatement statement(int line, toDebugFakeStatement::Kind kind, const QString &name = QString(), const QString &text = QString(), int ms = 0)
{
    toDebugFakeStatement result;
    result.line = line;
    result.kind = kind;
    result.name = name;
    result.text = text;
    result.ms = ms;
    return result;
}

/** MAIN_PROC: lines 3-8, calls HELPER (lines 2-3) at line 5 */
QList<toDebugFakeUnit> program(const QList<toDebugFakeStatement> &extra = {})
{
    toDebugFakeUnit main;
    main.unit = Main;
    main.routine = QStringLiteral("MAIN_PROC");
    main.statements = {statement(3, toDebugFakeStatement::Assign, QStringLiteral("V_COUNT"), QStringLiteral("1")),
                       statement(4, toDebugFakeStatement::Assign, QStringLiteral("R.NAME"), QStringLiteral("King")),
                       statement(5, toDebugFakeStatement::Call, QStringLiteral("HELPER")),
                       statement(6, toDebugFakeStatement::Output, QString(), QStringLiteral("after the call")),
                       statement(7, toDebugFakeStatement::Assign, QStringLiteral("V_COUNT"), QStringLiteral("2"))};
    main.statements += extra;
    main.statements.append(statement(20, toDebugFakeStatement::Assign, QStringLiteral("V_DONE"), QStringLiteral("Y")));
    toDebugFakeUnit helper;
    helper.unit = Helper;
    helper.routine = QStringLiteral("HELPER");
    helper.statements = {statement(2, toDebugFakeStatement::Assign, QStringLiteral("L_X"), QStringLiteral("10")),
                         statement(3, toDebugFakeStatement::Assign, QStringLiteral("L_X"), QStringLiteral("11"))};
    return {main, helper};
}

/** A session with everything it reported kept */
struct Run
{
    toDebugSession session;
    QList<toDebugStop> stops;
    QList<toDebugOutcome> outcomes;
    QList<QList<toDebugFrame>> stacks;
    QList<QList<toDebugValue>> values;
    QList<toDebugValue> single;
    QStringList refusals, failed, output, sql;
    QList<QPair<int, int>> breakpointsSet;
    QStringList breakpointsFailed;

    explicit Run(const QList<toDebugFakeUnit> &units, const toDebugFakeOptions &options = toDebugFakeOptions())
        : session(new toDebugEngineFake(units, options))
    {
        QObject::connect(&session, &toDebugSession::stopped, [this](const toDebugStop &stop) { stops.append(stop); });
        QObject::connect(&session, &toDebugSession::finished, [this](const toDebugOutcome &outcome) { outcomes.append(outcome); });
        QObject::connect(&session, &toDebugSession::stack, [this](const QList<toDebugFrame> &frames) { stacks.append(frames); });
        QObject::connect(&session, &toDebugSession::variables, [this](int, const QList<toDebugValue> &list) { values.append(list); });
        QObject::connect(&session, &toDebugSession::children, [this](qint64, const QList<toDebugValue> &list) { values.append(list); });
        QObject::connect(&session, &toDebugSession::evaluated, [this](int, const QString &, const toDebugValue &value) { single.append(value); });
        QObject::connect(&session, &toDebugSession::valueSet, [this](qint64, const toDebugValue &value) { single.append(value); });
        QObject::connect(&session, &toDebugSession::refused, [this](const QString &request, const QString &why) { refusals.append(request + QStringLiteral(": ") + why); });
        QObject::connect(&session, &toDebugSession::requestFailed, [this](const QString &request, const QString &why) { failed.append(request + QStringLiteral(": ") + why); });
        QObject::connect(&session, &toDebugSession::output, [this](const QStringList &lines) { output += lines; });
        QObject::connect(&session, &toDebugSession::runningSql, [this](const QString &what) { sql.append(what); });
        QObject::connect(&session, &toDebugSession::breakpointSet, [this](int id, int line) { breakpointsSet.append({id, line}); });
        QObject::connect(&session, &toDebugSession::breakpointFailed, [this](int id, const QString &why) { breakpointsFailed.append(QString::number(id) + QStringLiteral(": ") + why); });
    }
};

/** Runs the event loop until the condition holds; false if it does not within the time */
bool until(const std::function<bool()> &condition, int ms = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition())
    {
        if (timer.elapsed() > ms)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

bool halted(Run &run, int count, int line, const QString &what)
{
    const bool ok = until([&]() { return run.stops.size() >= count || !run.outcomes.isEmpty(); }) && run.stops.size() == count && run.stops.last().line == line &&
                    run.session.state() == toDebugSession::Paused;
    check(ok, QStringLiteral("%1: halt %2 at line %3 (got %4 halt(s), last line %5, state %6, %7 outcome(s))")
                  .arg(what)
                  .arg(count)
                  .arg(line)
                  .arg(run.stops.size())
                  .arg(run.stops.isEmpty() ? 0 : run.stops.last().line)
                  .arg(int(run.session.state()))
                  .arg(run.outcomes.size()));
    return ok;
}

bool ended(Run &run, toDebugOutcome::Kind kind, const QString &what, int ms = 5000)
{
    const bool ok = until([&]() { return !run.outcomes.isEmpty(); }, ms) && run.outcomes.size() == 1 && run.outcomes.first().kind == kind;
    check(ok, QStringLiteral("%1: ends with outcome %2 (got %3 outcome(s), first %4)").arg(what).arg(int(kind)).arg(run.outcomes.size()).arg(run.outcomes.isEmpty() ? -1 : int(run.outcomes.first().kind)));
    return ok;
}

void runsToTheEnd()
{
    Run run(program());
    check(run.session.state() == toDebugSession::Idle, QStringLiteral("a new session is idle"));
    check(run.session.start(toDebugCall()), QStringLiteral("start is taken"));
    check(run.session.state() == toDebugSession::Starting && run.session.busyWith() == QLatin1String("start"), QStringLiteral("starting, busy with start"));
    ended(run, toDebugOutcome::Completed, QStringLiteral("no breakpoint"));
    check(run.stops.isEmpty(), QStringLiteral("no breakpoint: no halt"));
    check(run.output == QStringList{QStringLiteral("after the call")}, QStringLiteral("the output arrives with the end"));
    check(run.session.state() == toDebugSession::Idle && run.session.busyWith().isEmpty(), QStringLiteral("idle and free after the end"));
    check(!run.session.stop(), QStringLiteral("stop without a run is not taken"));

    // The same session runs again
    run.outcomes.clear();
    check(run.session.start(toDebugCall()), QStringLiteral("a second run starts"));
    ended(run, toDebugOutcome::Completed, QStringLiteral("second run"));
}

void stepsAndReads()
{
    Run run(program());
    const int first = run.session.setBreakpoint(Main, 4);
    run.session.start(toDebugCall());
    if (!halted(run, 1, 4, QStringLiteral("breakpoint")))
        return;
    check(run.stops.last().reason == toDebugStop::Breakpoint && run.stops.last().breakpoint == first && run.stops.last().unit == Main, QStringLiteral("the halt names the breakpoint and the unit"));

    check(run.session.requestVariables(0), QStringLiteral("variables are asked for"));
    check(until([&]() { return run.values.size() == 1; }), QStringLiteral("variables arrive"));
    check(run.values.size() == 1 && run.values.first().size() == 1 && run.values.first().first().name == QLatin1String("V_COUNT") && run.values.first().first().text == QLatin1String("1"),
          QStringLiteral("line 4 not yet executed: only V_COUNT = 1"));

    run.session.stepOver();
    halted(run, 2, 5, QStringLiteral("step over"));
    run.session.stepInto();
    if (!halted(run, 3, 2, QStringLiteral("step into the call")))
        return;
    check(run.stops.last().unit == Helper && run.stops.last().frames == 2, QStringLiteral("inside HELPER, two frames"));

    run.session.requestStack();
    check(until([&]() { return run.stacks.size() == 1; }), QStringLiteral("the stack arrives"));
    if (run.stacks.size() == 1)
    {
        const QList<toDebugFrame> &frames = run.stacks.first();
        check(frames.size() == 2 && frames.at(0).unit == Helper && frames.at(0).line == 2 && frames.at(1).unit == Main && frames.at(1).line == 5, QStringLiteral("stack: HELPER:2 called from MAIN_PROC:5"));
    }

    // The caller's variables: a record with a member
    run.values.clear();
    run.session.requestVariables(1);
    check(until([&]() { return run.values.size() == 1; }) && run.values.first().size() == 2, QStringLiteral("the caller has V_COUNT and R"));
    if (run.values.size() == 1 && run.values.first().size() == 2)
    {
        const toDebugValue record = run.values.first().at(1);
        check(record.name == QLatin1String("R") && record.hasChildren, QStringLiteral("R is a record"));
        run.session.requestChildren(record.id);
        check(until([&]() { return run.values.size() == 2; }) && run.values.at(1).size() == 1 && run.values.at(1).first().name == QLatin1String("NAME") && run.values.at(1).first().text == QLatin1String("King"),
              QStringLiteral("its member NAME = King"));
    }

    run.session.evaluate(1, QStringLiteral("V_COUNT"));
    check(until([&]() { return run.single.size() == 1; }) && run.single.first().text == QLatin1String("1"), QStringLiteral("evaluate V_COUNT in the caller"));
    if (run.single.size() == 1)
    {
        run.session.setValue(run.single.first().id, QStringLiteral("41"));
        check(until([&]() { return run.single.size() == 2; }) && run.single.at(1).text == QLatin1String("41"), QStringLiteral("set V_COUNT"));
    }
    run.session.evaluate(0, QStringLiteral("NO_SUCH"));
    check(until([&]() { return run.single.size() == 3; }) && !run.single.at(2).available, QStringLiteral("an unknown name is not available, not a wrong value"));

    run.session.stepOut();
    halted(run, 4, 6, QStringLiteral("step out, back in the caller"));
    check(run.stops.last().frames == 1, QStringLiteral("one frame after step out"));

    // A value read before the target ran is gone
    if (run.single.size() >= 1)
    {
        run.session.requestChildren(run.single.first().id);
        check(until([&]() { return run.failed.size() == 1; }) && run.session.busyWith().isEmpty(), QStringLiteral("children of a stale value: failed, and the session is free again"));
    }

    run.session.runTo(Main, 20);
    halted(run, 5, 20, QStringLiteral("run to line 20"));
    check(run.output == QStringList{QStringLiteral("after the call")}, QStringLiteral("output arrives at the halt after it was written"));
    run.session.resume();
    ended(run, toDebugOutcome::Completed, QStringLiteral("resume to the end"));
}

void oneRequestAtATime()
{
    toDebugFakeOptions options;
    options.controllerDelayMs = 150;  // a step takes a while, as on a slow network
    Run run(program(), options);
    run.session.setBreakpoint(Main, 3);
    QString why;
    run.session.start(toDebugCall());
    check(!run.session.start(toDebugCall(), &why) && why.contains(QLatin1String("busy with start")), QStringLiteral("a second start is refused: ") + why);
    check(!run.session.requestStack(&why), QStringLiteral("stack is refused while starting"));
    if (!halted(run, 1, 3, QStringLiteral("breakpoint")))
        return;
    run.refusals.clear();
    takeLog();

    QElapsedTimer timer;
    timer.start();
    check(run.session.stepOver(), QStringLiteral("step over is taken"));
    check(!run.session.stepOver(&why) && why == QLatin1String("busy with step over"), QStringLiteral("the second step over is refused at once: ") + why);
    check(!run.session.stepInto(&why) && !run.session.resume(&why) && !run.session.stepOut(&why) && !run.session.runTo(Main, 20, &why), QStringLiteral("so are step into, resume, step out and run to"));
    check(!run.session.requestStack(&why) && !run.session.requestVariables(0, &why) && !run.session.evaluate(0, QStringLiteral("V_COUNT"), &why), QStringLiteral("and the requests that read"));
    check(timer.elapsed() < 100, QStringLiteral("none of that waited for the engine (%1 ms)").arg(timer.elapsed()));
    check(run.session.state() == toDebugSession::Running, QStringLiteral("running while the step is out"));
    check(run.refusals.size() == 8, QStringLiteral("each refusal was signaled (%1)").arg(run.refusals.size()));

    halted(run, 2, 4, QStringLiteral("the one step moved one line"));
    // Nothing was kept for later: no further halt comes by itself
    check(!until([&]() { return run.stops.size() > 2 || !run.outcomes.isEmpty(); }, 600), QStringLiteral("the refused requests were not run later"));
    const QStringList log = takeLog();
    check(indexOf(log, QStringLiteral("request step over refused: busy with step over")) >= 0, QStringLiteral("the refusal is in the log"));

    // Reads: one at a time too
    check(run.session.requestStack(), QStringLiteral("stack is taken when halted"));
    check(!run.session.requestVariables(0, &why) && why == QLatin1String("busy with stack"), QStringLiteral("variables refused while the stack is out: ") + why);
    check(until([&]() { return run.stacks.size() == 1; }), QStringLiteral("the stack arrives"));
    check(run.session.requestVariables(0), QStringLiteral("then variables are taken"));
    check(until([&]() { return run.values.size() == 1; }), QStringLiteral("and arrive"));
    run.session.stop();
    ended(run, toDebugOutcome::Stopped, QStringLiteral("stop while halted"));
}

void pauseAndBreakpointsWhileRunning()
{
    Run run(program({statement(10, toDebugFakeStatement::Spin, QString(), QString(), 4000), statement(11, toDebugFakeStatement::Assign, QStringLiteral("V_AFTER"), QStringLiteral("1")),
                     statement(12, toDebugFakeStatement::Assign, QStringLiteral("V_AFTER"), QStringLiteral("2"))}));
    QString why;
    check(!run.session.pause(&why), QStringLiteral("pause without a run is refused"));
    run.session.start(toDebugCall());
    check(until([&]() { return run.session.state() == toDebugSession::Running; }), QStringLiteral("running"));
    check(!run.session.requestStack(&why) && !why.isEmpty(), QStringLiteral("stack is refused while the code runs: ") + why);
    until([]() { return false; }, 150);  // the target is in the loop at line 10 by now
    check(run.session.pause(), QStringLiteral("pause is taken"));
    check(!run.session.pause(&why), QStringLiteral("a second pause is refused"));
    if (!halted(run, 1, 10, QStringLiteral("pause in the loop")))
        return;
    check(run.stops.last().reason == toDebugStop::Pause, QStringLiteral("the reason is pause"));

    // A breakpoint set while running is in force at once with this engine
    check(run.session.resume(), QStringLiteral("resume"));
    const int id = run.session.setBreakpoint(Main, 12);
    const int wrong = run.session.setBreakpoint(Main, 99);
    check(until([&]() { return run.breakpointsSet.size() == 1 && run.breakpointsFailed.size() == 1; }), QStringLiteral("the engine answers for both breakpoints"));
    check(run.breakpointsSet.size() == 1 && run.breakpointsSet.first().first == id, QStringLiteral("line 12 is set"));
    check(run.breakpointsFailed.size() == 1 && run.breakpointsFailed.first().startsWith(QString::number(wrong) + QLatin1Char(':')), QStringLiteral("line 99 has no code: ") + run.breakpointsFailed.value(0));
    run.session.pause();
    halted(run, 2, 10, QStringLiteral("pause again"));
    run.session.clearBreakpoint(wrong);
    run.session.enableBreakpoint(id, false);
    run.session.runTo(Main, 20);
    halted(run, 3, 20, QStringLiteral("the disabled breakpoint is passed"));
    run.session.stop();
    ended(run, toDebugOutcome::Stopped, QStringLiteral("stop"));
}

void breakpointsKeptUntilTheHalt()
{
    toDebugFakeOptions options;
    options.breakpointsWhileRunning = false;  // as DBMS_DEBUG: its controller is blocked while the target runs
    options.canPause = false;
    Run run(program({statement(10, toDebugFakeStatement::Spin, QString(), QString(), 300), statement(11, toDebugFakeStatement::Assign, QStringLiteral("V_AFTER"), QStringLiteral("1")),
                     statement(12, toDebugFakeStatement::Assign, QStringLiteral("V_AFTER"), QStringLiteral("2"))}),
            options);
    run.session.setBreakpoint(Main, 11);
    run.session.start(toDebugCall());
    check(until([&]() { return run.session.state() == toDebugSession::Running; }), QStringLiteral("running"));
    QString why;
    check(!run.session.pause(&why) && why.contains(QLatin1String("cannot halt")), QStringLiteral("pause is refused by an engine that cannot: ") + why);
    const int later = run.session.setBreakpoint(Main, 12);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    check(run.breakpointsSet.isEmpty(), QStringLiteral("the breakpoint is not sent while the target runs"));
    halted(run, 1, 11, QStringLiteral("first breakpoint"));
    check(until([&]() { return run.breakpointsSet.size() == 1; }) && run.breakpointsSet.first().first == later, QStringLiteral("it is sent at the halt"));
    run.session.resume();
    halted(run, 2, 12, QStringLiteral("and holds"));
    run.session.resume();
    ended(run, toDebugOutcome::Completed, QStringLiteral("to the end"));
}

void stopDuringSql()
{
    // The target waits for a row lock: no line is reached, pause cannot halt it, stop ends it
    Run run(program({statement(10, toDebugFakeStatement::Sql, QString(), QStringLiteral("waiting for a row lock held by session 123"), 60000)}));
    run.session.setStopLimit(3000);
    run.session.setBreakpoint(Main, 7);
    run.session.start(toDebugCall());
    if (!halted(run, 1, 7, QStringLiteral("breakpoint before the SQL")))
        return;
    run.session.stepOver();
    if (!halted(run, 2, 10, QStringLiteral("at the SQL statement")))
        return;
    takeLog();
    run.session.stepOver();  // the SQL at line 10 holds it
    check(until([&]() { return run.sql.size() == 1; }), QStringLiteral("the session reports the running SQL"));
    check(run.sql.value(0).contains(QLatin1String("row lock")), QStringLiteral("with what it waits for"));
    check(run.session.state() == toDebugSession::Running && run.session.busyWith() == QLatin1String("step over"), QStringLiteral("still busy with the step"));
    check(run.session.pause(), QStringLiteral("pause is taken"));
    check(!until([&]() { return run.stops.size() > 2; }, 300), QStringLiteral("but does not halt a SQL statement"));

    QElapsedTimer timer;
    timer.start();
    check(run.session.stop(), QStringLiteral("stop is taken while busy"));
    check(run.session.stop(), QStringLiteral("and a second time, without harm"));
    check(run.session.state() == toDebugSession::Stopping, QStringLiteral("stopping"));
    ended(run, toDebugOutcome::Stopped, QStringLiteral("stop during SQL"));
    check(timer.elapsed() < 2000, QStringLiteral("within the limit (%1 ms)").arg(timer.elapsed()));
    check(!run.outcomes.isEmpty() && run.outcomes.first().uncommitted, QStringLiteral("the outcome says the run left changes uncommitted"));
    check(run.session.state() == toDebugSession::Idle, QStringLiteral("idle after the stop"));

    const QStringList log = takeLog();
    const int taken = indexOf(log, QStringLiteral("request step over taken"));
    const int inSql = indexOf(log, QStringLiteral("in SQL for"), taken);
    const int shown = indexOf(log, QStringLiteral("the target is running SQL"), taken);
    const int stop = indexOf(log, QStringLiteral("request stop taken (was busy with step over)"), shown);
    const int sent = indexOf(log, QStringLiteral("break sent to the target"), stop);
    const int broke = indexOf(log, QStringLiteral("SQL ended by the break"), sent);
    const int idle = indexOf(log, QStringLiteral("state Stopping -> Idle"), broke);
    check(taken >= 0 && inSql > taken && shown > taken && stop > shown && sent > stop && broke > sent && idle > broke,
          QStringLiteral("the log holds the run in order (%1 %2 %3 %4 %5 %6 %7)").arg(taken).arg(inSql).arg(shown).arg(stop).arg(sent).arg(broke).arg(idle));
    bool stamped = !log.isEmpty();
    for (const QString &line : log)
        stamped = stamped && line.size() > 14 && line.at(2) == QLatin1Char(':') && line.at(8) == QLatin1Char('.') && line.contains(QLatin1String(" [")) && line.contains(QLatin1String("] debugger "));
    check(stamped, QStringLiteral("every line has the time to the millisecond and the thread"));
    QStringList threads;
    for (const QString &line : log)
    {
        const QString thread = line.section(QLatin1Char('['), 1, 1).section(QLatin1Char(']'), 0, 0);
        if (!threads.contains(thread))
            threads.append(thread);
    }
    check(threads.size() == 3, QStringLiteral("lines of three threads: the caller's, the controller's, the target's (%1)").arg(threads.size()));

    // The session is usable again
    run.outcomes.clear();
    run.stops.clear();
    check(run.session.start(toDebugCall()), QStringLiteral("a new run after the stop"));
    halted(run, 1, 7, QStringLiteral("the new run halts at the breakpoint"));
    run.session.stop();
    ended(run, toDebugOutcome::Stopped, QStringLiteral("and is stopped"));
}

void targetDoesNotComeBack()
{
    toDebugFakeStatement stuck = statement(10, toDebugFakeStatement::Sql, QString(), QString(), 2500);
    stuck.ignoresBreak = true;
    toDebugFakeOptions options;
    options.shutdownWaitMs = 200;
    Run run(program({stuck}), options);
    run.session.setStopLimit(500);
    run.session.start(toDebugCall());
    check(until([&]() { return run.sql.size() == 1; }), QStringLiteral("in SQL"));
    QElapsedTimer timer;
    timer.start();
    run.session.stop();
    ended(run, toDebugOutcome::Abandoned, QStringLiteral("a target that ignores the break"), 2000);
    check(timer.elapsed() >= 450 && timer.elapsed() < 1500, QStringLiteral("after the stop limit, not later (%1 ms)").arg(timer.elapsed()));
    check(run.session.state() == toDebugSession::Dead, QStringLiteral("the session is dead"));
    QString why;
    check(!run.session.start(toDebugCall(), &why) && why.contains(QLatin1String("abandoned")), QStringLiteral("and starts nothing more: ") + why);
    // The late end of the abandoned target reaches nobody
    check(!until([&]() { return run.outcomes.size() > 1; }, 2500), QStringLiteral("the abandoned target's end is not reported"));
    timer.restart();
}

void errorsAndFailures()
{
    {
        Run run(program({statement(10, toDebugFakeStatement::Raise, QString(), QStringLiteral("ORA-20001: no such employee"))}));
        run.session.start(toDebugCall());
        ended(run, toDebugOutcome::Failed, QStringLiteral("an unhandled error"));
        if (!run.outcomes.isEmpty())
            check(run.outcomes.first().error.contains(QLatin1String("ORA-20001")) && run.outcomes.first().unit == Main && run.outcomes.first().line == 10, QStringLiteral("with its text, unit and line"));
        check(run.session.state() == toDebugSession::Idle, QStringLiteral("idle after the error"));
    }
    {
        toDebugFakeOptions options;
        options.startError = QStringLiteral("ORA-24247: network access denied by access control list (ACL)");
        Run run(program(), options);
        run.session.start(toDebugCall());
        ended(run, toDebugOutcome::EngineLost, QStringLiteral("an engine that cannot start"));
        check(run.session.state() == toDebugSession::Idle && run.session.busyWith().isEmpty(), QStringLiteral("idle and free after it"));
    }
}

void closingNeverHangs()
{
    QElapsedTimer timer;
    {
        Run run(program());
        run.session.setBreakpoint(Main, 5);
        run.session.start(toDebugCall());
        halted(run, 1, 5, QStringLiteral("halted before closing"));
        timer.start();
    }
    check(timer.elapsed() < 1000, QStringLiteral("closing while halted returns at once (%1 ms)").arg(timer.elapsed()));
    {
        Run run(program({statement(10, toDebugFakeStatement::Sql, QString(), QString(), 60000)}));
        run.session.start(toDebugCall());
        check(until([&]() { return run.sql.size() == 1; }), QStringLiteral("in SQL before closing"));
        timer.restart();
    }
    check(timer.elapsed() < 1000, QStringLiteral("closing during SQL returns at once (%1 ms)").arg(timer.elapsed()));
    {
        toDebugFakeStatement stuck = statement(10, toDebugFakeStatement::Sql, QString(), QString(), 4000);
        stuck.ignoresBreak = true;
        toDebugFakeOptions options;
        options.shutdownWaitMs = 5000;  // the engine's thread is held longer than the caller waits
        Run run(program({stuck}), options);
        run.session.start(toDebugCall());
        check(until([&]() { return run.sql.size() == 1; }), QStringLiteral("in SQL that ignores the break"));
        timer.restart();
    }
    check(timer.elapsed() >= 1900 && timer.elapsed() < 3000, QStringLiteral("closing with a target that does not come back waits two seconds, no more (%1 ms)").arg(timer.elapsed()));
    // The thread left behind ends by itself and takes the engine with it
    QElapsedTimer rest;
    rest.start();
    while (rest.elapsed() < 2500)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

void logOffByDefault()
{
    toDebugLog::setEnabled(false);
    takeLog();
    {
        Run run(program());
        run.session.setBreakpoint(Main, 5);
        run.session.start(toDebugCall());
        halted(run, 1, 5, QStringLiteral("a run without the log"));
        QString why;
        run.session.stepOver();
        run.session.stepOver(&why);
        run.session.stop();
        ended(run, toDebugOutcome::Stopped, QStringLiteral("stopped"));
    }
    check(takeLog().isEmpty(), QStringLiteral("switched off, the log gets nothing"));
    toDebugLog::setEnabled(true);
    check(toDebugLog::cut(QStringLiteral("a\nb")) == QLatin1String("a\\nb") && toDebugLog::cut(QString(200, QLatin1Char('x'))).size() == 80, QStringLiteral("values are cut for the log"));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    check(!toDebugLog::enabled(), QStringLiteral("the log is off by default"));
    toDebugLog::setSink([](const QString &line) {
        QMutexLocker locker(&logLock);
        logLines.append(line);
    });
    toDebugLog::setEnabled(true);

    runsToTheEnd();
    stepsAndReads();
    oneRequestAtATime();
    pauseAndBreakpointsWhileRunning();
    breakpointsKeptUntilTheHalt();
    stopDuringSql();
    targetDoesNotComeBack();
    errorsAndFailures();
    closingNeverHangs();
    logOffByDefault();

    // the sessions' threads are deleted by events posted to this thread
    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    if (failures == 0)
        std::cout << "debugsessiontest: all passed\n";
    return failures == 0 ? 0 : 1;
}
