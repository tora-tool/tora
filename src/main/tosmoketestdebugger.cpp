// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: debugger. See tosmoketest.cpp.

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QPlainTextEdit>
#include "core/tolog.h"
#include "assistant/toassistanttools.h"
#include "assistant/toassistantsession.h"
#include "main/tosmoketestparts.h"
#include "tools/toparamget.h"

void toSmokeTest::debuggerTest()
{
    // On by default, with the engine that needs nothing of the network;
    // switched off, nothing of it is offered
    {
        m_doing = "PL/SQL Debugger switched off";
        const bool plainEngine = toDebugSettings::engine() == toDebugSettings::DbmsDebug;
        toTool *debuggerTool = nullptr, *editorTool = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Debugger")
                debuggerTool = tool;
            else if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
                editorTool = tool;
        // what is offered with the switch as it stands: tool, its page, Debug in a new PL/SQL Editor, the main menus
        auto offered = [&] {
            QStringList found;
            if (debuggerTool && debuggerTool->offered())
                found << "tool";
            QWidget holder;
            if (debuggerTool && debuggerTool->configurationTab(&holder))
                found << "Preferences page";
            if (auto *editor = editorTool ? qobject_cast<toPLSQL*>(editorTool->createWindow()) : nullptr)
            {
                QAction *debug = editor->findChild<QAction*>("plsqlDebug");
                if (!debug)
                    found << "(no plsqlDebug action)";
                else if (debug->isVisible())
                    found << "PL/SQL Editor Debug";
                toWorkSpaceSingle::Instance().closeToolWidget(editor);
                wait(300);
            }
            else
                found << "(no PL/SQL Editor)";
            if (auto *main = qobject_cast<QMainWindow*>(m_window))
                for (QMenu *menu : main->menuBar()->findChildren<QMenu*>())
                    for (QAction *action : menu->actions())
                        if (action->text() == "PL/SQL Debugger" && action->isVisible())
                            found << "menu " + menu->title().remove('&');
            return found;
        };
        auto &configuration = toConfigurationNewSingle::Instance();
        const bool byDefault = configuration.option(ToConfiguration::Global::DebuggerEnabledBool).toBool();
        configuration.setOption(ToConfiguration::Global::DebuggerEnabledBool, false);
        // the main menus are made at the start: switched off now, the entry goes at the next one
        const QStringList off = offered().filter(QRegularExpression("^(?!menu )"));
        configuration.setOption(ToConfiguration::Global::DebuggerEnabledBool, true);
        const QStringList on = offered();
        const bool onWhole = on.contains("tool") && on.contains("Preferences page") && on.contains("PL/SQL Editor Debug") && on.contains("menu Database");
        step("PL/SQL Debugger: on by default, with DBMS_DEBUG as its engine; the tool, its page and Debug are offered, and nothing of it when it is switched off",
             byDefault && plainEngine && off.isEmpty() && onWhole,
             QString("default %1, engine DBMS_DEBUG: %2; offered when off: [%3]; when on: [%4]").arg(byDefault ? "on" : "OFF").arg(plainEngine).arg(off.join(", "), on.join(", ")));
    }
    const QString name = "Debugger, DBMS_DEBUG";
    m_doing = name;
    if (otherSession("select count(*) from session_privs where privilege = 'DEBUG CONNECT SESSION'") != "1")
    {
        step(name + ": skipped", true, "the login lacks DEBUG CONNECT SESSION");
        return;
    }
    const QString owner = otherSession("select user from dual");
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("debugclose"))
        return debuggerCloseTest(owner);
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("debugger"))
    {
        // Run alone: the engine's log to the output, to read a failure from
        toDebugLog::setSink([](const QString &line) { printf("log %s\n", qPrintable(line)); fflush(stdout); });
        toDebugLog::setEnabled(true);
    }
    // Line numbers below are those of the stored source: keep them in step
    const QString procedure =
        "create or replace procedure tora_dbg_smoke(p_in in number, p_out out varchar2) is\n" // 1
        "  type t_list is table of number index by pls_integer;\n"                            // 2
        "  l_count number := 0;\n"                                                            // 3
        "  l_list t_list; l_nums sys.odcinumberlist := sys.odcinumberlist(7, 8);\n"           // 4
        "  l_name varchar2(30) := 'start'; l_two varchar2(30) := 'one' || chr(10) || 'two';\n" // 5
        "begin\n"                                                                             // 6
        "  for i in 1 .. 3 loop\n"                                                            // 7
        "    l_list(i) := i * p_in;\n"                                                        // 8
        "    l_count := l_count + 1;\n"                                                       // 9
        "  end loop; dbms_output.put_line('loop over');\n"                                    // 10
        "  l_name := 'loop done';\n"                                                          // 11
        "  tora_dbg_smoke_pkg.bump(l_count);\n"                                               // 12
        "  dbms_output.put_line('count ' || l_count || ' ' || l_name);\n"                     // 13
        "  p_out := l_name;\n"                                                                // 14
        "end;";                                                                               // 15
    const QString specification =
        "create or replace package tora_dbg_smoke_pkg is\n"
        "  g_total number := 0;\n"
        "  procedure bump(p_by in number);\n"
        "  function twice(p in number) return number;\n"
        "end;";
    const QString body =
        "create or replace package body tora_dbg_smoke_pkg is\n"  // 1
        "  procedure bump(p_by in number) is\n"                   // 2
        "  begin\n"                                               // 3
        "    g_total := g_total + twice(p_by) - p_by;\n"         // 4
        "  end;\n"                                                // 5
        "  function twice(p in number) return number is\n"       // 6
        "  begin\n"                                               // 7
        "    return p * 2;\n"                                     // 8
        "  end;\n"                                                // 9
        "end;";
    const QString function =
        "create or replace function tora_dbg_smoke_fn(p_flag in boolean, p_when in out date, p_note out varchar2,\n"
        "                                             p_skip in number default 5) return number is\n"
        "begin\n"
        "  p_when := p_when + 1;\n"
        "  p_note := case when p_flag then 'yes' else 'no' end;\n"
        "  return p_skip * 2;\n"
        "end;";
    // A handled exception (line 6), then an unhandled one (line 11) when p_mode = 1; a CLOB of 100 characters
    const QString raising =
        "create or replace procedure tora_dbg_smoke_exc(p_mode in number) is\n"   // 1
        "  l_num number := 1;\n"                                                  // 2
        "  l_text clob := rpad('x', 100, 'x'); l_long clob := rpad('y', 300, 'y');\n" // 3
        "begin\n"                                                                 // 4
        "  begin\n"                                                               // 5
        "    l_num := l_num / 0;\n"                                               // 6
        "  exception\n"                                                           // 7
        "    when zero_divide then\n"                                             // 8
        "      l_num := -1;\n"                                                    // 9
        "  end;\n"                                                                // 10
        "  if p_mode = 1 then l_num := to_number('abc'); end if;\n"               // 11
        "end;";
    // 10,000 NO_DATA_FOUNDs, each handled: the cost of exception events
    const QString notFound =
        "create or replace procedure tora_dbg_smoke_ndf is\n"
        "  l_n number;\n"
        "begin\n"
        "  for i in 1 .. 10000 loop\n"
        "    begin\n"
        "      select 1 into l_n from dual where 1 = 0;\n"
        "    exception\n"
        "      when no_data_found then null;\n"
        "    end;\n"
        "  end loop;\n"
        "end;";
    QStringList made;
    for (const QString &sql : {specification, body, procedure, function, raising, notFound,
                               QString("alter procedure tora_dbg_smoke_ndf compile debug"),
                               QString("alter procedure tora_dbg_smoke_exc compile debug"),
                               QString("alter package tora_dbg_smoke_pkg compile debug"),
                               QString("alter procedure tora_dbg_smoke compile debug"),
                               QString("alter function tora_dbg_smoke_fn compile debug")})
    {
        const QString said = otherSession(sql);
        if (said.startsWith("error: "))
            made.append(said);
    }
    const QString status = otherSession("select count(*) from user_objects where object_name in ('TORA_DBG_SMOKE', 'TORA_DBG_SMOKE_PKG', 'TORA_DBG_SMOKE_FN', 'TORA_DBG_SMOKE_EXC', 'TORA_DBG_SMOKE_NDF') and status = 'VALID'");
    auto dropAll = [&] {
        otherSession("drop procedure tora_dbg_smoke");
        otherSession("drop package tora_dbg_smoke_pkg");
        otherSession("drop function tora_dbg_smoke_fn");
        otherSession("drop procedure tora_dbg_smoke_exc");
        otherSession("drop procedure tora_dbg_smoke_ndf");
        otherSession("drop table tora_dbg_smoke_lock purge");
        otherSession("drop package tora_dbg_smoke_init");
        otherSession("drop procedure tora_dbg_smoke_ins");
        otherSession("drop table tora_dbg_smoke_rows purge");
    };
    if (!made.isEmpty() || status != "6")
    {
        step(name + ": scratch units made and compiled for debugging", false, made.isEmpty() ? QString("valid units: %1 of 6").arg(status) : made.join(" | "));
        dropAll();
        return;
    }

    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const toDebugUnit unit = call.unit;
    const toDebugUnit package{owner, "TORA_DBG_SMOKE_PKG", "PACKAGE BODY"};

    auto *session = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
    session->setStopLimit(30000);
    // What came back, read by the steps
    QList<toDebugStop> stops;
    QList<toDebugOutcome> outcomes;
    QStringList output;
    QStringList failures;
    QList<toDebugFrame> frames;
    QList<toDebugValue> values;
    QList<toDebugValue> elements;
    QList<int> set;
    toDebugValue evaluated;
    bool haveFrames = false, haveValues = false, haveElements = false, haveEvaluated = false, changed = false;
    QObject::connect(session, &toDebugSession::stopped, session, [&](const toDebugStop &stop) { stops.append(stop); });
    QObject::connect(session, &toDebugSession::finished, session, [&](const toDebugOutcome &outcome) { outcomes.append(outcome); });
    QObject::connect(session, &toDebugSession::output, session, [&](const QStringList &lines) { output += lines; });
    QObject::connect(session, &toDebugSession::requestFailed, session, [&](const QString &request, const QString &why) { failures.append(request + ": " + why); });
    QObject::connect(session, &toDebugSession::breakpointFailed, session, [&](int id, const QString &why) { failures.append(QString("breakpoint %1: %2").arg(id).arg(why)); });
    QObject::connect(session, &toDebugSession::breakpointSet, session, [&](int id, int) { set.append(id); });
    QObject::connect(session, &toDebugSession::stack, session, [&](const QList<toDebugFrame> &list) { frames = list; haveFrames = true; });
    QObject::connect(session, &toDebugSession::variables, session, [&](int, const QList<toDebugValue> &list) { values = list; haveValues = true; });
    QObject::connect(session, &toDebugSession::children, session, [&](qint64, const QList<toDebugValue> &list) { elements = list; haveElements = true; });
    QObject::connect(session, &toDebugSession::evaluated, session, [&](int, const QString &, const toDebugValue &value) { evaluated = value; haveEvaluated = true; });
    QObject::connect(session, &toDebugSession::valueSet, session, [&](qint64, const toDebugValue &) { changed = true; });
    auto halted = [&](int count) { return waitUntil([&] { return stops.size() >= count || !outcomes.isEmpty(); }, 60) && stops.size() >= count; };
    auto valueOf = [](const QList<toDebugValue> &list, const QString &named) -> const toDebugValue * {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return &value;
        return nullptr;
    };
    auto shownAs = [&](const QList<toDebugValue> &list, const QString &named) {
        const toDebugValue *value = valueOf(list, named);
        return !value ? QString("(missing)") : value->isNull ? QString("(null)") : value->text;
    };
    auto listed = [](const QList<toDebugValue> &list) {
        QStringList all;
        for (const toDebugValue &value : list)
            all.append(value.name + "=" + (value.isNull ? QString("(null)") : value.text));
        return all.join(", ");
    };

    // A breakpoint in the procedure, after the loop
    const int breakpoint = session->setBreakpoint(unit, 11);
    QString why;
    session->start(call, &why);
    const bool atBreakpoint = halted(1) && stops.first().reason == toDebugStop::Breakpoint && stops.first().line == 11
                              && stops.first().unit.name == "TORA_DBG_SMOKE" && stops.first().breakpoint == breakpoint;
    const QStringList outputAtHalt = output;
    step(name + ": the run halts at a breakpoint in a stored procedure",
         atBreakpoint && set.contains(breakpoint),
         !why.isEmpty() ? why
         : stops.isEmpty() ? QString("no halt; %1").arg(outcomes.isEmpty() ? failures.join(" | ") : outcomes.first().error + " " + outcomes.first().hint)
         : QString("halted at %1:%2, reason %3, breakpoint %4; %5").arg(stops.first().unit.text()).arg(stops.first().line).arg(int(stops.first().reason)).arg(stops.first().breakpoint).arg(failures.join(" | ")));
    step(name + ": what the run wrote with DBMS_OUTPUT before the halt is shown at the halt",
         atBreakpoint && outputAtHalt == QStringList{"loop over"},
         "output at the halt: " + outputAtHalt.join(" / "));
    if (!atBreakpoint)
    {
        session->stop();
        waitUntil([&] { return !outcomes.isEmpty(); }, 35);
        delete session;
        dropAll();
        return;
    }

    session->requestStack();
    waitUntil([&] { return haveFrames || !failures.isEmpty(); }, 30);
    step(name + ": the stack names the procedure over the anonymous call",
         frames.size() == 2 && frames.at(0).unit.name == "TORA_DBG_SMOKE" && frames.at(0).line == 11 && frames.at(1).unit.name.isEmpty() && frames.at(1).line == 4,
         QString("%1 frame(s): %2:%3, %4:%5 %6").arg(frames.size()).arg(frames.value(0).unit.text()).arg(frames.value(0).line).arg(frames.value(1).unit.text()).arg(frames.value(1).line).arg(failures.join(" | ")));

    session->requestVariables(0);
    waitUntil([&] { return haveValues || !failures.isEmpty(); }, 30);
    const toDebugValue *list = valueOf(values, "L_LIST");
    step(name + ": the values at the breakpoint",
         shownAs(values, "L_COUNT") == "3" && shownAs(values, "L_NAME") == "start" && shownAs(values, "P_IN") == "2" && valueOf(values, "P_OUT") && valueOf(values, "P_OUT")->isNull
             && list && list->hasChildren && shownAs(values, "L_NUMS") == "2 element(s)",
         listed(values) + " " + failures.join(" | "));
    if (list && list->hasChildren)
    {
        session->requestChildren(list->id);
        waitUntil([&] { return haveElements || !failures.isEmpty(); }, 30);
        step(name + ": the elements of an index-by table",
             listed(elements) == "(1)=2, (2)=4, (3)=6",
             listed(elements) + " " + failures.join(" | "));
    }

    // Into the package and out again
    session->stepOver();
    const bool over = halted(2) && stops.at(1).line == 12;
    // The package's first call sets up its variables first: a line of its
    // specification, then the routine's first line
    bool into = false;
    for (int tries = 0; over && !into && tries < 4; ++tries)
    {
        const int before = int(stops.size());
        session->stepInto();
        if (!halted(before + 1))
            break;
        into = stops.last().unit.name == "TORA_DBG_SMOKE_PKG" && stops.last().unit.type == "PACKAGE BODY" && stops.last().line == 4;
    }
    haveValues = false;
    values.clear();
    if (into)
    {
        session->requestVariables(0);
        waitUntil([&] { return haveValues || !failures.isEmpty(); }, 30);
    }
    step(name + ": step over, step into a package, its parameter and its variable",
         into && shownAs(values, "P_BY") == "3" && shownAs(values, "TORA_DBG_SMOKE_PKG.G_TOTAL") == "0",
         QString("halts: %1; values: %2 %3").arg([&] {
             QStringList at;
             for (const toDebugStop &stop : stops)
                 at.append(QString("%1:%2").arg(stop.unit.name).arg(stop.line));
             return at.join(", ");
         }(), listed(values), failures.join(" | ")));

    const int beforeOut = int(stops.size());
    session->stepOut();
    const bool out = into && halted(beforeOut + 1) && stops.last().unit.name == "TORA_DBG_SMOKE" && stops.last().line == 13;
    if (out)
    {
        session->evaluate(0, "l_name");
        waitUntil([&] { return haveEvaluated || !failures.isEmpty(); }, 30);
    }
    const bool evaluatedRight = haveEvaluated && evaluated.text == "loop done" && evaluated.changeable;
    if (evaluatedRight)
    {
        session->setValue(evaluated.id, "changed");
        waitUntil([&] { return changed || !failures.isEmpty(); }, 30);
    }
    step(name + ": step out, a value read by name and changed",
         out && evaluatedRight && changed,
         QString("back at %1:%2; l_name = %3; changed: %4 %5").arg(stops.last().unit.name).arg(stops.last().line).arg(evaluated.text).arg(changed ? "yes" : "no").arg(failures.join(" | ")));
    if (out)
    {
        haveEvaluated = false;
        evaluated = toDebugValue();
        session->evaluate(0, "tora_dbg_smoke_pkg.g_total");
        waitUntil([&] { return haveEvaluated || !failures.isEmpty(); }, 30);
    }
    step(name + ": a package's variable read by its name where the package is not the one halted in",
         out && haveEvaluated && evaluated.text == "3",
         QString("tora_dbg_smoke_pkg.g_total = %1 %2").arg(haveEvaluated ? (evaluated.isNull ? QString("(null)") : evaluated.text) : QString("(no answer)"), failures.join(" | ")));

    session->resume();
    waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    step(name + ": the run completes with its output and the changed value",
         outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && output.contains("count 3 changed") && output.count("loop over") == 1,
         outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2; output: %3").arg(int(outcomes.first().kind)).arg(outcomes.first().error, output.join(" / ")));

    // Stop while halted, then a run in the same session
    stops.clear();
    outcomes.clear();
    failures.clear();
    session->start(call);
    const bool second = halted(1);
    QElapsedTimer stopping;
    stopping.start();
    if (second)
        session->stop();
    waitUntil([&] { return !outcomes.isEmpty(); }, 35);
    step(name + ": Stop while halted ends the run as stopped",
         second && outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Stopped && session->state() == toDebugSession::Idle,
         QString("halted: %1; outcome %2 after %3 ms; state %4").arg(second ? "yes" : "no").arg(outcomes.isEmpty() ? -1 : int(outcomes.first().kind)).arg(stopping.elapsed()).arg(int(session->state())));

    stops.clear();
    outcomes.clear();
    output.clear();
    session->clearBreakpoint(breakpoint);
    session->start(call);
    waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    step(name + ": a run after a stop, without breakpoints, completes",
         stops.isEmpty() && outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && output.contains("count 3 loop done"),
         outcomes.isEmpty() ? QString("no end") : QString("%1 halt(s), outcome %2 %3; output: %4").arg(stops.size()).arg(int(outcomes.first().kind)).arg(outcomes.first().error, output.join(" / ")));

    // A function called by the block made from its parameters: a BOOLEAN and
    // a DATE given, a DATE given back, an OUT value, the function's value,
    // and a parameter with a default left to it
    QList<toDebugRoutine> routines;
    QString readProblem;
    try
    {
        toConnectionSubLoan other(*m_connection);
        routines = toDebugRoutines(other, owner, QString(), "TORA_DBG_SMOKE_FN");
    }
    catch (const QString &problem)
    {
        readProblem = problem;
    }
    toDebugCall callFunction;
    callFunction.unit = {owner, "TORA_DBG_SMOKE_FN", "FUNCTION"};
    if (routines.size() == 1)
        callFunction.text = toDebugCallBlock(routines.first(), {"P_SKIP"});
    callFunction.values.insert(toDebugInBind(1), "true");
    callFunction.values.insert(toDebugInBind(2), "2026-12-07 10:00:00");
    outcomes.clear();
    failures.clear();
    if (!callFunction.text.isEmpty())
    {
        session->start(callFunction);
        waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    }
    QMap<QString, QString> results;
    if (!outcomes.isEmpty())
        for (const toDebugResult &result : outcomes.first().results)
            results.insert(result.name, result.isNull ? QString("(null)") : result.text);
    QStringList shownResults;
    for (auto at = results.cbegin(); at != results.cend(); ++at)
        shownResults.append(at.key() + "=" + at.value());
    step(name + ": a function called with its parameters, the values it gives back read",
         outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && results.value(toDebugOutBind(2)) == "2026-12-08 10:00:00"
             && results.value(toDebugOutBind(3)) == "yes" && results.value(toDebugResultBind()) == "10",
         QString("%1 overload(s) %2; %3; outcome %4 %5; %6")
             .arg(routines.size())
             .arg(readProblem, shownResults.join(", "))
             .arg(outcomes.isEmpty() ? -1 : int(outcomes.first().kind))
             .arg(outcomes.isEmpty() ? QString() : outcomes.first().error, callFunction.text.isEmpty() ? QString("no block") : failures.join(" | ")));

    // Stop while the debugged code waits for a row another session has
    // locked: no line of PL/SQL comes, so only the break ends it
    {
        otherSession("create table tora_dbg_smoke_lock (id number primary key)");
        QString held;
        bool waited = false, stoppedInTime = false;
        qint64 stopTook = -1;
        toDebugSession::State waiting = toDebugSession::Idle;
        int busyFor = 0;
        try
        {
            toConnectionSubLoan holder(*m_connection);
            {
                toQuery insert(holder, "insert into tora_dbg_smoke_lock values (1)", toQueryParams());
                insert.eof();
                toQuery commit(holder, "commit", toQueryParams());
                commit.eof();
                toQuery lock(holder, "update tora_dbg_smoke_lock set id = id where id = 1", toQueryParams());
                lock.eof();
            }
            toDebugCall blocked;
            blocked.text = "begin\n  update tora_dbg_smoke_lock set id = id where id = 1;\nend;";
            outcomes.clear();
            failures.clear();
            session->start(blocked);
            // Still running after three seconds: it waits for the lock
            waitUntil([&] { return !outcomes.isEmpty(); }, 3);
            waiting = session->state();
            busyFor = session->busySeconds();
            waited = outcomes.isEmpty() && waiting == toDebugSession::Running;
            QElapsedTimer stopping;
            stopping.start();
            session->stop();
            stoppedInTime = waitUntil([&] { return !outcomes.isEmpty(); }, 35);
            stopTook = stopping.elapsed();
            holder->rollback();
        }
        catch (const QString &problem)
        {
            held = problem;
        }
        // The session goes on: a run after it completes
        const bool stoppedRight = outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Stopped;
        const QString stoppedText = outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2").arg(int(outcomes.first().kind)).arg(outcomes.first().error);
        outcomes.clear();
        output.clear();
        session->start(call);
        waitUntil([&] { return !outcomes.isEmpty(); }, 60);
        const bool after = outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed;
        step(name + ": Stop while the code waits for a row lock in SQL ends the run as stopped, and the next run completes",
             held.isEmpty() && waited && stoppedInTime && stoppedRight && after,
             QString("%1waiting: %2 (state %3, busy %4 s); stop took %5 ms, %6; next run %7")
                 .arg(held.isEmpty() ? QString() : "lock: " + held + "; ")
                 .arg(waited ? "yes" : "no").arg(int(waiting)).arg(busyFor).arg(stopTook).arg(stoppedText)
                 .arg(outcomes.isEmpty() ? QString("no end") : QString::number(int(outcomes.first().kind))));
        otherSession("drop table tora_dbg_smoke_lock purge");
    }

    delete session;

    // This program's sessions before the next debug session, to see that
    // closing it closes the two it opened (v$session may not be readable)
    const QString mine = QString("select count(*) from v$session where username = user and process like '%1%%'").arg(QCoreApplication::applicationPid());
    const QString sessionsBefore = otherSession(mine);
    // A new debug session whose only breakpoint is in a package body: its
    // first run halts there (the package not yet used in the target session)
    {
        auto *fresh = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        fresh->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QStringList problems;
        QObject::connect(fresh, &toDebugSession::stopped, fresh, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(fresh, &toDebugSession::finished, fresh, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        QObject::connect(fresh, &toDebugSession::breakpointFailed, fresh, [&](int, const QString &why) { problems.append(why); });
        fresh->setBreakpoint(package, 4);
        fresh->start(call);
        waitUntil([&] { return !halts.isEmpty() || !ends.isEmpty(); }, 60);
        const bool there = !halts.isEmpty() && halts.first().unit.name == "TORA_DBG_SMOKE_PKG" && halts.first().line == 4;
        step(name + ": a breakpoint in a package body halts the first run of a new session",
             there,
             halts.isEmpty() ? QString("no halt; %1 %2").arg(ends.isEmpty() ? QString("no end") : QString("outcome %1").arg(int(ends.first().kind)), problems.join(" | "))
                             : QString("halted at %1 %2:%3 %4").arg(halts.first().unit.type, halts.first().unit.name).arg(halts.first().line).arg(problems.join(" | ")));
        // From that line (it calls TWICE in an expression, lines 6-9): Step
        // Over halts at the next line of the same routine, not in TWICE
        auto nextHalt = [&](int count) { return waitUntil([&] { return halts.size() > count || !ends.isEmpty(); }, 30) && halts.size() > count; };
        auto sameFrame = [&](int a, int b) { return halts.at(a).unit.name == halts.at(b).unit.name && halts.at(a).frames == halts.at(b).frames; };
        bool over = false, inside = false, back = false;
        if (there)
        {
            fresh->stepOver();
            over = nextHalt(1) && sameFrame(1, 0) && halts.at(1).line == 5;
        }
        // Then a second run: Step Into enters TWICE and Step Out comes back
        if (over)
        {
            while (ends.isEmpty())
            {
                const int count = halts.size();
                fresh->resume();
                if (!nextHalt(count) && ends.isEmpty())
                    break;
            }
            const int first = halts.size();
            ends.clear();
            fresh->start(call);
            if (nextHalt(first) && halts.at(first).line == 4)
            {
                fresh->stepInto();
                inside = nextHalt(first + 1) && halts.at(first + 1).unit.name == "TORA_DBG_SMOKE_PKG" && (halts.at(first + 1).line == 7 || halts.at(first + 1).line == 8)
                         && halts.at(first + 1).frames > halts.at(first).frames;
                if (inside)
                {
                    fresh->stepOut();
                    back = nextHalt(first + 2) && sameFrame(first + 2, first) && (halts.at(first + 2).line == 4 || halts.at(first + 2).line == 5);
                }
            }
        }
        QStringList at;
        for (const toDebugStop &stop : std::as_const(halts))
            at.append(QString("%1:%2 (%3)").arg(stop.unit.name).arg(stop.line).arg(stop.frames));
        const QString seen = QString("halts: %1; %2").arg(at.join(", "), ends.isEmpty() ? QString() : QString("ended, outcome %1").arg(int(ends.first().kind)));
        step(name + ": Step Over a line calling a function halts at the next line of the same routine", over, seen);
        step(name + ": Step Into a function called in an expression halts in it, and Step Out returns", inside && back, seen);
        if (ends.isEmpty())
        {
            fresh->stop();
            waitUntil([&] { return !ends.isEmpty(); }, 35);
        }
        delete fresh;
        const bool readable = sessionsBefore.toInt() > 0;
        QString sessionsAfter;
        waitUntil([&] { sessionsAfter = otherSession(mine); return !readable || sessionsAfter.toInt() <= sessionsBefore.toInt(); }, 10);
        step(name + ": closing a debug session closes the database sessions it opened",
             !readable || sessionsAfter.toInt() <= sessionsBefore.toInt(),
             readable ? QString("this program's sessions: %1 before, %2 after").arg(sessionsBefore, sessionsAfter) : QString("v$session not readable: not checked"));
    }

    // An exception halts on the line that raises it, handled or not, with
    // its error; the unhandled one then ends the run with the ORA- lines
    // only. A CLOB shows its text and length
    {
        auto *probe = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        probe->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QList<toDebugValue> seenValues;
        bool readValues = false;
        QObject::connect(probe, &toDebugSession::stopped, probe, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(probe, &toDebugSession::finished, probe, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        QObject::connect(probe, &toDebugSession::variables, probe, [&](int, const QList<toDebugValue> &list) { seenValues = list; readValues = true; });
        toDebugCall raise;
        raise.text = "begin\n  tora_dbg_smoke_exc(1);\nend;";
        raise.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        probe->start(raise);
        QString clob;
        for (int i = 0; i < 6 && ends.isEmpty(); ++i)
        {
            const int count = halts.size();
            waitUntil([&] { return halts.size() > count || !ends.isEmpty(); }, 30);
            if (!ends.isEmpty() || halts.size() <= count)
                break;
            if (halts.size() == 1)
            {
                probe->requestVariables(0);
                waitUntil([&] { return readValues; }, 30);
                clob = shownAs(seenValues, "L_TEXT");
            }
            probe->resume();
        }
        QStringList seen;
        for (const toDebugStop &stop : std::as_const(halts))
            seen.append(QString("%1:%2 %3 %4").arg(stop.unit.name).arg(stop.line).arg(int(stop.reason)).arg(stop.exception));
        const QString ended = ends.isEmpty() ? QString("no end") : QString("outcome %1 at %2: %3").arg(int(ends.first().kind)).arg(ends.first().line).arg(QString(ends.first().error).replace('\n', " / "));
        const bool both = halts.size() == 2
                          && halts.at(0).reason == toDebugStop::Exception && halts.at(0).line == 6 && halts.at(0).exception.startsWith("ORA-01476")
                          && halts.at(1).reason == toDebugStop::Exception && halts.at(1).line == 11 && halts.at(1).exception.startsWith("ORA-06502");
        step(name + ": an exception halts on the line that raises it, handled or not, naming the error",
             both, seen.join(" | ") + "; " + ended);
        const bool clean = ends.size() == 1 && ends.first().kind == toDebugOutcome::Failed && ends.first().line == 11
                           && ends.first().error.startsWith("ORA-06502") && !ends.first().error.contains("SQL position") && !ends.first().error.contains("last SQL statement")
                           && !ends.first().error.contains("ORA-06512: at line ");  // TOra's own block is not shown
        step(name + ": the unhandled one ends the run with its ORA- lines and the line, without the driver's", clean, ended);
        step(name + ": a CLOB shows its text and its length", clob == QString(100, 'x') + " (100 characters)" || clob.endsWith("... (100 characters)"), clob.isEmpty() ? QString("not read") : clob);
        if (ends.isEmpty()) { probe->stop(); waitUntil([&] { return !ends.isEmpty(); }, 35); }
        delete probe;
    }

    // The controls of exception halts: a run of a unit with the given
    // settings, resumed at each halt; what it halted at, its end, what a
    // handler took, and how long it took
    struct ExceptionRun
    {
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QStringList handled;
        qint64 ms = 0;
        QString text() const
        {
            QStringList seen;
            for (const toDebugStop &stop : halts)
                seen.append(QString("%1:%2 %3 bp%4").arg(stop.unit.name).arg(stop.line).arg(stop.exception.section(':', 0, 0)).arg(stop.breakpoint));
            return QString("halts [%1]; handled [%2]; %3; %4 ms").arg(seen.join(" | "), handled.join(" | "),
                   ends.isEmpty() ? QString("no end") : QString("outcome %1").arg(int(ends.first().kind))).arg(ms);
        }
    };
    auto exceptionRun = [&](const QString &text, const QString &routine, bool breakOn, const QList<int> &ignored, int onError) {
        ExceptionRun result;
        auto *probe = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        probe->setStopLimit(60000);
        QObject::connect(probe, &toDebugSession::stopped, probe, [&](const toDebugStop &stop) { result.halts.append(stop); });
        QObject::connect(probe, &toDebugSession::finished, probe, [&](const toDebugOutcome &outcome) { result.ends.append(outcome); });
        QObject::connect(probe, &toDebugSession::handled, probe, [&](const QString &error, const toDebugUnit &, int line) {
            result.handled.append(QString("%1 at %2").arg(error).arg(line));
        });
        if (onError)
            probe->setErrorBreakpoint(onError);
        toDebugCall run;
        run.text = text;
        run.unit = {owner, routine, "PROCEDURE"};
        run.breakOnExceptions = breakOn;
        run.ignoredErrors = ignored;
        QElapsedTimer took;
        took.start();
        probe->start(run);
        for (int i = 0; i < 8 && result.ends.isEmpty(); ++i)
        {
            const int count = result.halts.size();
            // each exception passed by costs a round trip to the server: 10,000 of them
            // took two minutes and more from a machine a dozen milliseconds away
            waitUntil([&] { return result.halts.size() > count || !result.ends.isEmpty(); }, 360);
            if (!result.ends.isEmpty() || result.halts.size() <= count)
                break;
            probe->resume();
        }
        result.ms = took.elapsed();
        if (result.ends.isEmpty())
        {
            probe->stop();
            waitUntil([&] { return !result.ends.isEmpty(); }, 35);
        }
        delete probe;
        return result;
    };
    {
        const QString handledCall = "begin\n  tora_dbg_smoke_exc(0);\nend;";
        const QString failingCall = "begin\n  tora_dbg_smoke_exc(1);\nend;";
        // After the halt at the raise (line 6), Resume: the handler (lines 7-9) is said
        const ExceptionRun handled = exceptionRun(handledCall, "TORA_DBG_SMOKE_EXC", true, {}, 0);
        step(name + ": after a halt for an exception, the line of the handler that takes it is said",
             handled.halts.size() == 1 && handled.halts.first().line == 6 && handled.handled.size() == 1 && handled.handled.first().startsWith("ORA-01476 at ")
                 && !handled.ends.isEmpty() && handled.ends.first().kind == toDebugOutcome::Completed,
             handled.text());
        // ORA-01476 on the ignore list: only the unhandled ORA-06502 halts
        const ExceptionRun ignoring = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", true, {1476}, 0);
        step(name + ": an error on the ignore list goes on without a halt, others still halt",
             ignoring.halts.size() == 1 && ignoring.halts.first().line == 11 && ignoring.halts.first().exception.startsWith("ORA-06502"),
             ignoring.text());
        // Break on exceptions off: no halt, the run ends with the error
        const ExceptionRun off = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", false, {}, 0);
        step(name + ": with Break on exceptions off nothing halts, and the run ends with the error",
             off.halts.isEmpty() && !off.ends.isEmpty() && off.ends.first().kind == toDebugOutcome::Failed,
             off.text());
        // Off, but a breakpoint on ORA-01476: halts there only, as that breakpoint
        const ExceptionRun onError = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", false, {}, 1476);
        step(name + ": a breakpoint on ORA-01476 halts where it is raised, and only there, with Break on exceptions off",
             onError.halts.size() == 1 && onError.halts.first().line == 6 && onError.halts.first().breakpoint > 0
                 && !onError.ends.isEmpty() && onError.ends.first().kind == toDebugOutcome::Failed,
             onError.text());
        // The cost: 10,000 NO_DATA_FOUNDs with exception events off, and on with ORA-01403 ignored
        const QString loop = "begin\n  tora_dbg_smoke_ndf;\nend;";
        const ExceptionRun quiet = exceptionRun(loop, "TORA_DBG_SMOKE_NDF", false, {}, 0);
        const ExceptionRun passed = exceptionRun(loop, "TORA_DBG_SMOKE_NDF", true, {1403}, 0);
        step(name + ": 10,000 NO_DATA_FOUNDs on the ignore list go on without a halt (timing in the detail)",
             quiet.halts.isEmpty() && passed.halts.isEmpty() && !passed.ends.isEmpty() && passed.ends.first().kind == toDebugOutcome::Completed,
             QString("exception events off: %1 ms; on with ORA-01403 ignored: %2 ms (%3)").arg(quiet.ms).arg(passed.ms).arg(passed.text()));
    }

    // A session halted with no debugger answering (TOra gone) ends its run
    // by itself after the timeout instead of waiting on its pipe for good
    {
        toDebugEngineDbmsDebug::setTargetTimeoutForTests(5);
        auto *lone = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        lone->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QObject::connect(lone, &toDebugSession::stopped, lone, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(lone, &toDebugSession::finished, lone, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        lone->setBreakpoint(package, 4);
        lone->start(call);
        const bool halted = waitUntil([&] { return !halts.isEmpty() || !ends.isEmpty(); }, 60) && !halts.isEmpty();
        // Nothing is sent to it from here on
        QElapsedTimer waited;
        waited.start();
        const bool ended = halted && waitUntil([&] { return !ends.isEmpty(); }, 45);
        step(name + ": a halted session with no debugger answering ends its run by itself after the timeout, without running the rest",
             ended && ends.first().kind != toDebugOutcome::Completed,
             QString("%1; %2").arg(halted ? QString("halted") : QString("no halt"),
                                   ended ? QString("ended after %1 s, outcome %2 %3").arg(waited.elapsed() / 1000).arg(int(ends.first().kind)).arg(toDebugLog::cut(ends.first().error))
                                         : QString("still waiting after %1 s").arg(waited.elapsed() / 1000)));
        if (ends.isEmpty())
        {
            lone->stop();
            waitUntil([&] { return !ends.isEmpty(); }, 35);
        }
        delete lone;
        toDebugEngineDbmsDebug::setTargetTimeoutForTests(3600);
    }

    // Preferences, PL/SQL Debugger: Break on exceptions and the errors that never halt
    {
        m_doing = "Preferences, PL/SQL Debugger";
        QWidget holder;
        QWidget *page = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Debugger")
                page = tool->configurationTab(&holder);
        auto *box = page ? page->findChild<QCheckBox*>("debuggerBreakOnExceptions") : nullptr;
        auto *notFound = page ? page->findChild<QPushButton*>("debuggerIgnoreNoDataFound") : nullptr;
        auto *list = page ? page->findChild<QListWidget*>("debuggerIgnoredErrors") : nullptr;
        const bool byDefault = box && box->isChecked() && list && list->count() == 0;
        if (notFound)
            notFound->click();
        const bool added = list && list->count() == 1 && list->item(0)->text() == "ORA-01403";
        if (auto *tab = dynamic_cast<toSettingTab*>(page))
            tab->saveSetting();
        const bool saved = toDebugger::breakOnExceptions() && toDebugger::ignoredErrors() == QList<int>{1403};
        QSettings().remove("Debugger/IgnoredErrors");
        step("Preferences, PL/SQL Debugger: Break on exceptions on by default, nothing ignored, NO_DATA_FOUND added with one click and saved",
             byDefault && added && saved,
             QString("page %1; default %2; added %3; saved %4").arg(page ? "yes" : "no").arg(byDefault).arg(added).arg(saved));
    }

    // The PL/SQL Editor's object list follows to the schema of code opened
    // from elsewhere (Toad): SYS.DBMS_OUTPUT, whose specification anyone reads
    {
        m_doing = "PL/SQL Editor: the schema of the code opened";
        toPLSQL *editor = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
                editor = qobject_cast<toPLSQL*>(tool->createWindow());
        auto *combo = editor ? editor->findChild<toResultSchema*>("PLSQLEditorSchemaCombo") : nullptr;
        QString before, after;
        if (editor && combo)
        {
            waitUntil([&] { return combo->count() > 0; }, 20);
            before = combo->currentText();
            editor->openObject("SYS", "DBMS_OUTPUT", "PACKAGE", false);
            QApplication::processEvents();
            after = combo->currentText();
        }
        step("PL/SQL Editor: the object list switches to the schema of the code opened",
             combo && before != "SYS" && after == "SYS" && combo->selected() == "SYS",
             combo ? QString("schema before %1, after %2 (selected %3)").arg(before, after, combo->selected()) : QString("no PL/SQL Editor or schema list"));
        // Save to a file that is not a .pls writes the tab in front (it
        // wrote nothing, and said nothing)
        if (editor)
        {
            toPLSQLWidget *front = nullptr;
            waitUntil([&] { front = editor->currentEditor(); return front && front->editor() && !front->editor()->text().isEmpty(); }, 20);
            QTemporaryDir folder;
            const QString file = folder.path() + "/dbms_output.sql";
            bool saved = false;
            QString written;
            if (front && front->editor())
            {
                front->editor()->setFilename(file);
                saved = static_cast<toScintilla*>(front->editor())->editSave(false);   // public there
                QFile look(file);
                if (look.open(QIODevice::ReadOnly))
                    written = QString::fromUtf8(look.readAll());
            }
            step("PL/SQL Editor: Save to a .sql file writes the code of the tab in front",
                 saved && written.contains("dbms_output", Qt::CaseInsensitive),
                 QString("saved %1, %2 characters in the file").arg(saved).arg(written.size()));
        }
        // Tabs and what is typed in them: a sheet with a file is not taken
        // for another object, a draft is not read over, a body that is not
        // there gets no tab, and a changed tab is closed only when asked.
        if (editor)
        {
            m_doing = "PL/SQL Editor: tabs and drafts";
            const QString me = m_connection->user().toUpper();
            const auto ddl = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery query(lent, sql, toQueryParams());
                    query.eof();
                }
                catch (const QString &error)
                {
                    return error.simplified().left(100);
                }
                return QString();
            };
            const auto dropBoth = [&]()
            {
                ddl("begin execute immediate 'drop procedure TORA_PLS_P'; exception when others then null; end;");
                ddl("begin execute immediate 'drop package TORA_PLS_K'; exception when others then null; end;");
            };
            dropBoth();
            const QString made = ddl("create procedure TORA_PLS_P as\nbegin\n  null;\nend;")
                                 + ddl("create package TORA_PLS_K as\n  n number;\nend;");
            QTabWidget *tabs = nullptr;
            for (QTabWidget *each : editor->findChildren<QTabWidget*>())
                if (qobject_cast<toPLSQLWidget*>(each->widget(0)))
                    tabs = each;
            QTemporaryDir folder;
            const auto fileOf = [&](const QString &name)
            {
                QFile file(folder.filePath(name));
                return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString("(no file)");
            };
            const auto tabOf = [&](const QString &part)
            {
                for (int i = 0; tabs && i < tabs->count(); ++i)
                    if (tabs->tabText(i).contains(part))
                        return qobject_cast<toPLSQLWidget*>(tabs->widget(i));
                return static_cast<toPLSQLWidget*>(nullptr);
            };
            QStringList answers, pressed;
            QString lastAsked;
            QTimer presser;
            connect(&presser, &QTimer::timeout, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && !answers.isEmpty())
                        for (QAbstractButton *button : box->buttons())
                            if (button->text().remove('&') == answers.first())
                            {
                                pressed << answers.takeFirst();
                                lastAsked = box->text();
                                button->click();
                                return;
                            }
            });
            m_answersOwn = true;
            presser.start(120);
            if (!made.isEmpty() || !tabs)
                step("PL/SQL Editor: the objects of the tab steps", false, made + (tabs ? "" : " no tabs found"));
            else
            {
                // a new sheet saved to a file, one line
                QMetaObject::invokeMethod(editor, "newSheet");
                wait(200);
                QPointer<toPLSQLWidget> notes = editor->currentEditor();
                notes->editor()->setText("select 1 from dual");
                notes->editor()->setFilename(folder.filePath("notes.sql"));
                const bool notesSaved = static_cast<toScintilla*>(notes->editor())->editSave(false);
                const int before = tabs->count();
                editor->openObject(me, "TORA_PLS_P", "PROCEDURE", false);
                wait(300);
                QPointer<toPLSQLWidget> proc = tabOf("TORA_PLS_P");
                const bool own = proc && proc != notes && tabs->count() == before + 1 && proc->editor()->filename().isEmpty()
                                 && proc->editor()->text().contains("TORA_PLS_P", Qt::CaseInsensitive);
                // changed there, and Save: the notes are not what is written
                bool notesKept = false;
                if (proc)
                {
                    qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("proc.sql").toUtf8());
                    static_cast<toScintilla*>(proc->editor())->editSave(false);
                    qunsetenv("TORA_TEST_SAVE_FILE_AS");
                    notesKept = fileOf("notes.sql") == "select 1 from dual" && notes->editor()->text() == "select 1 from dual"
                                && fileOf("proc.sql").contains("TORA_PLS_P", Qt::CaseInsensitive);
                }
                step("PL/SQL Editor: code opened from the list gets a tab of its own beside a sheet that was saved to a file, and that file stays",
                     notesSaved && own && notesKept,
                     QString("the sheet saved %1; tabs %2 then %3; a tab of its own %4; notes.sql holds [%5]")
                     .arg(notesSaved).arg(before).arg(tabs->count()).arg(own).arg(fileOf("notes.sql").left(40)));

                // one line typed over the procedure, and the procedure opened again
                bool draftKept = false;
                if (proc)
                {
                    proc->editor()->setText("a draft of one line");
                    proc->editor()->setModified(true);
                    editor->openObject(me, "TORA_PLS_P", "PROCEDURE", false);
                    wait(300);
                    draftKept = proc->editor()->text() == "a draft of one line" && proc->editor()->isModified() && editor->currentEditor() == proc;
                }
                step("PL/SQL Editor: opening code whose tab holds a draft shows the draft, and reads nothing over it", draftKept,
                     proc ? QString("the tab holds [%1], changed: %2").arg(proc->editor()->text().left(40)).arg(proc->editor()->isModified()) : QString("no tab"));

                // a package without a body
                const int beforePackage = tabs->count();
                editor->openObject(me, "TORA_PLS_K", "PACKAGE", true);
                wait(300);
                QPointer<toPLSQLWidget> spec = tabOf("TORA_PLS_K");
                bool bogus = false;
                for (int i = 0; i < tabs->count(); ++i)
                    if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)))
                        bogus = bogus || each->editor()->text().simplified() == "CREATE OR REPLACE /";
                bool specSaved = false;
                if (spec)
                {
                    tabs->setCurrentWidget(spec);
                    qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("k.pls").toUtf8());
                    specSaved = static_cast<toScintilla*>(spec->editor())->editSave(true);
                    qunsetenv("TORA_TEST_SAVE_FILE_AS");
                }
                step("PL/SQL Editor: a package without a body gets one tab, and its .pls file holds the specification alone",
                     spec && !bogus && tabs->count() == beforePackage + 1 && specSaved && fileOf("k.pls").count("CREATE OR REPLACE", Qt::CaseInsensitive) == 1
                     && fileOf("k.pls").contains("TORA_PLS_K", Qt::CaseInsensitive),
                     QString("tabs %1 then %2, an empty statement in a tab: %3, saved %4, the file has %5 statements")
                     .arg(beforePackage).arg(tabs->count()).arg(bogus).arg(specSaved).arg(fileOf("k.pls").count("CREATE OR REPLACE", Qt::CaseInsensitive)));

                // closing the tab with the draft
                QStringList closeWrong;
                // (the variables are guarded pointers: a closed tab reads as gone even when
                // a new sheet takes its address)
                const auto has = [&](toPLSQLWidget *tab) { return tab && tabs->indexOf(tab) >= 0; };
                if (proc)
                {
                    tabs->setCurrentWidget(proc);
                    answers = QStringList({ "Cancel" });
                    QMetaObject::invokeMethod(editor, "closeEditor");
                    wait(400);
                    if (!has(proc) || proc->editor()->text() != "a draft of one line")
                        closeWrong << "Close with Cancel did not keep the tab";
                    answers = QStringList({ "Cancel" });
                    QMetaObject::invokeMethod(editor, "closeAllEditor");
                    wait(400);
                    if (!has(proc) || !has(notes) || (spec && !has(spec)))
                        closeWrong << "Close All with Cancel did not keep the tabs";
                    // closing the tool
                    answers = QStringList({ "Cancel" });
                    toWorkSpaceSingle::Instance().closeToolWidget(editor);
                    wait(400);
                    bool toolThere = false;
                    for (QWidget *each : QApplication::allWidgets())
                        toolThere = toolThere || each == editor;
                    if (!toolThere)
                        closeWrong << "closing the tool with Cancel closed it";
                    else
                    {
                        // Save, canceled at the file name: the tab stays
                        tabs->setCurrentWidget(proc);
                        proc->editor()->setFilename(QString());
                        answers = QStringList({ "Save" });
                        qputenv("TORA_TEST_SAVE_FILE_AS", "<cancel>");
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        if (!has(proc) || !proc->editor()->isModified())
                            closeWrong << "Save canceled at the file name did not keep the tab";
                        // Save to a file: written, closed, and nothing compiled
                        answers = QStringList({ "Save" });
                        qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("draft.sql").toUtf8());
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        qunsetenv("TORA_TEST_SAVE_FILE_AS");
                        const QString stillValid = otherSession("select status || '/' || (select count(*) from user_source where name = 'TORA_PLS_P') "
                                                                "from user_objects where object_name = 'TORA_PLS_P'");
                        if (has(proc) || fileOf("draft.sql") != "a draft of one line" || stillValid != "VALID/4")
                            closeWrong << QString("Save did not write the draft and close the tab, or compiled: file [%1], the procedure is %2")
                                          .arg(fileOf("draft.sql").left(30), stillValid);
                        // Discard
                        notes->editor()->setText("another draft");
                        notes->editor()->setModified(true);
                        tabs->setCurrentWidget(notes);
                        answers = QStringList({ "Discard" });
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        if (has(notes) || fileOf("notes.sql") != "select 1 from dual")
                            closeWrong << "Discard did not close the tab and leave its file";
                    }
                }
                else
                    closeWrong << "no tab to close";
                step("PL/SQL Editor: a changed tab is closed only as answered: Cancel keeps it (Close, Close All, the tool), Save writes a file and compiles nothing, Discard drops it",
                     closeWrong.isEmpty(), closeWrong.isEmpty() ? "answered: " + pressed.join(", ") : closeWrong.join(" | ") + "; answered: " + pressed.join(", "));

                // A specification and a body kept in one .pls file are asked
                // about once, for both: the file is never one part saved and
                // the other as it was before a Discard.
                {
                    m_doing = "PL/SQL Editor: the two parts of a package in one file";
                    ddl("begin execute immediate 'drop package TORA_PLS_B'; exception when others then null; end;");
                    const QString pairMade = ddl("create package TORA_PLS_B as\n  procedure p;\nend;")
                                             + ddl("create package body TORA_PLS_B as\n  procedure p is\n  begin\n    null;\n  end;\nend;");
                    editor->openObject(me, "TORA_PLS_B", "PACKAGE", true);
                    wait(500);
                    QPointer<toPLSQLWidget> head, body;
                    for (int i = 0; i < tabs->count(); ++i)
                        if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)); each && each->editor()->object() == "TORA_PLS_B")
                            (each->editor()->type() == "PACKAGE" ? head : body) = each;
                    QStringList pairWrong;
                    QString asked;
                    if (!pairMade.isEmpty() || !head || !body)
                        pairWrong << "the package and its two tabs: " + pairMade + QString(" %1 %2").arg(head != nullptr).arg(body != nullptr);
                    else
                    {
                        const QString headText = head->editor()->text(), bodyText = body->editor()->text();
                        tabs->setCurrentWidget(head);
                        qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("pair.pls").toUtf8());
                        const bool pairSaved = static_cast<toScintilla*>(head->editor())->editSave(true);
                        qunsetenv("TORA_TEST_SAVE_FILE_AS");
                        const QString first = fileOf("pair.pls");
                        if (!pairSaved || first.count("TORA_PLS_B", Qt::CaseInsensitive) < 2 || body->editor()->filename() != head->editor()->filename())
                            pairWrong << "the pair was not saved as one file";
                        // a sheet behind them whose question is answered with Cancel
                        QMetaObject::invokeMethod(editor, "newSheet");
                        wait(200);
                        QPointer<toPLSQLWidget> last = editor->currentEditor();
                        const auto edit = [&](const QString &mark)
                        {
                            head->editor()->setText(headText + "\n-- S" + mark);
                            body->editor()->setText(bodyText + "\n-- B" + mark);
                            last->editor()->setText("a sheet " + mark);
                        };
                        const auto answered = [&](const QStringList &given, const char *how)
                        {
                            const int before = pressed.size();
                            answers = given;
                            if (how)
                                QMetaObject::invokeMethod(editor, how);
                            else
                                toWorkSpaceSingle::Instance().closeToolWidget(editor);
                            wait(500);
                            const QStringList got = pressed.mid(before);
                            answers.clear();
                            return got.join(",");
                        };
                        const auto there = [&]() { return has(head) && has(body) && has(last); };
                        // Close All: Discard for the pair, Cancel at the sheet
                        edit("1");
                        asked = answered({ "Discard", "Cancel" }, "closeAllEditor");
                        if (asked != "Discard,Cancel" || !there() || fileOf("pair.pls") != first)
                            pairWrong << "Close All, Discard then Cancel: answered " + asked + QString(", tabs there %1, file as it was %2").arg(there()).arg(fileOf("pair.pls") == first);
                        // the close did not happen: the Discard is no more, and Save writes both parts
                        tabs->setCurrentWidget(body);
                        const bool afterCancel = there() && static_cast<toScintilla*>(body->editor())->editSave(false);
                        if (!afterCancel || !fileOf("pair.pls").contains("-- S1") || !fileOf("pair.pls").contains("-- B1"))
                            pairWrong << "Save after the canceled close did not write both parts";
                        // Close All: Save for the pair, Cancel at the sheet
                        if (there())
                        {
                            edit("2");
                            asked = answered({ "Save", "Cancel" }, "closeAllEditor");
                            const QString now = fileOf("pair.pls");
                            if (asked != "Save,Cancel" || !there() || !now.contains("-- S2") || !now.contains("-- B2") || now.indexOf("-- S2") > now.indexOf("-- B2")
                                    || head->editor()->isModified() || body->editor()->isModified())
                                pairWrong << "Close All, Save then Cancel: answered " + asked + ", the file: " + now.right(40).simplified();
                        }
                        // the tool closed: Discard for the pair, Cancel at the sheet
                        if (there())
                        {
                            const QString was = fileOf("pair.pls");
                            edit("3");
                            asked = answered({ "Discard", "Cancel" }, nullptr);
                            bool toolThere = false;
                            for (QWidget *each : QApplication::allWidgets())
                                toolThere = toolThere || each == editor;
                            if (asked != "Discard,Cancel" || !toolThere || fileOf("pair.pls") != was)
                                pairWrong << "closing the tool, Discard then Cancel: answered " + asked + QString(", the tool is there %1").arg(toolThere);
                            if (!toolThere)
                                head = body = last = nullptr;
                        }
                        // one tab closed with Discard: the other keeps its text, and the file neither
                        if (head && there())
                        {
                            const QString was = fileOf("pair.pls");
                            edit("4");
                            tabs->setCurrentWidget(body);
                            asked = answered({ "Discard" }, "closeEditor");
                            const bool bodyGone = !has(body);
                            tabs->setCurrentWidget(head);
                            const bool refused = !static_cast<toScintilla*>(head->editor())->editSave(false);
                            if (asked != "Discard" || !bodyGone || !refused || fileOf("pair.pls") != was || !head->editor()->text().endsWith("-- S4"))
                                pairWrong << "Close of the body with Discard: answered " + asked + QString(", body closed %1, .pls save of the specification alone refused %2, file as it was %3")
                                             .arg(bodyGone).arg(refused).arg(fileOf("pair.pls") == was);
                        }
                        // a sheet that is no object of the database, saved under a .pls name: its text, as it is
                        if (last && has(last))
                        {
                            tabs->setCurrentWidget(last);
                            last->editor()->setText("select 2 from dual");
                            qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("sheet.pls").toUtf8());
                            const bool sheetSaved = static_cast<toScintilla*>(last->editor())->editSave(true);
                            // and by the question of its close
                            last->editor()->setText("select 3 from dual");
                            last->editor()->setFilename(QString());
                            qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("closed.pls").toUtf8());
                            asked = answered({ "Save" }, "closeEditor");
                            qunsetenv("TORA_TEST_SAVE_FILE_AS");
                            if (!sheetSaved || fileOf("sheet.pls") != "select 2 from dual" || asked != "Save" || has(last) || fileOf("closed.pls") != "select 3 from dual")
                                pairWrong << QString("a new sheet as .pls: saved %1 [%2]; at its close answered %3, closed %4 [%5]")
                                             .arg(sheetSaved).arg(fileOf("sheet.pls").left(30), asked).arg(!has(last)).arg(fileOf("closed.pls").left(30));
                        }
                    }
                    step("PL/SQL Editor: a specification and body kept in one .pls file are asked about once and saved or discarded together; a new sheet saved as .pls is its own text",
                         pairWrong.isEmpty(), pairWrong.isEmpty() ? "answered: " + pressed.join(", ") : pairWrong.join(" | "));
                    // Tabs that only have a file name in common are texts of their
                    // own; a part with a file of its own is not moved into the
                    // other's file by a Save; a type's two parts are a pair too.
                    {
                        m_doing = "PL/SQL Editor: tabs with one file name, parts with two files, a type";
                        QStringList wrong;
                        const auto closeAll = [&](const QStringList &given)
                        {
                            const int before = pressed.size();
                            answers = given;
                            QMetaObject::invokeMethod(editor, "closeAllEditor");
                            wait(500);
                            const QStringList got = pressed.mid(before);
                            answers.clear();
                            return got.join(",");
                        };
                        const auto saveAs = [&](toPLSQLWidget *tab, const QString &name)
                        {
                            tabs->setCurrentWidget(tab);
                            qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath(name).toUtf8());
                            const bool saved = static_cast<toScintilla*>(tab->editor())->editSave(true);
                            qunsetenv("TORA_TEST_SAVE_FILE_AS");
                            return saved;
                        };
                        const auto parts = [&](const QString &object, const QString &specType, QPointer<toPLSQLWidget> &spec, QPointer<toPLSQLWidget> &body)
                        {
                            spec = body = nullptr;
                            for (int i = 0; i < tabs->count(); ++i)
                                if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)); each && each->editor()->object() == object)
                                    (each->editor()->type() == specType ? spec : body) = each;
                            return spec && body;
                        };
                        // whatever the steps before left open goes
                        closeAll({ "Discard", "Discard", "Discard", "Discard" });

                        // 1. two sheets saved under one name, the second changed after: its text is what Save writes
                        QPointer<toPLSQLWidget> one = editor->currentEditor();
                        QMetaObject::invokeMethod(editor, "newSheet");
                        wait(200);
                        QPointer<toPLSQLWidget> two = editor->currentEditor();
                        if (!one || !two || one == two)
                            wrong << "no two sheets";
                        else
                        {
                            one->editor()->setText("draft one");
                            two->editor()->setText("draft two");
                            const bool both = saveAs(one, "same.pls") && saveAs(two, "same.pls");
                            two->editor()->setText("draft two, edited");
                            // (a guarded pointer: the empty sheet made after the last close may
                            // take the deleted tab's address)
                            const QPointer<toPLSQLWidget> changed = two;
                            const QString asked = closeAll({ "Save" });
                            waitUntil([&] { return !changed; }, 5);   // the tab goes after its Save
                            if (!both || asked != "Save" || fileOf("same.pls") != "draft two, edited" || changed)
                                wrong << QString("two sheets with one file name: saved %1, answered [%2], the file holds [%3], the changed tab closed %4")
                                         .arg(both).arg(asked, fileOf("same.pls").left(40)).arg(!changed);
                        }
                        closeAll({ "Discard", "Discard" });

                        // 2. a package in one file, its body then saved to a file of its own: Save at the close of the
                        //    specification writes neither file, and both tabs stay as they are
                        editor->openObject(me, "TORA_PLS_B", "PACKAGE", true);
                        wait(500);
                        QPointer<toPLSQLWidget> spec, body;
                        if (!parts("TORA_PLS_B", "PACKAGE", spec, body))
                            wrong << "the package's two tabs did not open";
                        else
                        {
                            const bool together = saveAs(spec, "orig.pls");
                            const bool apart = saveAs(body, "second.sql");
                            const QString origWas = fileOf("orig.pls"), secondWas = fileOf("second.sql");
                            spec->editor()->setText(spec->editor()->text() + "\n-- S9");
                            body->editor()->setText(body->editor()->text() + "\n-- B9");
                            const QString asked = closeAll({ "Save" });
                            const bool kept = has(spec) && has(body);
                            if (!together || !apart || asked != "Save" || !kept || fileOf("orig.pls") != origWas || fileOf("second.sql") != secondWas
                                    || (kept && (!spec->editor()->isModified() || !body->editor()->isModified()
                                                 || !body->editor()->filename().endsWith("second.sql"))))
                                wrong << QString("a body with a file of its own: saved %1 %2, answered [%3], tabs kept %4, orig.pls as it was %5, second.sql as it was %6")
                                         .arg(together).arg(apart).arg(asked).arg(kept).arg(fileOf("orig.pls") == origWas).arg(fileOf("second.sql") == secondWas);
                        }
                        closeAll({ "Discard", "Discard", "Discard" });

                        // 3. a type and its body: one .pls file from either tab, the specification first
                        ddl("begin execute immediate 'drop type TORA_PLS_T'; exception when others then null; end;");
                        const QString typeMade = ddl("create type TORA_PLS_T as object (n number, member function f return number)")
                                                 + ddl("create type body TORA_PLS_T as\n  member function f return number is\n  begin\n    return n;\n  end;\nend;");
                        editor->openObject(me, "TORA_PLS_T", "TYPE", true);
                        wait(500);
                        if (!typeMade.isEmpty() || !parts("TORA_PLS_T", "TYPE", spec, body))
                            wrong << "the type and its two tabs: " + typeMade;
                        else
                        {
                            const bool fromSpec = saveAs(spec, "type.pls");
                            const QString first = fileOf("type.pls");
                            body->editor()->setText(body->editor()->text() + "\n-- TB");
                            tabs->setCurrentWidget(body);
                            const bool fromBody = static_cast<toScintilla*>(body->editor())->editSave(false);
                            const QString second = fileOf("type.pls");
                            const auto order = [](const QString &text) { return text.indexOf("member function f return number)") >= 0
                                                                              && text.indexOf("member function f return number)") < text.indexOf("return n;"); };
                            if (!fromSpec || !fromBody || !order(first) || !order(second) || !second.contains("-- TB") || body->editor()->isModified())
                                wrong << QString("a type as .pls: from the specification %1 (in order %2), from the body %3 (in order %4, its change in the file %5)")
                                         .arg(fromSpec).arg(order(first)).arg(fromBody).arg(order(second)).arg(second.contains("-- TB"));
                        }
                        closeAll({ "Discard", "Discard", "Discard" });

                        // 4. one tab of a pair kept in one file closed by itself: the question says that
                        //    Save writes both parts, and the other tab stays open with what is its own
                        const auto closeOne = [&](toPLSQLWidget *tab, const QString &given)
                        {
                            const int before = pressed.size();
                            lastAsked.clear();
                            answers = QStringList({ given });
                            QMetaObject::invokeMethod(editor, "closeEditor", Q_ARG(int, tabs->indexOf(tab)));
                            wait(500);
                            const QStringList got = pressed.mid(before);
                            answers.clear();
                            return got.join(",");
                        };
                        for (const QString &side : { QString("PACKAGE"), QString("PACKAGE BODY") })
                        {
                            editor->openObject(me, "TORA_PLS_B", "PACKAGE", true);
                            wait(500);
                            if (!parts("TORA_PLS_B", "PACKAGE", spec, body))
                            {
                                wrong << "the package's two tabs did not open again";
                                break;
                            }
                            const QString name = side == "PACKAGE" ? "fromspec.pls" : "frombody.pls";
                            QPointer<toPLSQLWidget> closed = side == "PACKAGE" ? spec : body, stays = side == "PACKAGE" ? body : spec;
                            const bool together = saveAs(spec, name);
                            const QString was = fileOf(name);
                            spec->editor()->setText(spec->editor()->text() + "\n-- S4");
                            body->editor()->setText(body->editor()->text() + "\n-- B4");
                            // Cancel: nothing happens
                            const QString canceled = closeOne(closed, "Cancel");
                            const QString canceledAsked = lastAsked;
                            const bool canceledKept = has(spec) && has(body) && spec->editor()->isModified() && body->editor()->isModified() && fileOf(name) == was;
                            // Discard: this tab goes, the other keeps its change, the file is as it was
                            const QString discarded = closeOne(closed, "Discard");
                            const bool discardedRight = !has(closed) && has(stays) && stays->editor()->isModified() && !stays->editor()->discarded() && fileOf(name) == was;
                            if (!together || canceled != "Cancel" || !canceledAsked.contains("both parts") || !canceledAsked.contains("stays open") || !canceledKept
                                    || discarded != "Discard" || !discardedRight)
                                wrong << QString("one tab of a pair closed (%1): saved %2; Cancel [%3] asked [%4] all kept %5; Discard [%6] right %7")
                                         .arg(side).arg(together).arg(canceled, canceledAsked.left(60)).arg(canceledKept).arg(discarded).arg(discardedRight);
                            closeAll({ "Discard", "Discard", "Discard" });
                            // Save: both parts are in the file, the other tab stays open and unchanged
                            editor->openObject(me, "TORA_PLS_B", "PACKAGE", true);
                            wait(500);
                            if (!parts("TORA_PLS_B", "PACKAGE", spec, body))
                            {
                                wrong << "the package's two tabs did not open a third time";
                                break;
                            }
                            closed = side == "PACKAGE" ? spec : body;
                            stays = side == "PACKAGE" ? body : spec;
                            const bool again = saveAs(spec, name);
                            spec->editor()->setText(spec->editor()->text() + "\n-- S5");
                            body->editor()->setText(body->editor()->text() + "\n-- B5");
                            const QString saved = closeOne(closed, "Save");
                            const QString held = fileOf(name);
                            if (!again || saved != "Save" || !lastAsked.contains("both parts") || has(closed) || !has(stays) || stays->editor()->isModified()
                                    || !held.contains("-- S5") || !held.contains("-- B5") || held.indexOf("-- S5") > held.indexOf("-- B5"))
                                wrong << QString("one tab of a pair closed with Save (%1): saved %2, answered [%3], asked [%4], closed %5, the other open %6, the file holds S5 %7 B5 %8")
                                         .arg(side).arg(again).arg(saved, lastAsked.left(60)).arg(!has(closed)).arg(has(stays)).arg(held.contains("-- S5")).arg(held.contains("-- B5"));
                            // only the tab closed by itself is unchanged: the other part's change asks nothing
                            stays->editor()->setText(stays->editor()->text() + "\n-- X6");
                            closeAll({ "Discard", "Discard", "Discard" });
                        }
                        // an unchanged tab of a pair whose other part is changed closes without a question
                        editor->openObject(me, "TORA_PLS_B", "PACKAGE", true);
                        wait(500);
                        if (parts("TORA_PLS_B", "PACKAGE", spec, body))
                        {
                            const bool together = saveAs(spec, "quiet.pls");
                            const QString was = fileOf("quiet.pls");
                            body->editor()->setText(body->editor()->text() + "\n-- B7");
                            const QString asked = closeOne(spec, "Cancel");
                            if (!together || !asked.isEmpty() || has(spec) || !has(body) || !body->editor()->isModified() || fileOf("quiet.pls") != was)
                                wrong << QString("an unchanged tab of a pair: saved %1, answered [%2], closed %3, the other kept changed %4")
                                         .arg(together).arg(asked).arg(!has(spec)).arg(has(body) && body->editor()->isModified());
                        }
                        else
                            wrong << "the package's two tabs did not open for the unchanged tab";
                        closeAll({ "Discard", "Discard", "Discard" });
                        ddl("begin execute immediate 'drop type TORA_PLS_T'; exception when others then null; end;");
                        step("PL/SQL Editor: two tabs with one file name are each their own text, a part with a file of its own is not written into the other's, a type's two parts are saved as a pair, and one tab of a pair closed by itself says what Save writes",
                             wrong.isEmpty(), wrong.join(" | "));
                    }
                    ddl("begin execute immediate 'drop package TORA_PLS_B'; exception when others then null; end;");
                    // what the refused save said was read here
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (toMessage *message = qobject_cast<toMessage*>(top))
                        {
                            message->Message->clear();
                            message->hide();
                        }
                }
            }
            presser.stop();
            m_answersOwn = false;
            qunsetenv("TORA_TEST_SAVE_FILE_AS");
            // what is left open has nothing to ask about
            if (tabs)
                for (int i = 0; i < tabs->count(); ++i)
                    if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)))
                        each->editor()->setModified(false);
            dropBoth();
        }
        if (editor)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(editor);
            wait(500);
        }
    }

    // TORA_TEST_DEBUG_CALLBACK=host:port: where the database is told to
    // connect to for JDWP, for a test host the database reaches only through
    // a forwarded port. Unset: the address the database sees the client as.
    {
        const QString given = qEnvironmentVariable("TORA_TEST_DEBUG_CALLBACK");
        toDebugEngineJdwp::Callback callback;
        if (!given.isEmpty())
        {
            callback.host = given.section(':', 0, -2);
            callback.firstPort = callback.lastPort = quint16(given.section(':', -1).toUInt());
        }
        toDebugSettings::setCallback(callback);
    }
    const bool jdwpWorks = debuggerJdwpTest(owner);
    // The window's steps were written to what DBMS_DEBUG shows (the output at each halt)
    toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    debuggerWindowTest(owner);
    debuggerEditorTest(owner, jdwpWorks);
    toDebugSettings::setEngine(toDebugSettings::Automatic);
    debuggerEngineTest(owner, jdwpWorks);
    debuggerKeysTest(owner, jdwpWorks);
    debuggerCloseTest(owner);
    // The windows are closed: the sessions they debugged are given up
    // without a word (the pool's transaction check once asked a session
    // left aborted and showed its ORA-06543)
    {
        m_doing = "PL/SQL Debugger closed";
        wait(3000);
        QString warning;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (auto *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    warning += message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
        step("PL/SQL Debugger: with its windows closed, the sessions it debugged are given up without a warning", warning.isEmpty(),
             warning.isEmpty() ? QString("no warning") : warning.left(300).replace('\n', ' '));
    }
    dropAll();
}

// Keys as the keyboard sends them, through Qt's shortcut handling (what
// QTest's key functions call)
// (declared as Qt's qtestkeyboard.h declares it: MSVC has the return type in the symbol)
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorepeat,
                                    ushort count);

namespace
{
QStringList smokeAmbiguous;
QtMessageHandler smokeHandlerBefore = nullptr;
void smokeKeyMessages(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (message.contains(QLatin1String("Ambiguous shortcut"), Qt::CaseInsensitive))
        smokeAmbiguous.append(message);
    if (smokeHandlerBefore)
        smokeHandlerBefore(type, context, message);
}
}

// F4, F5 and F8 are Describe and Execute in a SQL Editor and Run to Cursor,
// Toggle Breakpoint and Step Over in the debugger: each key reaches the
// action of the window the keyboard is in, and only that one
void toSmokeTest::debuggerKeysTest(const QString &owner, bool jdwpWorks)
{
    const QString name = "PL/SQL Debugger keys";
    m_doing = name;
    toDebugSettings::setEngine(jdwpWorks ? toDebugSettings::Automatic : toDebugSettings::DbmsDebug);

    // A SQL Editor and the debugger, both open
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
        {
            tool->createWindow();
            waitQuiet(15);
        }
    for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
        if (toWorksheet *found = qobject_cast<toWorksheet*>(window))
            sheet = found;
    toDebugger *window = toDebugger::of(*m_connection);
    if (!sheet || !window)
    {
        step(name + ": a SQL Editor and the debugger are open", false, QString("SQL Editor: %1, debugger: %2").arg(sheet ? "yes" : "no", window ? "yes" : "no"));
        return;
    }

    // Every action of the program that fires is noted, with the window it is in
    QStringList fired;
    QList<QMetaObject::Connection> spies;
    for (QAction *action : m_window->findChildren<QAction*>())
    {
        QString in = "main";
        for (QObject *up = action->parent(); up; up = up->parent())
            if (up == sheet)
                in = "SQL Editor";
            else if (up == window)
                in = "debugger";
        const QString label = in + ": " + (action->objectName().isEmpty() ? QString(action->text()).remove('&') : action->objectName());
        spies.append(connect(action, &QAction::triggered, this, [&fired, label] { fired.append(label); }));
    }
    smokeAmbiguous.clear();
    smokeHandlerBefore = qInstallMessageHandler(smokeKeyMessages);
    // The dialogs a key opens are closed again: the key's action is what is looked at
    QStringList dialogs;
    QTimer closer;
    closer.setInterval(20);
    connect(&closer, &QTimer::timeout, this, [&dialogs] {
        if (QWidget *dialog = toQuestion::open(); dialog && !dialog->property("smokeSeen").toBool())
        {
            dialog->setProperty("smokeSeen", true);
            dialogs.append(dialog->metaObject()->className());
            if (QDialog *box = qobject_cast<QDialog*>(dialog))
                QTimer::singleShot(0, box, &QDialog::reject);
        }
    });
    closer.start();
    QString focusNote;
    auto press = [&](int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        fired.clear();
        QWindow *native = m_window->windowHandle();
        // Off screen nothing makes the window the active one by itself
        if (QApplication::activeWindow() != m_window)
        {
            m_window->activateWindow();
            if (native)
                native->requestActivate();
            QApplication::processEvents();
        }
        focusNote = QString("active window: %1; focus: %2; focus window: %3")
                        .arg(QApplication::activeWindow() ? QApplication::activeWindow()->metaObject()->className() : "none",
                             QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "none",
                             QGuiApplication::focusWindow() ? "yes" : "no");
        qt_handleKeyEvent(native, QEvent::KeyPress, key, modifiers, QString(), false, 1);
        qt_handleKeyEvent(native, QEvent::KeyRelease, key, modifiers, QString(), false, 1);
        wait(300);
        return fired.join(", ");
    };
    QStringList wrong;
    auto expect = [&](const QString &what, const QString &got, const QString &wanted) {
        if (got != wanted)
            wrong.append(QString("%1: fired [%2], expected [%3]").arg(what, got, wanted));
    };

    // ---- in the SQL Editor
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    wait(50);
    sheet->editor()->setText("select dummy from dual");
    sheet->editor()->setCursorPosition(0, 20);
    m_window->activateWindow();
    if (m_window->windowHandle())
        m_window->windowHandle()->requestActivate();
    sheet->editor()->setFocus();
    wait(300);
    if (QApplication::focusWidget() != sheet->editor())
    {
        // A test run that does not have the desktop's keyboard (macOS over ssh): keys cannot be sent
        closer.stop();
        qInstallMessageHandler(smokeHandlerBefore);
        for (const QMetaObject::Connection &spy : spies)
            disconnect(spy);
        step(name + ": skipped", true, "this run cannot take the keyboard focus, so no key reaches the program: run it from the desktop");
        sheet->editor()->setText(QString());
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(window);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(500);
        return;
    }
    const QString sheetF4 = press(Qt::Key_F4);
    wait(1500);
    sheet->editor()->setFocus();
    const QString sheetF5 = press(Qt::Key_F5);
    wait(2000);
    sheet->editor()->setFocus();
    const QString sheetF8 = press(Qt::Key_F8);
    wait(2000);
    const bool sheetRight = sheetF4.startsWith("SQL Editor: ") && sheetF5.startsWith("SQL Editor: ") && sheetF8.startsWith("SQL Editor: ")
                            && !(sheetF4 + sheetF5 + sheetF8).contains("debugger") && !sheetF4.contains(", ") && !sheetF5.contains(", ")
                            && !sheetF8.contains(", ");
    step(name + ": in a SQL Editor F4, F5 and F8 fire the editor's own actions, one each, and none of the debugger's",
         sheetRight && smokeAmbiguous.isEmpty(),
         QString("F4 [%1]; F5 [%2]; F8 [%3]; ambiguous: %4; %5").arg(sheetF4, sheetF5, sheetF8, smokeAmbiguous.join(" | "), focusNote));
    // F11 on a block: the editor's Debug, not the debugger's Run (its
    // question that nothing would halt is closed, so nothing runs)
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    sheet->editor()->setText("begin\n  null;\nend;");
    sheet->editor()->setCursorPosition(1, 3);
    waitUntil([&] { return sheet->editor()->statementsKnown(); }, 10);
    wait(600);
    sheet->editor()->setFocus();
    const QString sheetF11 = press(Qt::Key_F11);
    wait(2000);
    step(name + ": in a SQL Editor F11 on a PL/SQL block fires the editor's Debug, and not the debugger's Run",
         sheetF11 == "SQL Editor: worksheetDebug" && smokeAmbiguous.isEmpty(),
         QString("F11 [%1]; ambiguous: %2; %3").arg(sheetF11, smokeAmbiguous.join(" | "), focusNote));

    // ---- in the debugger, halted at a breakpoint
    toWorkSpaceSingle::Instance().setCurrentTool(window);
    wait(50);
    window->debug({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, QString(), 0, false);
    toDebugText *source = nullptr;
    waitUntil([&] {
        for (toDebugText *editor : window->findChildren<toDebugText*>("debuggerSource"))
            if (editor->property("debugUnit").value<toDebugUnit>().name == "TORA_DBG_SMOKE")
                source = editor;
        return source != nullptr;
    }, 30);
    auto state = [&] { return window->session() ? window->session()->state() : toDebugSession::Dead; };
    auto idle = [&] { return state() == toDebugSession::Idle; };
    auto paused = [&] { return state() == toDebugSession::Paused && window->session()->busyWith().isEmpty(); };
    QLabel *status = window->findChild<QLabel*>("debuggerStatus");
    auto at = [&](int line) { return paused() && status && status->text().endsWith(QString("line %1").arg(line)); };
    if (source)
    {
        for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
            window->session()->clearBreakpoint(breakpoint.id);
        window->session()->setBreakpoint({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, 11);
        toDebugCall call;
        call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
        call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
        window->start(call);
        waitUntil([&] { return at(11); }, 60);
        source->setFocus();
        wait(300);
        expect("F8 at the breakpoint", press(Qt::Key_F8), "debugger: debuggerStepOver");
        waitUntil([&] { return at(12); }, 30);
        const bool over = at(12);
        expect("F7", press(Qt::Key_F7), "debugger: debuggerStepInto");
        waitUntil([&] { return paused() && !at(12); }, 30);
        // out of the package (and of its initialization, where this is its first call)
        for (int i = 0; i < 4 && paused() && !(status && status->text().contains("TORA_DBG_SMOKE,")) && !at(12) && !at(13); ++i)
        {
            expect("Shift+F8", press(Qt::Key_F8, Qt::ShiftModifier), "debugger: debuggerStepOut");
            waitUntil([&] { return paused(); }, 30);
            if (status && !status->text().contains("TORA_DBG_SMOKE_PKG"))
                break;
        }
        const QString afterOut = status ? status->text() : QString();
        source->setFocus();
        source->setCursorPosition(13, 0);
        const int listedBefore = window->session()->breakpoints().size();
        expect("F5", press(Qt::Key_F5), "debugger: debuggerBreakpoint");
        const int listedAfter = window->session()->breakpoints().size();
        expect("F5 again", press(Qt::Key_F5), "debugger: debuggerBreakpoint");
        expect("Ctrl+F5", press(Qt::Key_F5, Qt::ControlModifier), "debugger: debuggerWatch");
        waitUntil([&] { return toQuestion::open() == nullptr; }, 10);
        source->setFocus();
        source->setCursorPosition(13, 0);
        expect("F4", press(Qt::Key_F4), "debugger: debuggerRunToCursor");
        waitUntil([&] { return at(14); }, 30);
        const bool toCursor = at(14);
        expect("Shift+F5", press(Qt::Key_F5, Qt::ShiftModifier), "debugger: debuggerStop");
        waitUntil(idle, 40);
        const bool stopped = idle();
        const bool before = toDebugger::breakOnExceptions();
        expect("Ctrl+Alt+X", press(Qt::Key_X, Qt::ControlModifier | Qt::AltModifier), "debugger: debuggerBreakExceptions");
        const bool toggled = toDebugger::breakOnExceptions() != before;
        expect("Ctrl+Alt+X again", press(Qt::Key_X, Qt::ControlModifier | Qt::AltModifier), "debugger: debuggerBreakExceptions");
        const bool back = toDebugger::breakOnExceptions() == before;
        bool pausedByKey = true;
        if (jdwpWorks)
        {
            toDebugCall busy;
            busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
            window->start(busy);
            waitUntil([&] { return state() == toDebugSession::Running; }, 30);
            wait(700);
            source->setFocus();
            expect("Shift+F11", press(Qt::Key_F11, Qt::ShiftModifier), "debugger: debuggerPause");
            waitUntil(paused, 60);
            pausedByKey = paused();
            expect("Shift+F5 at the pause", press(Qt::Key_F5, Qt::ShiftModifier), "debugger: debuggerStop");
            waitUntil(idle, 40);
        }
        source->setFocus();
        dialogs.clear();
        expect("F11", press(Qt::Key_F11), "debugger: debuggerRun");
        waitUntil([&] { return !dialogs.isEmpty(); }, 30);
        waitUntil([&] { return toQuestion::open() == nullptr && window->findChild<QAction*>("debuggerRun")->isEnabled(); }, 20);
        step(name + ": in the debugger each key fires its own action and none of a SQL Editor's: F8, F7, Shift+F8, F5, Ctrl+F5, F4, Shift+F5, Ctrl+Alt+X, Shift+F11, F11",
             wrong.isEmpty() && over && toCursor && stopped && listedAfter == listedBefore + 1 && toggled && back && pausedByKey && dialogs.contains("toDebugCallDialog"),
             QString("%1; step over to 12: %2; after step out: %3; breakpoints %4 -> %5; run to cursor 14: %6; stopped: %7; exceptions toggled: %8, back: %9; paused by key: %10; F11 opened: %11")
                 .arg(wrong.isEmpty() ? QString("all as expected") : wrong.join(" | "), over ? "yes" : "no", afterOut).arg(listedBefore).arg(listedAfter)
                 .arg(toCursor ? "yes" : "no", stopped ? "yes" : "no", toggled ? "yes" : "no", back ? "yes" : "no", pausedByKey ? "yes" : "no", dialogs.join(",")));
    }
    else
        step(name + ": the source of the unit is shown", false, status ? status->text() : QString());

    // The same keys back in the SQL Editor, with the debugger still open
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    wait(50);
    sheet->editor()->setFocus();
    wait(300);
    const QString againF4 = press(Qt::Key_F4);
    wait(1500);
    closer.stop();
    qInstallMessageHandler(smokeHandlerBefore);
    for (const QMetaObject::Connection &spy : spies)
        disconnect(spy);
    step(name + ": no key was ambiguous, and with the debugger open F4 in the SQL Editor is still the editor's",
         smokeAmbiguous.isEmpty() && againF4 == sheetF4 && againF4.startsWith("SQL Editor: "),
         QString("ambiguous: %1; F4 [%2]").arg(smokeAmbiguous.isEmpty() ? QString("none") : smokeAmbiguous.join(" | "), againF4));

    // The keys are listed in Preferences, PL/SQL Debugger
    {
        QString listed;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (QWidget *page = tool->configurationTab(m_window))
            {
                if (QLabel *keys = page->findChild<QLabel*>("debuggerKeys"))
                    listed = keys->text();
                delete page;
            }
        QStringList missing;
        for (const toDebugger::Key &key : toDebugger::keys())
            if (!listed.contains(key.key.toString(QKeySequence::NativeText).toHtmlEscaped()))
                missing.append(key.key.toString());
        step(name + ": Preferences, PL/SQL Debugger lists every key of the debugger", !listed.isEmpty() && missing.isEmpty() && toDebugger::keys().size() == 11,
             listed.isEmpty() ? QString("no list") : QString("missing: %1").arg(missing.join(", ")));
    }
    if (!idle() && window->findChild<QAction*>("debuggerStop")->isEnabled())
    {
        window->findChild<QAction*>("debuggerStop")->trigger();
        waitUntil(idle, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    sheet->editor()->setText(QString());
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(500);
}

// Which engine the window uses: JDWP, DBMS_DEBUG where the database cannot
// connect back (found in a run, remembered, and undone by a test that
// passes), and what Preferences say
// The window closed with what a run changed not committed, and "Commit"
// chosen at its question: it closes when the commit is done.
void toSmokeTest::debuggerCloseTest(const QString &owner)
{
    const QString name = "PL/SQL Debugger window";
    m_doing = name;
    // (a run that ended before its time may have left the table)
    otherSession("drop table tora_dbg_smoke_rows purge");
    otherSession("create table tora_dbg_smoke_rows (id number)");
    otherSession("create or replace procedure tora_dbg_smoke_ins is\nbegin\n  insert into tora_dbg_smoke_rows values (1);\nend;");
    otherSession("alter procedure tora_dbg_smoke_ins compile debug");
    const auto drop = [&] {
        otherSession("drop procedure tora_dbg_smoke_ins");
        otherSession("drop table tora_dbg_smoke_rows purge");
        toDebugSettings::setEngine(toDebugSettings::Automatic);
    };
    toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    toDebugger *window = toDebugger::of(*m_connection);
    QTabBar *bar = m_window->findChild<QTabBar*>("ToolWidgetArea");
    if (!window || !bar)
    {
        step(name + ": opened to be closed with Commit", false, "no window");
        return drop();
    }
    const QPointer<toDebugger> there(window);
    auto action = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };
    auto output = [&] {
        QPlainTextEdit *text = window->findChild<QPlainTextEdit*>("debuggerOutput");
        return text ? text->toPlainText() : QString();
    };
    auto idle = [&] { return window->session() && window->session()->state() == toDebugSession::Idle && action("debuggerRun")->isEnabled(); };
    const int tabs = bar->count();
    toDebugCall inserting;
    inserting.text = "begin\n  tora_dbg_smoke_ins;\nend;";
    inserting.unit = {owner, "TORA_DBG_SMOKE_INS", "PROCEDURE"};
    QString why;
    window->start(inserting, &why);
    waitUntil([&] { return output().contains("--- The run completed.") || output().contains("lost its connection"); }, 120);
    waitUntil(idle, 10);
    const bool pending = action("debuggerCommit")->isEnabled();
    const QString ran = output().right(200).replace('\n', " / ");
    QStringList asked;
    QTimer answer;
    answer.setInterval(20);
    connect(&answer, &QTimer::timeout, this, [&]() {
        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
        if (!box || box->property("smokeSeen").toBool())
            return;
        box->setProperty("smokeSeen", true);
        asked << box->objectName();
        for (QAbstractButton *button : box->buttons())
            if (box->objectName() == "debuggerCloseUncommitted" && box->buttonRole(button) == QMessageBox::AcceptRole)
                return (void)QTimer::singleShot(0, button, &QAbstractButton::click);
        box->reject();
    });
    answer.start();
    const bool atOnce = toWorkSpaceSingle::Instance().closeToolWidget(window);
    const bool gone = waitUntil([&] {
        // what is deleted later goes when the main loop comes round, which inside a step is never
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return there.isNull();
    }, 30);
    answer.stop();
    wait(500);
    const int left = bar->count();
    const qsizetype windows = gone ? toWorkSpaceSingle::Instance().toolWindowList().size() : -1;
    const QString rows = otherSession("select count(*) from tora_dbg_smoke_rows");
    step(name + ": closed with Commit at its question, the window and its tab go when the commit is done",
         pending && asked == QStringList{"debuggerCloseUncommitted"} && !atOnce && gone && left == tabs - 1 && windows == left && rows == "1",
         QString("uncommitted after the run %1; asked [%2]; the close returned %3; window gone %4; tabs %5, then %6, windows %7; rows committed %8; %9 %10")
             .arg(pending).arg(asked.join(", ")).arg(atOnce).arg(gone).arg(tabs).arg(left).arg(windows).arg(rows, ran, why));
    drop();
}

void toSmokeTest::debuggerEngineTest(const QString &owner, bool jdwpWorks)
{
    const QString name = "PL/SQL Debugger engine";
    m_doing = name;
    toDebugger *window = toDebugger::of(*m_connection);
    if (!window)
    {
        step(name + ": opened", false, "no window");
        return;
    }
    auto label = [&] {
        QLabel *engine = window->findChild<QLabel*>("debuggerEngine");
        return engine ? engine->text() : QString("(no label)");
    };
    auto action = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };
    auto output = [&] {
        QPlainTextEdit *text = window->findChild<QPlainTextEdit*>("debuggerOutput");
        return text ? text->toPlainText() : QString();
    };
    auto idle = [&] { return window->session() && window->session()->state() == toDebugSession::Idle && action("debuggerRun")->isEnabled(); };
    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const QString first = label();

    // An address the database may not connect to (192.0.2.1 is reserved
    // for documentation): the run goes on with DBMS_DEBUG
    toDebugEngineJdwp::Callback nowhere;
    nowhere.host = "192.0.2.1";
    toDebugSettings::setOwnCallback(*m_connection, true, nowhere);
    toDebugSettings::setFallback(*m_connection, QString());
    QString why;
    // The breakpoints the window before it left are not wanted here
    for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
        window->session()->clearBreakpoint(breakpoint.id);
    window->start(call, &why);
    waitUntil([&] { return output().contains("--- The run completed.") || output().contains("lost its connection"); }, 120);
    waitUntil(idle, 10);
    const QString remembered = toDebugSettings::fallback(*m_connection);
    step(name + ": where the database cannot connect back, the run goes on with DBMS_DEBUG, which is said and remembered",
         first == "Engine: JDWP" && output().contains("could not connect back to TOra") && output().contains("--- The run completed.")
             && label() == "Engine: DBMS_DEBUG (the database cannot connect back)" && !remembered.isEmpty() && !action("debuggerPause")->isVisible(),
         QString("engine first: %1, then: %2; remembered: %3; %4; output: %5").arg(first, label(), remembered, why, output().replace('\n', " / ").right(700)));

    // The same through a routine that changes data: the run that could not
    // connect back ran nothing, so one row is there, not two
    {
        otherSession("create table tora_dbg_smoke_rows (id number)");
        otherSession("create or replace procedure tora_dbg_smoke_ins is\nbegin\n  insert into tora_dbg_smoke_rows values (1);\nend;");
        otherSession("alter procedure tora_dbg_smoke_ins compile debug");
        toDebugSettings::setFallback(*m_connection, QString());
        toDebugCall inserting;
        inserting.text = "begin\n  tora_dbg_smoke_ins;\nend;";
        inserting.unit = {owner, "TORA_DBG_SMOKE_INS", "PROCEDURE"};
        const int length = output().size();
        const QString engineBefore = toDebugSettings::usesJdwp(*m_connection) ? "JDWP" : "DBMS_DEBUG";
        window->start(inserting, &why);
        waitUntil([&] { return output().mid(length).contains("--- The run completed.") || output().mid(length).contains("lost its connection"); }, 120);
        waitUntil(idle, 10);
        const bool fellBack = output().mid(length).contains("could not connect back to TOra") && label().startsWith("Engine: DBMS_DEBUG");
        const bool pending = action("debuggerCommit")->isEnabled();
        action("debuggerCommit")->trigger();
        waitUntil([&] { return !action("debuggerCommit")->isEnabled() && idle(); }, 30);
        const QString rows = otherSession("select count(*) from tora_dbg_smoke_rows");
        step(name + ": a routine that inserts one row, run through the fallback, has inserted exactly one row",
             engineBefore == "JDWP" && fellBack && pending && rows == "1",
             QString("engine asked first: %1; fell back: %2; uncommitted after the run: %3; rows after Commit: %4; %5")
                 .arg(engineBefore, fellBack ? "yes" : "no", pending ? "yes" : "no", rows, why));
        otherSession("drop procedure tora_dbg_smoke_ins");
        otherSession("drop table tora_dbg_smoke_rows purge");
    }

    // What a user is told when this computer's firewall kept the database
    // out: the place to allow TOra, by this platform's names
    {
        const QString hint = toDebugEngineJdwp::hintFor("ORA-30683: failure establishing connection to debugger", "192.0.2.10", 4000, "HR");
#if defined(Q_OS_WIN)
        const QStringList words{"192.0.2.10 port 4000", "Windows Firewall blocks the first connection before it asks", "click Allow", "administrator",
                                "Allow an app through firewall", "Private or Public", "Test Debugging"};
#elif defined(Q_OS_MACOS)
        const QStringList words{"192.0.2.10 port 4000", "System Settings > Network > Firewall", "incoming connections for TOra", "Test Debugging"};
#else
        const QStringList words{"192.0.2.10 port 4000", "firewalld, ufw", "port range in Preferences, PL/SQL Debugger", "Test Debugging"};
#endif
        QStringList missing;
        for (const QString &word : words)
            if (!hint.contains(word))
                missing.append(word);
        const QString other = toDebugEngineJdwp::hintFor("ORA-24247: network access denied by access control list (ACL)", "192.0.2.10", 4000, "HR");
        step(name + ": a callback the firewall kept out is answered with where this system lets TOra in, and an ACL refusal is not",
             missing.isEmpty() && hint.contains(toDebugEngineJdwp::firewallHint()) && !other.contains(toDebugEngineJdwp::firewallHint())
                 && other.contains("APPEND_HOST_ACE"),
             missing.isEmpty() ? QString(hint).replace('\n', " / ") : "missing: " + missing.join(" | "));
    }

    // Test Debugging, with the address as the database sees it again
    toDebugSettings::setOwnCallback(*m_connection, false);
    {
        toDebugTestDialog dialog(*m_connection, m_window);
        dialog.test();
        waitUntil([&] { return dialog.idle(); }, 120);
        QPlainTextEdit *result = dialog.findChild<QPlainTextEdit*>("debugTestResult");
        const QString said = result ? result->toPlainText() : QString();
        if (jdwpWorks)
            step(name + ": Test Debugging finds both engines working, and the debugger uses JDWP again",
                 dialog.jdwpWorks() && dialog.dbmsDebugWorks() && toDebugSettings::fallback(*m_connection).isEmpty() && said.contains("The debugger uses JDWP"),
                 QString(said).replace('\n', " / "));
        else
            step(name + ": Test Debugging says what JDWP is missing, with the statement for a DBA, and that DBMS_DEBUG works",
                 !dialog.jdwpWorks() && dialog.dbmsDebugWorks() && said.contains("APPEND_HOST_ACE") && said.contains("The debugger uses DBMS_DEBUG")
                     && !toDebugSettings::fallback(*m_connection).isEmpty(),
                 QString(said).replace('\n', " / "));
    }

    if (jdwpWorks)
    {
        // The next run is on JDWP: Pause halts a loop, Stop ends it
        toDebugCall busy;
        busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
        window->start(busy, &why);
        waitUntil([&] { return window->session() && window->session()->state() == toDebugSession::Running; }, 30);
        wait(700);
        const bool offered = action("debuggerPause")->isVisible() && action("debuggerPause")->isEnabled();
        const QString during = label();
        action("debuggerPause")->trigger();
        QLabel *status = window->findChild<QLabel*>("debuggerStatus");
        waitUntil([&] { return window->session()->state() == toDebugSession::Paused && status && status->text().startsWith("Paused"); }, 60);
        const QString at = status ? status->text() : QString();
        const bool paused = window->session()->state() == toDebugSession::Paused;
        action("debuggerStop")->trigger();
        waitUntil(idle, 40);
        step(name + ": on JDWP the window offers Pause, which halts running code at a line; Stop ends the run",
             during == "Engine: JDWP" && offered && paused && at.startsWith("Paused") && idle(),
             QString("engine: %1; Pause offered: %2; status at the halt: %3; %4").arg(during, offered ? "yes" : "no", at, why));
    }

    // Preferences name the engine: the next run uses it
    toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    const int length = output().size();
    window->start(call, &why);
    waitUntil([&] { return output().mid(length).contains("--- The run completed.") || output().mid(length).contains("lost its connection"); }, 60);
    waitUntil(idle, 10);
    const QString forced = label();
    toDebugSettings::setEngine(toDebugSettings::Automatic);
    step(name + ": the engine set in Preferences is the one the next run uses",
         forced == "Engine: DBMS_DEBUG" && !action("debuggerPause")->isVisible(), QString("engine: %1; %2").arg(forced, why));
    if (action("debuggerStop")->isEnabled())
    {
        action("debuggerStop")->trigger();
        waitUntil(idle, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(500);
}

// The JDWP engine on the units debuggerTest() made: the database connects
// back to this program. Skipped where the database may not (no 'jdwp'
// access control entry for the login).
bool toSmokeTest::debuggerJdwpTest(const QString &owner)
{
    const QString name = "Debugger, JDWP";
    m_doing = name;
    const toDebugUnit unit{owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const toDebugUnit package{owner, "TORA_DBG_SMOKE_PKG", "PACKAGE BODY"};

    // One run: what it halted at and how it ended
    struct Run
    {
        toDebugSession *session = nullptr;
        QList<toDebugStop> stops;
        QList<toDebugOutcome> outcomes;
        QStringList output, failures, handled;
        QList<toDebugFrame> frames;
        QList<toDebugValue> values, parts;
        toDebugValue evaluated, changed;
        QList<int> set;
        bool haveFrames = false, haveValues = false, haveParts = false, haveEvaluated = false, haveChanged = false, sql = false;
        QString end() const
        {
            return outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2 %3").arg(int(outcomes.first().kind)).arg(QString(outcomes.first().error).replace('\n', " / "), outcomes.first().hint);
        }
        QString halts() const
        {
            QStringList seen;
            for (const toDebugStop &stop : stops)
                seen.append(QString("%1:%2 r%3 bp%4 %5").arg(stop.unit.name).arg(stop.line).arg(int(stop.reason)).arg(stop.breakpoint).arg(stop.exception));
            return seen.join(" | ");
        }
    };
    auto make = [&](Run &run) {
        run.session = new toDebugSession(new toDebugEngineJdwp(*m_connection, toDebugSettings::callback(*m_connection)));
        run.session->setStopLimit(30000);
        toDebugSession *session = run.session;
        Run *to = &run;
        QObject::connect(session, &toDebugSession::stopped, session, [to](const toDebugStop &stop) { to->stops.append(stop); });
        QObject::connect(session, &toDebugSession::finished, session, [to](const toDebugOutcome &outcome) { to->outcomes.append(outcome); });
        QObject::connect(session, &toDebugSession::output, session, [to](const QStringList &lines) { to->output += lines; });
        QObject::connect(session, &toDebugSession::requestFailed, session, [to](const QString &request, const QString &why) { to->failures.append(request + ": " + why); });
        QObject::connect(session, &toDebugSession::breakpointFailed, session, [to](int id, const QString &why) { to->failures.append(QString("breakpoint %1: %2").arg(id).arg(why)); });
        QObject::connect(session, &toDebugSession::breakpointSet, session, [to](int id, int) { to->set.append(id); });
        QObject::connect(session, &toDebugSession::handled, session, [to](const QString &error, const toDebugUnit &, int line) { to->handled.append(QString("%1 at %2").arg(error).arg(line)); });
        QObject::connect(session, &toDebugSession::runningSql, session, [to](const QString &) { to->sql = true; });
        QObject::connect(session, &toDebugSession::stack, session, [to](const QList<toDebugFrame> &list) { to->frames = list; to->haveFrames = true; });
        QObject::connect(session, &toDebugSession::variables, session, [to](int, const QList<toDebugValue> &list) { to->values = list; to->haveValues = true; });
        QObject::connect(session, &toDebugSession::children, session, [to](qint64, const QList<toDebugValue> &list) { to->parts = list; to->haveParts = true; });
        QObject::connect(session, &toDebugSession::evaluated, session, [to](int, const QString &, const toDebugValue &value) { to->evaluated = value; to->haveEvaluated = true; });
        QObject::connect(session, &toDebugSession::valueSet, session, [to](qint64, const toDebugValue &value) { to->changed = value; to->haveChanged = true; });
    };
    auto halted = [&](Run &run, int count) {
        return waitUntil([&] { return run.stops.size() >= count || !run.outcomes.isEmpty(); }, 60) && run.stops.size() >= count;
    };
    auto ended = [&](Run &run, int seconds = 60) { return waitUntil([&] { return !run.outcomes.isEmpty(); }, seconds); };
    auto finish = [&](Run &run) {
        if (run.outcomes.isEmpty() && run.session->state() != toDebugSession::Idle)
        {
            run.session->stop();
            ended(run, 35);
        }
        delete run.session;
        run.session = nullptr;
    };
    auto shown = [](const QList<toDebugValue> &list, const QString &named) {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return value.isNull ? QString("(null)") : value.text;
        return QString("(missing)");
    };
    auto idOf = [](const QList<toDebugValue> &list, const QString &named) {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return value.id;
        return qint64(0);
    };
    auto listed = [](const QList<toDebugValue> &list) {
        QStringList all;
        for (const toDebugValue &value : list)
            all.append(value.name + "=" + (value.isNull ? QString("(null)") : value.text));
        return all.join(", ");
    };
    auto variables = [&](Run &run, int frame) {
        run.haveValues = false;
        run.values.clear();
        const int failed = run.failures.size();
        run.session->requestVariables(frame);
        waitUntil([&] { return run.haveValues || run.failures.size() > failed; }, 30);
    };

    // Whether the database can connect back at all
    {
        Run probe;
        make(probe);
        toDebugCall nothing;
        nothing.text = "begin\n  null;\nend;";
        probe.session->start(nothing);
        ended(probe);
        const bool works = probe.outcomes.size() == 1 && probe.outcomes.first().kind == toDebugOutcome::Completed;
        const bool refused = probe.outcomes.size() == 1 && probe.outcomes.first().kind == toDebugOutcome::EngineLost
                             && probe.outcomes.first().error.contains("ORA-24247") && !probe.outcomes.first().hint.isEmpty();
        const QString said = probe.end();
        finish(probe);
        if (refused)
        {
            step(name + ": skipped", true, "the database may not connect back for this login; the engine says: " + said);
            return false;
        }
        step(name + ": the database connects back to TOra and a call runs to its end", works, said);
        if (!works)
            return false;
    }

    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = unit;
    {
        Run run;
        make(run);
        const int breakpoint = run.session->setBreakpoint(unit, 11);
        run.session->start(call);
        const bool at = halted(run, 1) && run.stops.first().reason == toDebugStop::Breakpoint && run.stops.first().line == 11
                        && run.stops.first().unit == unit && run.stops.first().breakpoint == breakpoint && run.set.contains(breakpoint);
        step(name + ": the run halts at a breakpoint in a stored procedure", at, run.halts() + "; " + run.end() + " " + run.failures.join(" | "));
        if (!at)
        {
            finish(run);
            return true;
        }
        run.session->requestStack();
        waitUntil([&] { return run.haveFrames; }, 30);
        step(name + ": the stack names the procedure over the anonymous call",
             run.frames.size() == 2 && run.frames.at(0).unit == unit && run.frames.at(0).line == 11 && run.frames.at(0).routine == "TORA_DBG_SMOKE"
                 && run.frames.at(1).unit.name.isEmpty() && run.frames.at(1).line == 4,
             QString("%1 frame(s): %2:%3 %4 / line %5").arg(run.frames.size()).arg(run.frames.value(0).unit.text()).arg(run.frames.value(0).line).arg(run.frames.value(0).routine).arg(run.frames.value(1).line));

        variables(run, 0);
        step(name + ": the variables at the halt, with their types",
             shown(run.values, "P_IN") == "2" && shown(run.values, "L_COUNT") == "3" && shown(run.values, "L_NAME") == "start"
                 && shown(run.values, "P_OUT") == "(null)" && shown(run.values, "L_LIST") == "3 element(s)",
             listed(run.values) + " " + run.failures.join(" | "));
        const qint64 list = idOf(run.values, "L_LIST");
        const qint64 count = idOf(run.values, "L_COUNT");
        run.session->requestChildren(list);
        waitUntil([&] { return run.haveParts || !run.failures.isEmpty(); }, 30);
        step(name + ": the elements of an index-by table, named by their keys",
             listed(run.parts) == "(1)=2, (2)=4, (3)=6", listed(run.parts) + " " + run.failures.join(" | "));
        run.session->evaluate(0, "l_name");
        waitUntil([&] { return run.haveEvaluated || !run.failures.isEmpty(); }, 30);
        step(name + ": a watch reads a variable by its name",
             run.haveEvaluated && run.evaluated.text == "start" && run.evaluated.type.startsWith("VARCHAR2"),
             run.evaluated.type + " " + run.evaluated.text + " " + run.failures.join(" | "));
        run.session->setValue(count, "5");
        waitUntil([&] { return run.haveChanged || !run.failures.isEmpty(); }, 30);
        const bool set = run.haveChanged && run.changed.text == "5";
        const int before = run.failures.size();
        run.session->setValue(count, "five");
        waitUntil([&] { return run.failures.size() > before; }, 30);
        step(name + ": a value is changed, and one the type cannot hold is refused",
             set && run.failures.size() == before + 1, QString("set to %1; %2").arg(run.changed.text, run.failures.join(" | ")));
        run.failures.clear();

        // Over to the call of the package, into it, and out again
        run.session->stepOver();
        const bool over = halted(run, 2) && run.stops.at(1).reason == toDebugStop::Step && run.stops.at(1).line == 12 && run.stops.at(1).unit == unit;
        // The first call of a package in a session runs the package's own
        // initialization first: a step into it halts there, in the
        // specification, before the procedure
        run.session->stepInto();
        bool into = halted(run, 3);
        const bool initialization = into && run.stops.last().unit.type == "PACKAGE";
        for (int i = 0; i < 3 && into && run.stops.last().unit.type == "PACKAGE"; ++i)
        {
            const int count = run.stops.size();
            run.session->stepInto();
            into = halted(run, count + 1);
        }
        into = into && run.stops.last().unit == package && run.stops.last().frames == 3;
        QString inside;
        if (into)
        {
            variables(run, 0);
            inside = listed(run.values);
        }
        step(name + ": step over, then into a package's procedure, by way of the package's initialization; its variables and the package's own are read",
             over && initialization && into && shown(run.values, "P_BY") == "5" && shown(run.values, "TORA_DBG_SMOKE_PKG.G_TOTAL") != "(missing)",
             run.halts() + "; " + inside + " " + run.failures.join(" | "));
        int halts = run.stops.size();
        run.session->stepOut();
        const bool out = halted(run, halts + 1) && run.stops.last().unit == unit && (run.stops.last().line == 12 || run.stops.last().line == 13) && run.stops.last().frames == 2;
        step(name + ": step out comes back to the caller", out, run.halts());
        halts = run.stops.size();
        run.session->runTo(unit, 14);
        const bool to = halted(run, halts + 1) && run.stops.last().unit == unit && run.stops.last().line == 14;
        run.session->resume();
        ended(run);
        step(name + ": run to a line, then to the end: the call completes with the changed value in its output",
             to && run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Completed && run.output == QStringList({"loop over", "count 5 loop done"}),
             run.halts() + "; " + run.end() + "; output " + run.output.join(" / "));
        finish(run);
    }

    // A package's initialization, of the specification and of the body,
    // is named as that in the stack
    {
        otherSession("create or replace package tora_dbg_smoke_init is\n  g_seen number := 1;\n  procedure touch;\nend;");
        otherSession("create or replace package body tora_dbg_smoke_init is\n"  // 1
                     "  g_ready number;\n"                                       // 2
                     "  procedure touch is\n"                                    // 3
                     "  begin\n"                                                 // 4
                     "    g_seen := g_seen + 1;\n"                               // 5
                     "  end;\n"                                                  // 6
                     "begin\n"                                                   // 7
                     "  g_ready := 1;\n"                                         // 8
                     "end;");
        otherSession("alter package tora_dbg_smoke_init compile debug");
        Run run;
        make(run);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE"}, 2);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE BODY"}, 8);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE BODY"}, 5);
        toDebugCall touching;
        touching.text = "begin\n  tora_dbg_smoke_init.touch;\nend;";
        run.session->start(touching);
        QStringList tops;
        for (int i = 0; i < 3; ++i)
        {
            if (!halted(run, i + 1))
                break;
            run.haveFrames = false;
            run.session->requestStack();
            waitUntil([&] { return run.haveFrames; }, 30);
            tops.append(QString("%1 %2:%3 [%4]").arg(run.frames.value(0).unit.type, run.frames.value(0).unit.name).arg(run.frames.value(0).line).arg(run.frames.value(0).routine));
            run.session->resume();
        }
        ended(run);
        step(name + ": the initialization of a package's specification and body is named as that in the stack, a procedure by its name",
             tops == QStringList({"PACKAGE TORA_DBG_SMOKE_INIT:2 [TORA_DBG_SMOKE_INIT (initialization)]",
                                  "PACKAGE BODY TORA_DBG_SMOKE_INIT:8 [TORA_DBG_SMOKE_INIT (initialization)]",
                                  "PACKAGE BODY TORA_DBG_SMOKE_INIT:5 [TOUCH]"}),
             tops.join(" | ") + "; " + run.halts() + "; " + run.end() + " " + run.failures.join(" | "));
        finish(run);
        otherSession("drop package tora_dbg_smoke_init");
    }

    // Exceptions: the same halts and controls as the other engine
    const QString failing = "begin\n  tora_dbg_smoke_exc(1);\nend;";
    auto exceptions = [&](Run &run, bool breakOn, const QList<int> &ignored, int onError) {
        make(run);
        if (onError)
            run.session->setErrorBreakpoint(onError);
        toDebugCall raising;
        raising.text = failing;
        raising.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        raising.breakOnExceptions = breakOn;
        raising.ignoredErrors = ignored;
        run.session->start(raising);
        for (int i = 0; i < 6 && run.outcomes.isEmpty(); ++i)
        {
            const int count = run.stops.size();
            waitUntil([&] { return run.stops.size() > count || !run.outcomes.isEmpty(); }, 60);
            if (!run.outcomes.isEmpty() || run.stops.size() <= count)
                break;
            run.session->resume();
        }
        ended(run);
    };
    {
        // At the first halt: the message with the number, and the CLOBs. A
        // CLOB longer than the database gives is marked so, never shown as
        // if it were whole, and not offered for a change the database refuses
        Run messages;
        make(messages);
        toDebugCall raising;
        raising.text = failing;
        raising.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        raising.breakOnExceptions = true;
        messages.session->start(raising);
        const bool atFirst = halted(messages, 1);
        if (atFirst)
            variables(messages, 0);
        toDebugValue whole, cut;
        for (const toDebugValue &value : std::as_const(messages.values))
        {
            if (value.name == "L_TEXT")
                whole = value;
            else if (value.name == "L_LONG")
                cut = value;
        }
        const QString said = atFirst ? messages.stops.first().exception : QString();
        step(name + ": the halt for an exception gives the database's message with the number",
             said.startsWith("ORA-01476: ") && said.size() > 14, said.isEmpty() ? messages.end() : said);
        step(name + ": a CLOB that fits is shown whole; of a longer one the start, marked as cut with its length, and not changeable",
             whole.text == QString(100, 'x') && whole.note.isEmpty() && cut.text.startsWith(QString(100, 'y')) && cut.text.endsWith(QChar(0x2026))
                 && cut.text.size() < 301 && cut.type.contains("300") && !cut.note.isEmpty() && !cut.changeable && !whole.changeable,
             QString("L_TEXT %1 characters, note '%2'; L_LONG %3 characters, type %4, note '%5'").arg(whole.text.size()).arg(whole.note).arg(cut.text.size()).arg(cut.type, cut.note));
        messages.session->stop();
        ended(messages);
        finish(messages);
    }
    {
        Run both;
        exceptions(both, true, {}, 0);
        step(name + ": an exception halts on the line that raises it, handled or not; the handler's line is told; the unhandled one ends the run",
             both.stops.size() == 2 && both.stops.at(0).reason == toDebugStop::Exception && both.stops.at(0).line == 6 && both.stops.at(0).exception.startsWith("ORA-01476")
                 && both.stops.at(1).line == 11 && both.stops.at(1).exception.startsWith("ORA-06502") && both.handled == QStringList{"ORA-01476 at 8"}
                 && both.outcomes.size() == 1 && both.outcomes.first().kind == toDebugOutcome::Failed && both.outcomes.first().error.startsWith("ORA-06502"),
             both.halts() + "; handled " + both.handled.join(", ") + "; " + both.end());
        finish(both);
        Run ignoring, off, onError;
        exceptions(ignoring, true, {1476}, 0);
        exceptions(off, false, {}, 0);
        exceptions(onError, false, {}, 1476);
        step(name + ": an ignored error goes on, the switch off halts for none, a breakpoint on an error halts for that one",
             ignoring.stops.size() == 1 && ignoring.stops.first().line == 11 && off.stops.isEmpty() && onError.stops.size() == 1
                 && onError.stops.first().line == 6 && onError.stops.first().breakpoint != 0,
             QString("ignoring 1476: %1; off: %2; on 1476: %3").arg(ignoring.halts(), off.halts(), onError.halts()));
        finish(ignoring);
        finish(off);
        finish(onError);
    }

    // Pause halts running code; Stop ends it from the halt
    {
        Run run;
        make(run);
        toDebugCall busy;
        busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
        run.session->start(busy);
        waitUntil([&] { return run.session->state() == toDebugSession::Running; }, 30);
        wait(700);
        run.session->pause();
        const bool paused = halted(run, 1) && run.stops.first().reason == toDebugStop::Pause && run.stops.first().unit == package;
        QElapsedTimer stopping;
        stopping.start();
        run.session->stop();
        ended(run, 35);
        step(name + ": Pause halts running code at a line of a unit, and Stop ends the run from there",
             paused && run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Stopped,
             run.halts() + "; " + run.end() + QString("; stop took %1 ms").arg(stopping.elapsed()));
        finish(run);
    }

    // Stop while the code waits for a row another session has locked, and
    // a pause that cannot be answered until then
    {
        otherSession("create table tora_dbg_smoke_lock (id number primary key)");
        QString held;
        bool waited = false, stoppedInTime = false;
        qint64 stopTook = -1;
        Run run;
        make(run);
        try
        {
            toConnectionSubLoan holder(*m_connection);
            {
                toQuery insert(holder, "insert into tora_dbg_smoke_lock values (1)", toQueryParams());
                insert.eof();
                toQuery commit(holder, "commit", toQueryParams());
                commit.eof();
                toQuery lock(holder, "update tora_dbg_smoke_lock set id = id where id = 1", toQueryParams());
                lock.eof();
            }
            toDebugCall blocked;
            blocked.text = "begin\n  update tora_dbg_smoke_lock set id = id where id = 1;\nend;";
            run.session->start(blocked);
            waitUntil([&] { return !run.outcomes.isEmpty(); }, 2);
            run.session->pause();
            waitUntil([&] { return run.sql || !run.outcomes.isEmpty(); }, 5);
            waited = run.outcomes.isEmpty() && run.stops.isEmpty();
            QElapsedTimer stopping;
            stopping.start();
            run.session->stop();
            stoppedInTime = ended(run, 35);
            stopTook = stopping.elapsed();
            holder->rollback();
        }
        catch (const QString &problem)
        {
            held = problem;
        }
        const bool stoppedRight = run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Stopped;
        const QString stoppedText = run.end();
        const bool said = run.sql;
        // The session goes on: a run after it completes
        run.outcomes.clear();
        run.session->start(call);
        ended(run);
        const bool after = run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Completed;
        step(name + ": in a wait for a row lock Pause says that SQL runs, Stop ends the run as stopped, and the next run completes",
             held.isEmpty() && waited && said && stoppedInTime && stoppedRight && after,
             QString("%1waiting: %2; said SQL runs: %3; stop took %4 ms, %5; next run %6")
                 .arg(held.isEmpty() ? QString() : "lock: " + held + "; ").arg(waited ? "yes" : "no").arg(said ? "yes" : "no").arg(stopTook).arg(stoppedText, run.end()));
        finish(run);
        otherSession("drop table tora_dbg_smoke_lock purge");
    }
    return true;
}

void toSmokeTest::debuggerWindowTest(const QString &owner)
{
    const QString name = "PL/SQL Debugger window";
    m_doing = name;
    // The dialogs of this step, answered here: the question to compile for
    // debugging (yes), the call's parameters (P_IN = 2), a watch's name
    QStringList asked;
    QTimer answer;
    answer.setInterval(20);
    connect(&answer, &QTimer::timeout, this, [&]() {
        QWidget *dialog = toQuestion::open();
        if (!dialog || dialog->property("smokeSeen").toBool())
            return;
        dialog->setProperty("smokeSeen", true);
        if (QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
        {
            asked.append(box->objectName() + ": " + box->text());
            if (box->objectName() == "debuggerCloseRunning" || box->objectName() == "debuggerCloseUncommitted")
            {
                // End the run / roll back, and close
                for (QAbstractButton *button : box->buttons())
                    if (box->buttonRole(button) == QMessageBox::AcceptRole && box->objectName() == "debuggerCloseRunning")
                        QTimer::singleShot(0, button, &QAbstractButton::click);
                    else if (box->buttonRole(button) == QMessageBox::DestructiveRole)
                        QTimer::singleShot(0, button, &QAbstractButton::click);
                return;
            }
            if (box->objectName() == "debuggerCompileQuestion")
            {
                // By the result, as the system's own dialog on macOS gives it
                QTimer::singleShot(0, box, [box] { box->done(QMessageBox::Ok); });
                return;
            }
            box->reject();
        }
        else if (auto *call = qobject_cast<toDebugCallDialog*>(dialog))
        {
            asked.append("call dialog");
            if (QTableWidget *grid = call->findChild<QTableWidget*>("debugCallParameters"))
                for (int row = 0; row < grid->rowCount(); ++row)
                    if (grid->item(row, 0)->text() == "P_IN")
                        grid->item(row, 3)->setText("2");
            QTimer::singleShot(0, call, &QDialog::accept);
        }
        else if (auto *number = qobject_cast<QInputDialog*>(dialog); number && number->objectName() == "debuggerErrorBreakpointNumber")
        {
            asked.append("error breakpoint asked");
            number->setTextValue("ORA-01476");
            QTimer::singleShot(0, number, &QDialog::accept);
        }
        else if (auto *chooser = qobject_cast<QInputDialog*>(dialog); chooser && chooser->objectName() == "debuggerRoutineChooser")
        {
            // Which routine Run offers: noted, and not run
            asked.append("routine offered: " + chooser->textValue() + " of " + chooser->comboBoxItems().join(","));
            QTimer::singleShot(0, chooser, &QDialog::reject);
        }
        else if (auto *input = qobject_cast<QInputDialog*>(dialog))
        {
            asked.append("input: " + input->labelText());
            input->setTextValue("l_name");
            QTimer::singleShot(0, input, &QDialog::accept);
        }
        else if (QDialog *other = qobject_cast<QDialog*>(dialog))
        {
            asked.append(QString("other: ") + dialog->metaObject()->className());
            other->reject();
        }
    });
    answer.start();

    toDebugger *window = toDebugger::of(*m_connection);
    if (!window)
    {
        step(name + ": opened", false, "no window: the connection is not the current one");
        return;
    }
    auto statusText = [&] {
        QLabel *status = window->findChild<QLabel*>("debuggerStatus");
        return status ? status->text() : QString();
    };
    auto action = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };

    // A unit compiled without debug information: the question, then the compile
    otherSession("alter function tora_dbg_smoke_fn compile");
    const QString before = otherSession("select plsql_debug from user_plsql_object_settings where name = 'TORA_DBG_SMOKE_FN'");
    window->debug({owner, "TORA_DBG_SMOKE_FN", "FUNCTION"}, QString());
    waitUntil([&] { return statusText().contains("compiled with debug information") || statusText().contains("failed"); }, 30);
    const QString after = otherSession("select plsql_debug from user_plsql_object_settings where name = 'TORA_DBG_SMOKE_FN'");
    const bool questioned = asked.size() == 1 && asked.first().startsWith("debuggerCompileQuestion") && asked.first().contains("ORA-04068");
    step(name + ": a unit without debug information: asked, naming what it changes, then compiled for debugging",
         before == "FALSE" && questioned && after == "TRUE",
         QString("plsql_debug before %1, after %2; status: %3; asked: %4").arg(before, after, statusText(), QString(asked.join(" | ")).replace('\n', ' ')));

    // A unit that does not compile: the compile for debugging says so
    asked.clear();
    otherSession("create or replace procedure tora_dbg_e_gone as begin null; end;");
    otherSession("create or replace procedure tora_dbg_e_bad as begin tora_dbg_e_gone; end;");
    otherSession("drop procedure tora_dbg_e_gone");
    window->debug({owner, "TORA_DBG_E_BAD", "PROCEDURE"}, QString());
    waitUntil([&] { return statusText().contains("TORA_DBG_E_BAD compiled") || statusText().contains("failed"); }, 30);
    const QString badSaid = statusText();
    step(name + ": a unit that does not compile: the compile for debugging says that it has errors",
         badSaid.contains("compiled with errors") && !badSaid.contains("Set breakpoints"),
         QString("status: %1; asked: %2").arg(badSaid, QString(asked.join(" | ")).replace('\n', ' ').left(200)));
    otherSession("drop procedure tora_dbg_e_bad");

    // The procedure: its source, a breakpoint from the margin, the call
    asked.clear();
    window->debug({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, QString());
    toDebugText *source = nullptr;
    waitUntil([&] {
        for (toDebugText *editor : window->findChildren<toDebugText*>("debuggerSource"))
            if (editor->property("debugUnit").value<toDebugUnit>().name == "TORA_DBG_SMOKE")
                source = editor;
        return source != nullptr;
    }, 30);
    if (!source)
    {
        step(name + ": the source of the unit is shown", false, "no editor; asked: " + asked.join(" | ") + "; status: " + statusText());
        toWorkSpaceSingle::Instance().closeToolWidget(window);
        return;
    }
    // A real click on the line number of line 11 (Toad: the gutter toggles)
    QTreeWidget *breakpoints = window->findChild<QTreeWidget*>("debuggerBreakpoints");
    // The point of a line: the editor says which line is under each height
    auto pointOf = [source](int line) {
        // Off screen the editor may show two or three lines: that line on top
        source->setFirstVisibleLine(line - 1);
        QApplication::processEvents();
        const long x = source->marginWidth(0) + source->marginWidth(1) + source->marginWidth(2) + 8;
        for (int y = 1; y < source->viewport()->height(); ++y)
        {
            const long position = source->SendScintilla(QsciScintilla::SCI_POSITIONFROMPOINT, x, long(y));
            if (position >= 0 && source->SendScintilla(QsciScintilla::SCI_LINEFROMPOSITION, position) == line - 1)
                return QPoint(3, y + 2);
        }
        return QPoint(-1, -1);
    };
    auto clickMargin = [&](int line) {
        const QPoint at = pointOf(line);
        QMouseEvent press(QEvent::MouseButtonPress, at, source->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(source->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, at, source->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(source->viewport(), &release);
        QApplication::processEvents();
    };
    auto listed = [&] { return breakpoints ? breakpoints->topLevelItemCount() : -1; };
    clickMargin(11);
    const bool marked = source->markersAtLine(10) != 0 && listed() == 1;
    step(name + ": the source is shown, without a question for a unit compiled for debugging, and a click on a line number sets a breakpoint",
         asked.isEmpty() && source->text().contains("l_count") && marked,
         QString("asked: %1; markers at line 11: %2; breakpoints listed: %3").arg(asked.join(" | ")).arg(source->markersAtLine(10)).arg(listed()));

    // Toggle Breakpoint in the context menu of that line clears it; a click sets it again
    {
        bool found = false;
        QTimer::singleShot(300, [&found] {
            if (auto *menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()))
            {
                for (QAction *entry : menu->actions())
                    if (entry->objectName() == "debuggerMenuBreakpoint")
                    {
                        found = true;
                        entry->trigger();
                    }
                menu->close();
            }
        });
        const QPoint at = pointOf(11) + QPoint(source->marginWidth(0) + source->marginWidth(1) + source->marginWidth(2) + 20, 0);
        QContextMenuEvent menuEvent(QContextMenuEvent::Mouse, at, source->viewport()->mapToGlobal(at));
        QApplication::sendEvent(source->viewport(), &menuEvent);
        QApplication::processEvents();
        const int afterMenu = listed();
        const bool cleared = found && afterMenu == 0 && source->markersAtLine(10) == 0;
        clickMargin(11);
        step(name + ": Toggle Breakpoint in the context menu clears it, and a click sets it again",
             cleared && listed() == 1,
             QString("menu entry: %1; listed after the menu: %2, after the click: %3").arg(found ? "found" : "missing").arg(afterMenu).arg(listed()));
    }

    action("debuggerRun")->trigger();
    waitUntil([&] { return statusText().startsWith("At a breakpoint") || statusText().contains("ended") || statusText().contains("failed"); }, 60);
    QTreeWidget *stack = window->findChild<QTreeWidget*>("debuggerStack");
    QTreeWidget *variables = window->findChild<QTreeWidget*>("debuggerVariables");
    QPlainTextEdit *output = window->findChild<QPlainTextEdit*>("debuggerOutput");
    auto valueIn = [](QTreeWidget *tree, const QString &named) {
        for (int index = 0; tree && index < tree->topLevelItemCount(); ++index)
            if (tree->topLevelItem(index)->text(0) == named)
                return tree->topLevelItem(index)->text(1);
        return QString("(missing)");
    };
    waitUntil([&] { return valueIn(variables, "L_COUNT") == "3"; }, 30);
    const bool atBreakpoint = statusText().startsWith("At a breakpoint") && statusText().endsWith("line 11");
    // The current line: the breakpoint's dot, and the line's color and arrow over it
    const unsigned markedNow = source->markersAtLine(10);
    const bool lineShown = markedNow != 0 && (markedNow & (markedNow - 1)) != 0 && std::popcount(markedNow) >= 3;
    const bool steppable = action("debuggerStepOver")->isEnabled() && action("debuggerStop")->isEnabled() && !action("debuggerRun")->isEnabled();
    step(name + ": Run asks for the parameters, halts at the breakpoint, and shows the stack, the values and the output so far",
         asked.contains("call dialog") && atBreakpoint && lineShown && stack && stack->topLevelItemCount() == 2 && valueIn(variables, "L_COUNT") == "3"
             && output && output->toPlainText().contains("loop over") && steppable,
         QString("markers on the line %7; asked: %1; status: %2; frames %3; L_COUNT %4; output: %5; step over on %6")
             .arg(asked.join(" | "), statusText()).arg(stack ? stack->topLevelItemCount() : -1).arg(valueIn(variables, "L_COUNT"), output ? output->toPlainText().replace('\n', " / ") : QString())
             .arg(steppable ? "yes" : "no").arg(markedNow, 0, 2));
    {
        // With JDWP the lines come when the run ends, and the Output says so
        // at the first halt; with DBMS_DEBUG they are there and nothing is said
        QLabel *engine = window->findChild<QLabel*>("debuggerEngine");
        const bool jdwp = engine && engine->text().startsWith("Engine: JDWP");
        const bool noted = output && output->toPlainText().contains("DBMS_OUTPUT of this run is shown when it ends");
        step(name + ": the Output says at a halt that DBMS_OUTPUT comes at the end of the run, with the engine that cannot read it before",
             engine && jdwp == noted, QString("%1; said: %2").arg(engine ? engine->text() : QString("(no label)"), noted ? "yes" : "no"));
    }

    // A value of several lines keeps its row one line high: the line
    // break as a mark, the lines themselves in the tooltip
    {
        QTreeWidgetItem *two = nullptr;
        for (int index = 0; variables && index < variables->topLevelItemCount(); ++index)
            if (variables->topLevelItem(index)->text(0) == "L_TWO")
                two = variables->topLevelItem(index);
        step(name + ": a value of two lines is one line in the Variables, the break marked, and whole in its tooltip",
             two && two->text(1) == QString("one") + QChar(0x21B5) + "two" && two->toolTip(1).startsWith("one\ntwo"),
             two ? QString("row: %1; tooltip: %2").arg(two->text(1), two->toolTip(1)) : QString("no L_TWO among the variables"));
    }

    // A watch, read at once, and again at the next halt
    QTreeWidget *watches = window->findChild<QTreeWidget*>("debuggerWatches");
    action("debuggerWatch")->trigger();
    waitUntil([&] { return valueIn(watches, "l_name") == "start"; }, 30);
    const QString watched = valueIn(watches, "l_name");
    action("debuggerStepOver")->trigger();
    waitUntil([&] { return statusText().endsWith("line 12") && valueIn(watches, "l_name") == "loop done"; }, 30);
    step(name + ": a watch is read at once and at the next halt, after Step Over",
         watched == "start" && statusText().endsWith("line 12") && valueIn(watches, "l_name") == "loop done",
         QString("watch at the breakpoint %1, after the step %2; status: %3").arg(watched, valueIn(watches, "l_name"), statusText()));

    // The assistant may not run or step code in the debugger: refused by name, with a reason
    {
        QStringList refused, allowed;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, window))
        {
            for (const char *name : {"debuggerRun", "debuggerStepInto", "debuggerStepOver", "debuggerStepOut", "debuggerRunToCursor", "debuggerResume"})
                if (found.action && found.action->objectName() == QLatin1String(name))
                    (toAssistantTools::actionRefused(found.described).contains("PL/SQL Debugger") ? refused : allowed).append(name);
        }
        step(name + ": the assistant is refused Run, Run to Cursor, Resume and the steps, with the reason",
             refused.size() == 6 && allowed.isEmpty(),
             QString("refused: %1; not refused: %2").arg(refused.join(", "), allowed.join(", ")));
    }

    // The assistant reads the halted run as text, sets and takes away a
    // breakpoint, and drives the run on a Development connection only
    bool resumedByTool = false;
    {
        toWorkSpaceSingle::Instance().setCurrentTool(window);
        const toAssistantPermissions was = toAssistantPermissions::of(*m_connection);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto tool = [&](const char *toolName, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *found = toAssistantTools::find(toolName))
                found->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 30000; waited += 50)
                wait(50);
            if (!answered)
                result.insert("error", "no answer");
            return result;
        };
        const auto text = [](const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); };
        const QJsonObject state = tool("debugger_state", QJsonObject());
        step(name + ": the assistant reads a halted run as text - status, line, variables, watches, breakpoints",
             state.value("run").toString() == "halted" && state.value("line").toInt() == 12 && state.value("status").toString().endsWith("line 12")
                 && !state.value("variables").toArray().isEmpty() && text(state).contains("loop done") && state.value("breakpoints").toArray().size() == 1,
             text(state).left(900));

        const int listedBefore = int(window->session()->breakpoints().size());
        const QString unit = state.value("unit").toString();
        const QJsonObject set = tool("debugger_breakpoint", QJsonObject { { "unit", unit }, { "line", 12 } });
        waitUntil([&] { return window->session()->breakpoints().size() == listedBefore + 1; }, 20);
        const int listedWith = int(window->session()->breakpoints().size());
        const QJsonObject taken = tool("debugger_breakpoint", QJsonObject { { "unit", unit }, { "line", 12 }, { "set", false } });
        waitUntil([&] { return window->session()->breakpoints().size() == listedBefore; }, 20);
        const QJsonObject none = tool("debugger_breakpoint", QJsonObject { { "unit", unit }, { "line", 3 }, { "set", false } });
        step(name + ": the assistant sets a breakpoint by unit and line and takes it away; one that is not there is said",
             set.value("done").toBool() && listedWith == listedBefore + 1 && taken.value("done").toBool()
                 && window->session()->breakpoints().size() == listedBefore && none.contains("error"),
             QString("unit %1; set %2 (%3 listed); taken %4 (%5 listed); not there: %6").arg(unit, text(set)).arg(listedWith)
                 .arg(text(taken)).arg(window->session()->breakpoints().size()).arg(text(none)));

        // the Log tab: the debugger's lines of the log and no others, its switch, and what the assistant is told
        {
            QCheckBox *logOn = window->findChild<QCheckBox*>("debuggerLogHere");
            QPlainTextEdit *lines = window->findChild<QPlainTextEdit*>("debuggerLogLines");
            const bool wasOn = toDebugLog::enabled();
            if (logOn && !logOn->isChecked())
                logOn->click();
            const bool on = toDebugLog::enabled();
            toLog::instance().append("12:00:00.000 [smoke] debugger smoke test: a line for the Log tab");
            toLog::instance().append("another part of the program: not the debugger's");
            waitUntil([&] { return lines && lines->toPlainText().contains("a line for the Log tab"); }, 5);
            const QString shown = lines ? lines->toPlainText() : QString();
            const QJsonArray toldLines = tool("debugger_state", QJsonObject()).value("log").toArray();
            QString told;
            for (const QJsonValue &line : toldLines)
                told += line.toString() + '\n';
            if (logOn)
                logOn->click();
            const bool off = !toDebugLog::enabled();
            const QString toldOff = tool("debugger_state", QJsonObject()).value("log").toString();
            step(name + ": the Log tab shows the debugger's lines and no others, its switch works, and the assistant is given them",
                 logOn && lines && on && off && shown.contains("a line for the Log tab") && !shown.contains("not the debugger's")
                     && told.contains("a line for the Log tab") && toldLines.size() <= 20 && toldOff.startsWith("off"),
                 QString("switch %1, lines %2; on %3, off %4; shown %5 characters; told %6; told when off: %7").arg(logOn ? "found" : "missing", lines ? "found" : "missing")
                     .arg(on).arg(off).arg(shown.size()).arg(told.right(80), toldOff));
            if (wasOn != toDebugLog::enabled())
                toDebugLog::setEnabled(wasOn);
        }

        // Production: refused, nothing runs. Development: Resume by the tool runs to the end.
        toAssistantPermissions marked = was;
        marked.type = toAssistantContext::Production;
        marked.store(*m_connection);
        const QJsonObject refusedRun = tool("trigger_action", QJsonObject { { "id", "debuggerResume" } });
        const QJsonObject refusedPoint = tool("debugger_breakpoint", QJsonObject { { "unit", unit }, { "line", 12 } });
        const bool stillHalted = statusText().endsWith("line 12");
        marked.type = toAssistantContext::Development;
        marked.store(*m_connection);
        const QJsonObject drove = tool("trigger_action", QJsonObject { { "id", "debuggerResume" } });
        resumedByTool = drove.value("done").toBool();
        was.store(*m_connection);
        step(name + ": on Production the assistant is refused Resume and breakpoints and the run stays halted; on Development Resume is done",
             refusedRun.contains("error") && refusedPoint.contains("error") && stillHalted && resumedByTool,
             QString("Production: %1; %2; halted still: %3. Development: %4").arg(text(refusedRun), text(refusedPoint)).arg(stillHalted).arg(text(drove)));
        delete session.data();
    }

    // To the end: what the call gave back, by the parameter's name
    if (!resumedByTool)
        action("debuggerResume")->trigger();
    waitUntil([&] { return action("debuggerRun")->isEnabled(); }, 60);
    const QString shown = output ? output->toPlainText() : QString();
    step(name + ": Resume runs to the end, and the OUT value is shown by its parameter's name",
         shown.contains("--- The run completed.") && shown.contains("P_OUT = loop done") && !action("debuggerStepOver")->isEnabled() && !action("debuggerStop")->isEnabled(),
         QString("output: %1; status: %2").arg(QString(shown).replace('\n', " / "), statusText()));

    // A run a failed step left halted is ended first; a question on closing is answered
    m_doing = name + ": closing";
    if (action("debuggerStop")->isEnabled())
    {
        action("debuggerStop")->trigger();
        waitUntil([&] { return action("debuggerRun")->isEnabled(); }, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(500);

    // The next debugger window of the connection has the breakpoint again (Toad)
    m_doing = name + ": opened again";
    toDebugger *again = toDebugger::of(*m_connection);
    QTreeWidget *keptList = again ? again->findChild<QTreeWidget*>("debuggerBreakpoints") : nullptr;
    const bool kept = keptList && keptList->topLevelItemCount() == 1 && keptList->topLevelItem(0)->text(1) == "11";
    step(name + ": the breakpoints are there again in the next debugger window",
         kept,
         keptList ? QString("listed: %1").arg(keptList->topLevelItemCount()) : QString("no window"));
    // Break on ORA-... in the Breakpoints tab: asked for the number, listed by it
    if (again)
    {
        m_doing = name + ": a breakpoint on an error";
        asked.clear();
        if (auto *button = again->findChild<QPushButton*>("debuggerErrorBreakpoint"))
            button->click();
        QApplication::processEvents();
        QStringList rows;
        if (keptList)
            for (int row = 0; row < keptList->topLevelItemCount(); ++row)
                rows.append(keptList->topLevelItem(row)->text(0));
        const bool listed = rows.contains("Break on ORA-01476");
        // the button's text whole, the unit column as wide as its names
        auto *button = again->findChild<QPushButton*>("debuggerErrorBreakpoint");
        // laid out only when its tab is in front
        if (keptList)
            for (QWidget *up = keptList->parentWidget(); up; up = up->parentWidget())
                if (auto *tabs = qobject_cast<QTabWidget*>(up))
                {
                    tabs->setCurrentWidget(keptList->parentWidget());
                    break;
                }
        QApplication::processEvents();
        bool wide = button && button->width() >= button->sizeHint().width();
        if (keptList)
            for (int row = 0; row < keptList->topLevelItemCount(); ++row)
                wide = wide && keptList->columnWidth(0) >= keptList->fontMetrics().horizontalAdvance(keptList->topLevelItem(row)->text(0));
        // and removed again with the list's Remove Breakpoint
        if (listed)
        {
            keptList->setCurrentItem(keptList->findItems("Break on ORA-01476", Qt::MatchExactly).value(0));
            if (QAction *remove = again->findChild<QAction*>("debuggerRemoveBreakpoint"))
                remove->trigger();
        }
        const bool removed = keptList && keptList->findItems("Break on ORA-01476", Qt::MatchExactly).isEmpty();
        step(name + ": Break on ORA-... asks for the number, lists the breakpoint by it, and Remove takes it away; button and names not cut",
             listed && removed && wide, QString("asked: %1; listed: %2; removed: %3; widths %4 (button %5 of %6, column %7, page %8)").arg(asked.join(" | "), rows.join(", ")).arg(removed ? "yes" : "no").arg(wide ? "ok" : "cut")
                 .arg(button ? button->width() : -1).arg(button ? button->sizeHint().width() : -1).arg(keptList ? keptList->columnWidth(0) : -1).arg(keptList ? keptList->width() : -1));
    }

    // Run on a package asks which routine to call, offering the one the
    // cursor is in (TWICE, body lines 6-9), and again at the next Run
    if (again)
    {
        m_doing = name + ": a package's routine";
        again->debug({owner, "TORA_DBG_SMOKE_PKG", "PACKAGE"}, QString(), 0, false);
        toDebugText *body = nullptr;
        waitUntil([&] {
            for (toDebugText *editor : again->findChildren<toDebugText*>("debuggerSource"))
                if (editor->property("debugUnit").value<toDebugUnit>().type == "PACKAGE BODY" && editor->text().contains("twice"))
                    body = editor;
            return body != nullptr;
        }, 30);
        QStringList offers;
        if (body)
        {
            if (auto *tabs = qobject_cast<QTabWidget*>(body->parentWidget() ? body->parentWidget()->parentWidget() : nullptr))
                tabs->setCurrentWidget(body);
            body->setCursorPosition(7, 4);
            for (int round = 0; round < 2; ++round)
            {
                asked.clear();
                again->findChild<QAction*>("debuggerRun")->trigger();
                waitUntil([&] { return !asked.isEmpty(); }, 30);
                offers.append(asked.join(" | "));
                waitUntil([&] { return again->findChild<QAction*>("debuggerRun")->isEnabled(); }, 10);
            }
        }
        step(name + ": Run on a package asks which routine to call, offering the one the cursor is in, each time",
             offers.size() == 2 && offers.at(0).startsWith("routine offered: TWICE of ") && offers.at(0).contains("BUMP") && offers.at(1).startsWith("routine offered: TWICE"),
             body ? offers.join(" // ") : QString("the body is not shown"));
        toWorkSpaceSingle::Instance().closeToolWidget(again);
        wait(500);
    }
    answer.stop();
}

// Debug in the SQL Editor (docs/DEBUG-FROM-EDITOR.md): the block at the
// cursor runs in the debugger window and halts on entry to the stored
// routines it calls, before their declarations run. On the test's own units.
void toSmokeTest::debuggerEditorTest(const QString &owner, bool jdwpWorks)
{
    const QString name = "SQL Editor, Debug";
    m_doing = name;
    // Line numbers below are those of the stored source
    const QString effect =
        "create or replace function tora_dbg_smoke_edf(p in varchar2) return varchar2 is\n"  // 1
        "begin\n"
        "  dbms_application_info.set_client_info('decl:' || p);\n"
        "  return p;\n"
        "end;";
    const QString procedure =
        "create or replace procedure tora_dbg_smoke_ed(p in varchar2, p_out out varchar2) is\n"  // 1
        "  l_init varchar2(60) := tora_dbg_smoke_edf(p);\n"                                       // 2
        "begin\n"                                                                                 // 3
        "  dbms_application_info.set_client_info('body:' || p);\n"                                // 4
        "  dbms_output.put_line('ed ' || p);\n"                                                   // 5
        "  p_out := upper(p);\n"                                                                  // 6
        "end;";
    const QString spec = "create or replace package tora_dbg_smoke_edk is\n  procedure r(p in number);\n  procedure r(p in varchar2);\nend;";
    const QString body =
        "create or replace package body tora_dbg_smoke_edk is\n"  // 1
        "  procedure r(p in number) is\n"                         // 2
        "  begin\n"                                               // 3
        "    dbms_output.put_line('edk number ' || p);\n"        // 4
        "  end;\n"                                                // 5
        "  procedure r(p in varchar2) is\n"                       // 6
        "  begin\n"                                               // 7
        "    dbms_output.put_line('edk text ' || p);\n"          // 8
        "  end;\n"                                                // 9
        "end;";
    const QString plain =
        "create or replace procedure tora_dbg_smoke_en(p in varchar2) is\n"
        "begin\n"
        "  dbms_output.put_line('en ' || p);\n"
        "end;";
    auto dropAll = [&] {
        otherSession("drop procedure tora_dbg_smoke_ed");
        otherSession("drop function tora_dbg_smoke_edf");
        otherSession("drop package tora_dbg_smoke_edk");
        otherSession("drop procedure tora_dbg_smoke_en");
        otherSession("drop table tora_dbg_smoke_edt purge");
    };
    // what a run that was killed left behind
    dropAll();
    QStringList made;
    for (const QString &sql : {effect, procedure, spec, body, plain, QString("create table tora_dbg_smoke_edt (n number)"),
                               QString("alter function tora_dbg_smoke_edf compile debug"), QString("alter procedure tora_dbg_smoke_ed compile debug"),
                               QString("alter package tora_dbg_smoke_edk compile debug"),
                               QString("alter procedure tora_dbg_smoke_en compile plsql_debug = false plsql_optimize_level = 2")})
    {
        const QString said = otherSession(sql);
        if (said.startsWith("error: "))
            made.append(said);
    }
    if (!made.isEmpty())
    {
        step(name + ": units made", false, made.join(" | "));
        dropAll();
        return;
    }

    // The dialogs, answered by what the step wants
    QStringList asked;
    QString compileAnswer = "cancel", nothingAnswer = "cancel", uncommittedAnswer = "cancel", bindsAnswer = "accept";
    QTimer answer;
    answer.setInterval(20);
    connect(&answer, &QTimer::timeout, this, [&]() {
        QWidget *dialog = toQuestion::open();
        if (!dialog || dialog->property("smokeSeen").toBool())
            return;
        dialog->setProperty("smokeSeen", true);
        if (QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
        {
            asked.append(box->objectName());
            const QString wanted = box->objectName() == "debuggerBlockCompileQuestion" ? compileAnswer
                                 : box->objectName() == "debuggerNothingHalts"           ? nothingAnswer
                                 : box->objectName() == "worksheetDebugUncommitted"      ? uncommittedAnswer
                                                                                         : QString("cancel");
            QAbstractButton *pick = nullptr;
            for (QAbstractButton *button : box->buttons())
            {
                const QString text = button->text().remove('&');
                if ((wanted == "compile" && text.startsWith("Compile")) || (wanted == "without" && text == "Run Without Compiling")
                    || (wanted == "anyway" && (text == "Run Anyway" || text == "Debug Anyway")))
                    pick = button;
            }
            if (pick)
                QTimer::singleShot(0, pick, &QAbstractButton::click);
            else
                QTimer::singleShot(0, box, &QDialog::reject);
        }
        else if (auto *binds = qobject_cast<toParamGet*>(dialog))
        {
            // every bind NULL, as the dialog offers them
            asked.append("binds");
            if (bindsAnswer == "cancel")
                QTimer::singleShot(0, binds, &QDialog::reject);
            else
                QTimer::singleShot(0, binds, &QDialog::accept);
        }
        else if (QDialog *other = qobject_cast<QDialog*>(dialog))
        {
            asked.append(QString("other: ") + dialog->metaObject()->className());
            QTimer::singleShot(0, other, &QDialog::reject);
        }
    });
    answer.start();
    m_answersOwn = true;

    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    toDebugger *window = toDebugger::of(*m_connection);
    QAction *debug = sheet ? sheet->findChild<QAction*>("worksheetDebug") : nullptr;
    if (!sheet || !window || !debug)
    {
        step(name + ": a SQL Editor with Debug and the debugger are open", false, QString("sheet %1, debugger %2, action %3").arg(sheet != nullptr).arg(window != nullptr).arg(debug != nullptr));
        m_answersOwn = false;
        dropAll();
        return;
    }
    auto statusText = [&] {
        QLabel *status = window->findChild<QLabel*>("debuggerStatus");
        return status ? status->text() : QString();
    };
    auto outputText = [&] {
        QPlainTextEdit *output = window->findChild<QPlainTextEdit*>("debuggerOutput");
        return output ? output->toPlainText() : QString();
    };
    auto windowAction = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };
    auto idle = [&] { return window->session() && window->session()->state() == toDebugSession::Idle; };
    auto temporaries = [&] {
        // breakpoints of the session the user did not set: none is left after a run
        int count = 0;
        for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
            count += breakpoint.unit.name.startsWith("TORA_DBG_SMOKE_E") ? 1 : 0;
        return count;
    };
    auto clientInfo = [&](const QString &tag) {
        return otherSession(QString("select listagg(client_info, ',') within group (order by client_info) from v$session where client_info like '%:%1'").arg(tag));
    };
    auto putText = [&](const QString &text, int line, int column) {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(text);
        sheet->editor()->setCursorPosition(line, column);
        waitUntil([&] { return sheet->editor()->statementsKnown(); }, 10);
        wait(600);  // Debug is lit 200 ms after the cursor stands
    };
    // At a halt the stepping actions wait until the stack and values are read
    auto settled = [&] {
        waitUntil([&] {
            return !window->session() || window->session()->state() != toDebugSession::Paused || window->session()->busyWith().isEmpty();
        }, 30);
    };
    // Debug on the text; then the run halts or ends
    auto run = [&](const QString &text, int line, int column) {
        asked.clear();
        putText(text, line, column);
        const int before = outputText().size();
        debug->trigger();
        waitUntil([&] {
            const QString status = statusText();
            return status.startsWith("On entry to") || status.startsWith("At a breakpoint") || status.startsWith("Halted") || status.contains("not run")
                   || (outputText().size() > before && idle() && (status.contains("completed") || status.contains("ended") || status.contains("without stopping")));
        }, 60);
        settled();
        return statusText();
    };
    auto toEnd = [&] {
        settled();
        if (!idle())
        {
            windowAction("debuggerResume")->trigger();
            waitUntil([&] { return idle() && windowAction("debuggerRun")->isEnabled(); }, 60);
        }
        wait(300);
    };

    // 1. Lit on a block or a CALL, greyed on a query, hidden with the debugger switched off
    {
        const QString text = "select 1 from dual;\n\nbegin\n  tora_dbg_smoke_ed('s1', :o);\nend;\n";
        putText(text, 0, 5);
        const bool onQuery = debug->isVisible() && !debug->isEnabled();
        sheet->editor()->setCursorPosition(3, 4);
        wait(600);
        const bool onBlock = debug->isEnabled();
        putText("call tora_dbg_smoke_ed('c', :o)", 0, 3);
        const bool onCall = debug->isEnabled();
        auto &configuration = toConfigurationNewSingle::Instance();
        configuration.setOption(ToConfiguration::Global::DebuggerEnabledBool, false);
        sheet->editor()->setCursorPosition(0, 1);
        wait(600);
        const bool hiddenOff = !debug->isVisible();
        configuration.setOption(ToConfiguration::Global::DebuggerEnabledBool, true);
        sheet->editor()->setCursorPosition(0, 2);
        wait(600);
        step(name + ": lit on a PL/SQL block and a CALL, greyed on a query, hidden with the debugger switched off",
             onQuery && onBlock && onCall && hiddenOff && debug->isVisible(),
             QString("query: visible %1 enabled %2; block %3; call %4; switched off hidden %5").arg(debug->isVisible()).arg(!onQuery).arg(onBlock).arg(onCall).arg(hiddenOff));
    }

    // 1b. A selection is judged by what it holds (F9 leaves the statement it
    // ran selected), and text put in without moving the cursor is judged anew
    {
        const QString text = "select 1 from dual;\n\nbegin\n  tora_dbg_smoke_ed('s1', :o);\nend;\n";
        putText(text, 0, 0);
        sheet->editor()->setSelection(0, 0, 0, 18);
        wait(600);
        const bool querySelected = debug->isVisible() && !debug->isEnabled() && !debug->toolTip().contains("selected PL/SQL");
        sheet->editor()->setSelection(2, 0, 4, 4);
        wait(600);
        const bool blockSelected = debug->isEnabled();
        sheet->editor()->setCursorPosition(0, 0);
        wait(600);
        const bool queryAt = !debug->isEnabled() && debug->toolTip().contains("is not one");
        // the same cursor position, other text: as write_editor puts it
        sheet->editor()->setText("begin\n  tora_dbg_smoke_ed('s1', :o);\nend;\n");
        sheet->editor()->setCursorPosition(0, 0);
        waitUntil([&] { return sheet->editor()->statementsKnown(); }, 10);
        wait(600);
        const bool replaced = debug->isEnabled();
        step(name + ": a selected query leaves Debug greyed, a selected block lights it, and text put in at the cursor is judged anew",
             querySelected && blockSelected && queryAt && replaced,
             QString("query selected: greyed %1; block selected: lit %2; query at the cursor: greyed with its reason %3; block put in at the same place: lit %4; tooltip now: %5")
                 .arg(querySelected).arg(blockSelected).arg(queryAt).arg(replaced).arg(debug->toolTip()));
    }

    // 2. A block calling the procedure: halts on its header, before its declaration runs
    {
        const QString text = "-- a comment first\nbegin\n  tora_dbg_smoke_ed('s2', :o);\nend;\n";
        const QString status = run(text, 2, 5);
        const QString effects = clientInfo("s2");
        const bool block = window->findChild<toDebugText*>("debuggerBlockSource") != nullptr;
        const QList<toDebugEntry> entries = window->entries();
        const bool listedNot = [&] {
            QTreeWidget *list = window->findChild<QTreeWidget*>("debuggerBreakpoints");
            if (!list)
                return false;
            for (int i = 0; i < list->topLevelItemCount(); i++)
                if (list->topLevelItem(i)->text(0).contains("TORA_DBG_SMOKE_E", Qt::CaseInsensitive)
                        && !list->topLevelItem(i)->text(2).startsWith("on entry"))
                    return false;
            return true;
        }();
        step(name + ": a block halts on entry to the procedure it calls, on its header line, before the procedure's declarations run",
             status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") && status.endsWith("line 1") && effects.isEmpty() && block && entries.size() == 1
                 && listedNot && asked.contains("binds"),
             QString("status: %1; client info at the halt [%2]; block tab %3; entries %4; listed as a breakpoint of the user's (not as a halt on entry): %5; asked %6")
                 .arg(status, effects).arg(block).arg(entries.size()).arg(!listedNot).arg(asked.join(",")));
        toEnd();
        QTreeWidget *stackList = window->findChild<QTreeWidget*>("debuggerStack");
        QTreeWidget *variableList = window->findChild<QTreeWidget*>("debuggerVariables");
        step(name + ": when the run has ended, the stack and the variables of its last halt are cleared",
             idle() && stackList && stackList->topLevelItemCount() == 0 && variableList && variableList->topLevelItemCount() == 0,
             QString("status: %1; stack rows %2; variable rows %3").arg(statusText())
                 .arg(stackList ? stackList->topLevelItemCount() : -1).arg(variableList ? variableList->topLevelItemCount() : -1));
        const QString output = outputText();
        step(name + ": Resume runs the block to its end: its output and the bind it wrote are shown, and no temporary breakpoint is left",
             output.contains("ed s2") && output.contains("    O = S2") && temporaries() == 0 && clientInfo("s2") == "body:s2",
             QString("temporaries left %1; client info %2; output: %3").arg(temporaries()).arg(clientInfo("s2"), QString(output.right(400)).replace('\n', " / ")));
    }

    // 3. The same block again; then Step Out goes back to the block's next line (DBMS_DEBUG)
    {
        const QString text = "begin\n  tora_dbg_smoke_ed('s3a', :o);\n  tora_dbg_smoke_ed('s3b', :o);\nend;";
        const QString first = run(text, 1, 3);
        windowAction("debuggerStepOut")->trigger();
        waitUntil([&] { return statusText().contains("anonymous block") || idle(); }, 30);
        settled();
        const QString out = statusText();
        QTabWidget *sources = window->findChild<QTabWidget*>("debuggerSources");
        const bool blockInFront = sources && sources->currentWidget() && sources->currentWidget()->objectName() == "debuggerBlockSource";
        windowAction("debuggerResume")->trigger();
        waitUntil([&] { return statusText().startsWith("On entry to") || idle(); }, 30);
        const QString second = statusText();
        const QString effects = clientInfo("s3b");
        toEnd();
        step(name + ": Step Out from the entry goes back to the block's next line, and Resume halts on entry to the second call",
             first.startsWith("On entry to") && out.contains("anonymous block") && out.endsWith("line 3") && blockInFront && second.startsWith("On entry to") && effects.isEmpty(),
             QString("first: %1; after Step Out: %2 (block tab in front %3); second: %4; client info then [%5]").arg(first, out).arg(blockInFront).arg(second, effects));
    }

    // 4. A package routine with two overloads: a temporary breakpoint on each, Oracle's choice halts
    {
        const QString status = run("begin\n  tora_dbg_smoke_edk.r(1);\nend;", 1, 5);
        QStringList lines;
        for (const toDebugEntry &entry : window->entries())
            lines.append(QString::number(entry.line));
        toEnd();
        step(name + ": a package routine with two overloads: both header lines are entry points, and the one called halts",
             status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_EDK.R") && status.endsWith("line 2") && lines.join(",") == "2,6" && outputText().contains("edk number 1"),
             QString("status: %1; entry lines %2").arg(status, lines.join(",")));
    }

    // 5. A breakpoint of the user's on the same line stays the user's
    {
        const int mine = window->session()->setBreakpoint({owner, "TORA_DBG_SMOKE_ED", "PROCEDURE"}, 1);
        const QString status = run("begin tora_dbg_smoke_ed('s5', :o); end;", 0, 3);
        toEnd();
        bool kept = false;
        for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
            kept = kept || (breakpoint.id == mine && breakpoint.enabled && breakpoint.line == 1);
        int count = 0;
        for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
            count += breakpoint.unit.name.startsWith("TORA_DBG_SMOKE_E") ? 1 : 0;
        window->session()->clearBreakpoint(mine);
        step(name + ": a breakpoint of the user's on an entry line halts the run and is left as it was",
             status.startsWith("At a breakpoint") && kept && count == 1, QString("status: %1; kept %2; breakpoints after the run %3").arg(status).arg(kept).arg(count));
    }

    // 6. CALL of a procedure and of a function INTO a bind
    {
        const QString procedureCall = run("call tora_dbg_smoke_ed('c6', :o)", 0, 3);
        toEnd();
        const bool procedureEnd = outputText().contains("ed c6");
        const QString functionCall = run("call tora_dbg_smoke_edf('f6') into :r", 0, 3);
        toEnd();
        step(name + ": CALL of a procedure and CALL of a function INTO a bind halt on entry, and the function's value is shown",
             procedureCall.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") && procedureEnd
                 && functionCall.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_EDF") && outputText().contains("    R = f6"),
             QString("procedure: %1; function: %2; output: %3").arg(procedureCall, functionCall, QString(outputText().right(300)).replace('\n', " / ")));
    }

    // 7. A unit without debug information: asked; Cancel runs nothing; without
    //    compiling, nothing halts: Cancel there runs nothing, Run Anyway runs it once
    {
        compileAnswer = "cancel";
        QString status = run("begin tora_dbg_smoke_en('n7a'); end;", 0, 3);
        const bool askedFirst = asked.contains("debuggerBlockCompileQuestion");
        const bool nothingRan = !outputText().contains("en n7a");
        compileAnswer = "without";
        nothingAnswer = "cancel";
        status = run("begin tora_dbg_smoke_en('n7b'); end;", 0, 3);
        const bool canceled = asked.contains("debuggerNothingHalts") && !outputText().contains("en n7b");
        nothingAnswer = "anyway";
        run("begin tora_dbg_smoke_en('n7c'); end;", 0, 3);
        waitUntil([&] { return idle() && outputText().contains("en n7c"); }, 30);
        const int times = int(outputText().count("en n7c"));
        step(name + ": a unit without debug information is offered for compiling; without it, Cancel runs nothing and Run Anyway runs the block once",
             askedFirst && nothingRan && canceled && times == 1, QString("asked first %1, nothing ran %2, canceled %3, ran %4 time(s); asked %5").arg(askedFirst).arg(nothingRan).arg(canceled).arg(times).arg(asked.join(",")));
        compileAnswer = "compile";
        status = run("begin tora_dbg_smoke_en('n7d'); end;", 0, 3);
        toEnd();
        const QString debugInfo = otherSession("select plsql_debug from user_plsql_object_settings where name = 'TORA_DBG_SMOKE_EN'");
        step(name + ": Compile with Debug Information and Continue compiles it, and the run halts on entry to it",
             debugInfo == "TRUE" && status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_EN"), QString("plsql_debug %1; status %2").arg(debugInfo, status));
        compileAnswer = "cancel";
        nothingAnswer = "cancel";
    }

    // 8. Debug information lost between the check and the run: the run ends without a halt, says so, and runs once
    {
        toTestBarrier::arm("debugger.blockplanned");
        asked.clear();
        putText("begin tora_dbg_smoke_ed('s8', :o); end;", 0, 3);
        debug->trigger();
        const bool held = waitUntil([&] { return toTestBarrier::reached("debugger.blockplanned"); }, 30);
        otherSession("alter procedure tora_dbg_smoke_ed compile plsql_debug = false plsql_optimize_level = 2");
        toTestBarrier::open("debugger.blockplanned");
        waitUntil([&] { return idle() && statusText().contains("without stopping"); }, 60);
        const QString status = statusText();
        const int times = int(outputText().count("ed s8"));
        otherSession("alter procedure tora_dbg_smoke_ed compile debug");
        step(name + ": a unit recompiled without debug information after the check: the run ends without a halt, says where it was to halt, and ran once",
             held && status.startsWith("The block ran without stopping. Expected entry points: " + owner + ".TORA_DBG_SMOKE_ED (line 1)") && times == 1 && temporaries() == 0,
             QString("held %1; status: %2; ran %3 time(s); temporaries %4").arg(held).arg(status).arg(times).arg(temporaries()));
    }

    // 8a. One run is prepared at a time: a second request, from another SQL
    //     Editor, while the first is looked up or compiled, runs nothing, and
    //     the first runs once with its own text, schema and binds
    {
        toWorksheet *other = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                other = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        QAction *otherDebug = other ? other->findChild<QAction*>("worksheetDebug") : nullptr;
        toResultSchema *otherSchema = other ? other->findChild<toResultSchema*>() : nullptr;
        auto second = [&](const QString &marker) {
            // the second request, in the other tab (its schema SYSTEM)
            toWorkSpaceSingle::Instance().setCurrentTool(other);
            other->editor()->setText(QString("begin\n  :s := sys_context('userenv', 'current_schema');\n  %1.tora_dbg_smoke_ed('%2', :o);\nend;").arg(owner, marker));
            other->editor()->setCursorPosition(2, 5);
            waitUntil([&] { return other->editor()->statementsKnown(); }, 10);
            wait(600);
            const bool lit = otherDebug->isEnabled();
            otherDebug->trigger();
            wait(1000);
            return lit && statusText().contains("being prepared");
        };
        QStringList wrong;
        if (!other || !otherDebug || !otherSchema)
            wrong << "no second SQL Editor";
        else
        {
            waitUntil([&] { return otherSchema->count() > 1; }, 20);
            otherSchema->setCurrentIndex(otherSchema->findText("SYSTEM"));
            emit otherSchema->activated(otherSchema->currentIndex());   // as a choice of the user
            QApplication::processEvents();
            // (a) held in the lookup
            toTestBarrier::arm("debugger.blockplanned");
            asked.clear();
            putText("begin\n  :s := sys_context('userenv', 'current_schema');\n  tora_dbg_smoke_ed('a8', :o);\nend;", 2, 5);
            const int before = int(outputText().count("Debug run of the block"));
            debug->trigger();
            const bool held = waitUntil([&] { return toTestBarrier::reached("debugger.blockplanned"); }, 30);
            const bool runGrey = !windowAction("debuggerRun")->isEnabled();
            const bool refused = second("b8");
            toTestBarrier::open("debugger.blockplanned");
            // the run starts after the plan's answer: idle until then, with Run grey
            auto halted = [&] { return statusText().startsWith("On entry to") || (idle() && windowAction("debuggerRun")->isEnabled()); };
            waitUntil(halted, 60);
            settled();
            QString blockText;
            if (toDebugText *shown = window->findChild<toDebugText*>("debuggerBlockSource"))
                blockText = shown->text();
            const QString status = statusText();
            toEnd();
            const QString output = outputText();
            const int runs = int(output.count("Debug run of the block")) - before;
            if (!held || !runGrey || !refused || !status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") || !blockText.contains("'a8'") || runs != 1
                || output.count("ed a8") != 1 || output.contains("ed b8") || !output.contains("    O = A8") || !output.contains(QString("    S = %1").arg(owner)))
                wrong << QString("lookup: held %1, Run grey %2, second refused %3, status %4, block shown a8 %5, runs %6, output %7")
                             .arg(held).arg(runGrey).arg(refused).arg(status).arg(blockText.contains("'a8'")).arg(runs)
                             .arg(QString(output.right(300)).replace('\n', " / "));
            // (b) held again after the compile question, while it compiles and looks again
            otherSession("alter procedure tora_dbg_smoke_ed compile plsql_debug = false plsql_optimize_level = 2");
            compileAnswer = "compile";
            toTestBarrier::arm("debugger.blockplanned");
            asked.clear();
            putText("begin\n  :s := sys_context('userenv', 'current_schema');\n  tora_dbg_smoke_ed('c8', :o);\nend;", 2, 5);
            const int beforeCompile = int(outputText().count("Debug run of the block"));
            debug->trigger();
            bool first = waitUntil([&] { return toTestBarrier::reached("debugger.blockplanned"); }, 30);
            toTestBarrier::open("debugger.blockplanned");
            toTestBarrier::arm("debugger.blockplanned");
            const bool again = waitUntil([&] { return toTestBarrier::reached("debugger.blockplanned"); }, 60);
            const bool refusedCompile = second("d8");
            toTestBarrier::open("debugger.blockplanned");
            waitUntil(halted, 90);
            settled();
            const QString compiled = statusText();
            toEnd();
            compileAnswer = "cancel";
            const QString after = outputText();
            const int compiledRuns = int(after.count("Debug run of the block")) - beforeCompile;
            if (!first || !again || !refusedCompile || !asked.contains("debuggerBlockCompileQuestion") || !compiled.startsWith("On entry to") || compiledRuns != 1
                || after.count("ed c8") != 1 || after.contains("ed d8"))
                wrong << QString("compile: held %1 and %2, second refused %3, asked %4, status %5, runs %6")
                             .arg(first).arg(again).arg(refusedCompile).arg(asked.join(",")).arg(compiled).arg(compiledRuns);
            // (c) and the next request is taken
            const QString next = run("begin tora_dbg_smoke_ed('e8', :o); end;", 0, 3);
            toEnd();
            if (!next.startsWith("On entry to"))
                wrong << "the next request: " + next;
        }
        if (other)
        {
            other->editor()->setText(QString());
            other->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(other);
            wait(300);
        }
        step(name + ": a second request while the first is looked up, or compiled, runs nothing; the first runs once with its own text, schema and binds",
             wrong.isEmpty(), wrong.join("; "));
    }

    // 8b. A breakpoint of the user's on an entry line that would not halt on
    //     the first hit (switched off, or waiting for a later hit) does not
    //     take the entry's place, and stays as it was
    {
        QStringList wrong;
        const toDebugUnit unit{owner, "TORA_DBG_SMOKE_ED", "PROCEDURE"};
        for (const QString &kind : {QString("switched off"), QString("halts at the 2nd hit")})
        {
            const int mine = kind == "switched off" ? window->session()->setBreakpoint(unit, 1) : window->session()->setBreakpoint(unit, 1, 2);
            if (kind == "switched off")
                window->session()->enableBreakpoint(mine, false);
            for (int round = 1; round <= 2; ++round)
            {
                const QString marker = QString("h%1%2").arg(kind == "switched off" ? 1 : 2).arg(round);
                const QString status = run(QString("begin tora_dbg_smoke_ed('%1', :o); end;").arg(marker), 0, 3);
                const QString effects = clientInfo(marker);
                toEnd();
                bool kept = false;
                for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
                    if (breakpoint.id == mine)
                        kept = breakpoint.line == 1 && breakpoint.enabled == (kind != "switched off") && breakpoint.hitCount == (kind == "switched off" ? 0 : 2);
                if (!status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") || !effects.isEmpty() || !kept || temporaries() != 1)
                    wrong << QString("%1, run %2: status %3, client info [%4], kept %5, breakpoints on the units %6")
                                 .arg(kind).arg(round).arg(status, effects).arg(kept).arg(temporaries());
            }
            window->session()->clearBreakpoint(mine);
        }
        step(name + ": a breakpoint of the user's on the entry line that is switched off, or waits for a later hit, does not take the entry's place, and stays as it was",
             wrong.isEmpty(), wrong.join("; "));
    }

    // 9. The tab's schema: the block runs there
    {
        toResultSchema *schema = sheet->findChild<toResultSchema*>();
        QString switched, tabSchema;
        if (schema)
        {
            waitUntil([&] { return schema->count() > 1; }, 20);
            const int own = schema->currentIndex();
            schema->setCurrentIndex(schema->findText("SYSTEM"));
            emit schema->activated(schema->currentIndex());   // as a choice of the user
            QApplication::processEvents();
            tabSchema = sheet->schema();
            const QString status = run(QString("begin\n  :s := sys_context('userenv', 'current_schema');\n  %1.tora_dbg_smoke_ed('s9', :o);\nend;").arg(owner), 2, 5);
            toEnd();
            switched = status;
            schema->setCurrentIndex(own);
            emit schema->activated(own);
            QApplication::processEvents();
        }
        step(name + ": the block runs in the tab's schema, and its calls are looked up there",
             schema && switched.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") && outputText().contains("    S = SYSTEM"),
             QString("status %1; tab's schema %2; output: %3").arg(switched, tabSchema, QString(outputText().right(200)).replace('\n', " / ")));
        // and back on the login's own for the next run
        const QString back = run("begin :s := sys_context('userenv', 'current_schema'); tora_dbg_smoke_ed('s9b', :o); end;", 0, 3);
        toEnd();
        step(name + ": the next run is back on the tab's own schema",
             back.startsWith("On entry to") && outputText().contains(QString("    S = %1").arg(owner)),
             QString("status %1").arg(back));
    }

    // 10. Uncommitted changes in the tab: said before the run; Cancel runs nothing
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText("insert into tora_dbg_smoke_edt values (1)");
        sheet->editor()->setCursorPosition(0, 3);
        waitUntil([&] { return sheet->editor()->statementsKnown(); }, 10);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        waitUntil([&] { return sheet->hasTransaction(); }, 20);
        uncommittedAnswer = "cancel";
        run("begin tora_dbg_smoke_ed('s10', :o); end;", 0, 3);
        const bool warned = asked.contains("worksheetDebugUncommitted") && !outputText().contains("ed s10");
        sheet->rollbackChanges();
        waitUntil([&] { return !sheet->hasTransaction(); }, 20);
        step(name + ": with changes not committed in the tab, TOra says the block will not see them; Cancel runs nothing",
             warned, QString("asked %1").arg(asked.join(",")));
    }

    // 10a. Cancel in the bind dialog runs nothing
    {
        bindsAnswer = "cancel";
        asked.clear();
        putText("begin tora_dbg_smoke_ed('s10a', :o); end;", 0, 3);
        const int before = int(outputText().count("Debug run of the block"));
        debug->trigger();
        waitUntil([&] { return asked.contains("binds"); }, 10);
        wait(2000);
        const int after = int(outputText().count("Debug run of the block"));
        bindsAnswer = "accept";
        step(name + ": Cancel in the bind dialog runs nothing",
             asked.contains("binds") && after == before && idle() && !outputText().contains("ed s10a"),
             QString("asked %1; runs started %2; idle %3").arg(asked.join(",")).arg(after - before).arg(idle()));
    }

    // 11a. The Schema Browser's code list offers Debug on its right-click menu
    {
        QWidget *browser = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("Schema Browser") && tool->canHandle(*m_connection))
                browser = tool->createWindow();
        waitQuiet(15);
        QAction *browserDebug = browser ? browser->findChild<QAction*>("browserDebugCode") : nullptr;
        bool offered = false;
        if (browserDebug)
            for (QWidget *each : browser->findChildren<QWidget*>())
                offered = offered || (each->contextMenuPolicy() == Qt::ActionsContextMenu && each->actions().contains(browserDebug));
        step(name + ": the Schema Browser's list of code has Debug on its right-click menu",
             offered, QString("browser %1, action %2").arg(browser != nullptr).arg(browserDebug != nullptr));
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    }

    // 11. Never for the assistant
    {
        QString refusal;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.action == debug)
                refusal = toAssistantTools::actionRefused(found.described);
        step(name + ": the assistant is refused Debug, with the reason", refusal.contains("PL/SQL Debugger"), refusal);
    }

    // With JDWP: the same entry halt
    if (jdwpWorks)
    {
        toDebugSettings::setEngine(toDebugSettings::Jdwp);
        QString status = run("begin tora_dbg_smoke_ed('j1', :o); end;", 0, 3);
        const QString effects = clientInfo("j1");
        toEnd();
        step(name + ", JDWP: the block halts on entry to the procedure, before its declarations run",
             status.startsWith("On entry to " + owner + ".TORA_DBG_SMOKE_ED") && effects.isEmpty() && outputText().contains("ed j1") && temporaries() == 0,
             QString("status: %1; client info at the halt [%2]; output: %3").arg(status, effects, QString(outputText().right(500)).replace('\n', " / ")));
        toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    }

    answer.stop();
    m_answersOwn = false;
    if (!idle())
    {
        windowAction("debuggerStop")->trigger();
        waitUntil([&] { return idle(); }, 40);
    }
    sheet->editor()->setText(QString());
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(500);
    dropAll();
}

// A sheet of the PL/SQL Editor that holds no object of the database is
// compiled where the schema box says, and named after what it holds then.
void toSmokeTest::plsqlSheetSchemaTest()
{
    m_doing = "PL/SQL Editor: the schema a new sheet is compiled into";
    const QString name = "PL/SQL Editor: an untitled sheet is compiled into the schema the box shows, not into the one it showed when the sheet was made; "
                         "the tab then names the object, and the sheet stays with it";
    toPLSQL *editor = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!editor && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
            editor = qobject_cast<toPLSQL*>(tool->createWindow());
    toResultSchema *box = editor ? editor->findChild<toResultSchema*>("PLSQLEditorSchemaCombo") : nullptr;
    QTabWidget *tabs = nullptr;
    for (QTabWidget *each : editor ? editor->findChildren<QTabWidget*>() : QList<QTabWidget*>())
        if (qobject_cast<toPLSQLWidget*>(each->widget(0)))
            tabs = each;
    if (!box || !tabs || !waitUntil([&] { return box->findText("SYS") >= 0; }, 20))
    {
        step(name, false, "no PL/SQL Editor with a list of schemas");
        return;
    }
    const QString own = editor->schema();
    const auto pick = [&](const QString &schema)
    {
        const int at = box->findText(schema);
        box->setCurrentIndex(at);
        emit box->activated(at);
        emit box->textActivated(schema);
        waitQuiet(15);
    };
    const auto compile = [&](const QString &body)
    {
        editor->currentEditor()->editor()->setText("create or replace procedure TORA_SHEET_P as\nbegin\n  " + body + ";\nend;");
        QMetaObject::invokeMethod(editor, "compile");
        waitQuiet(15);
    };
    const auto title = [&] { return tabs->tabText(tabs->currentIndex()); };
    const QString holds = "select nvl(max(text), '-') from user_source where name = 'TORA_SHEET_P' and line = 3";
    otherSession("drop procedure TORA_SHEET_P");
    // the sheet is there, made with the own schema in the box; nobody but SYS makes anything in SYS
    pick("SYS");
    compile("null");
    const QString refused = otherSession(holds).simplified(), titleRefused = title();
    pick(own);
    compile("dbms_output.put_line('1')");
    const QString made = otherSession(holds).simplified(), titleMade = title();
    pick("SYS");
    compile("dbms_output.put_line('2')");
    const QString again = otherSession(holds).simplified(), titleAgain = title();
    step(name, refused == "-" && titleRefused == "Untitled" && made.contains("'1'") && titleMade == own + ".TORA_SHEET_P"
               && again.contains("'2'") && titleAgain == titleMade,
         QString("the box on SYS: the own schema holds [%1], the tab is \"%2\"; on the own: [%3], \"%4\"; on SYS once more: [%5], \"%6\"")
         .arg(refused, titleRefused, made, titleMade, again, titleAgain));
    // ---- Compile over a version that is not the one this tab saw
    {
        const QString unit = "TORA_GUARD_P";
        const auto source = [&](const QString &word)
        {
            return "create or replace procedure " + unit + " as\nbegin\n  dbms_output.put_line('" + word + "');\nend;";
        };
        otherSession(source("first"));
        editor->openObject(own, unit, "PROCEDURE", false);
        waitQuiet(15);
        // the tab's text compiled, a question answered with `button`: what was asked, and the button Enter presses
        const auto compiled = [&](const QString &word, const QString &button)
        {
            QString asked;
            const QScopedValueRollback<bool> answers(m_answersOwn, true);
            QTimer watch;
            connect(&watch, &QTimer::timeout, this, [&]
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box || !asked.isEmpty())
                    return;
                asked = box->text().simplified() + " (Enter: " + (box->defaultButton() ? box->defaultButton()->text().remove('&') : QString("none")) + ")";
                for (QAbstractButton *each : box->buttons())
                    if (each->text().remove('&') == button)
                        return each->click();
                box->reject();
            });
            watch.start(100);
            editor->currentEditor()->editor()->setText(source(word));
            QMetaObject::invokeMethod(editor, "compile");
            waitQuiet(15);
            return asked;
        };
        const auto stored = [&]
        {
            return otherSession("select nvl(max(text), '-') from user_source where name = '" + unit + "' and line = 3").simplified().section('\'', 1, 1);
        };
        QStringList wrong;
        const auto expect = [&](const QString &what, const QString &asked, const QString &question, const QString &holds)
        {
            const QString has = stored();
            const bool right = (question.isEmpty() ? asked.isEmpty() : asked.contains(question) && asked.endsWith("(Enter: Cancel)")) && has == holds;
            if (!right)
                wrong << QString("%1: asked [%2], the database holds [%3]").arg(what, asked.left(160), has);
        };
        expect("read, then compiled", compiled("mine", "Cancel"), QString(), "mine");
        expect("compiled once more", compiled("mine again", "Cancel"), QString(), "mine again");
        otherSession(source("theirs"));
        expect("somebody compiled, Cancel", compiled("over theirs", "Cancel"), "was changed in the database since this tab read it", "theirs");
        expect("somebody compiled, Compile over it", compiled("over theirs", "Compile over it"), "was changed in the database since this tab read it", "over theirs");
        expect("compiled after that", compiled("after", "Cancel"), QString(), "after");
        otherSession("drop procedure " + unit);
        expect("somebody dropped it, Cancel", compiled("made again", "Cancel"), "was dropped in the database since this tab read it", QString());
        expect("somebody dropped it, Create it again", compiled("made again", "Create it again"), "was dropped in the database since this tab read it", "made again");
        // what the database holds cannot be read: asked, never taken for unchanged
        const QString unread = "could not read whether";
        toTestBarrier::failNext("plsql.stored");
        expect("the read before fails, Cancel", compiled("unread", "Cancel"), unread, "made again");
        toTestBarrier::failNext("plsql.stored");
        expect("the read before fails, Compile anyway", compiled("unread", "Compile anyway"), unread, "unread");
        expect("compiled after that read", compiled("after unread", "Cancel"), QString(), "after unread");
        toTestBarrier::failNext("plsql.stored.behind");
        expect("the read behind the compile fails", compiled("unseen", "Cancel"), QString(), "unseen");
        expect("the next compile, Cancel", compiled("next", "Cancel"), unread, "unseen");
        expect("the next compile, Compile anyway", compiled("next", "Compile anyway"), unread, "next");
        expect("compiled after that", compiled("last", "Cancel"), QString(), "last");
        // Cancel is the user's answer: it opens no window of warnings
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top); message && message->isVisible())
            {
                wrong << "a window of warnings: " + message->Message->text().simplified().left(160);
                message->Message->clear();
                message->hide();
            }
        step("PL/SQL Editor: Compile asks before it replaces a version somebody compiled since the tab looked, or makes a dropped unit again; Cancel leaves "
             "the database as it is and opens no window of warnings, and the tab's own compiles are not asked about", wrong.isEmpty(), wrong.join(" | "));
        otherSession("drop procedure " + unit);
        editor->currentEditor()->editor()->setModified(false);
    }
    otherSession("drop procedure TORA_SHEET_P");
    editor->currentEditor()->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(editor);
    waitQuiet(15);
}
