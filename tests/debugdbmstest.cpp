// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The DBMS_DEBUG engine's knowledge of the package, without a database:
// what its events mean, its unit types, and the texts it reads back.

#include "debugger/todebugdbms.h"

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

using namespace toDebugDbms;

void events()
{
    check(classify(ReasonBreakpoint, false) == Event::Halt && stopReason(ReasonBreakpoint) == toDebugStop::Breakpoint, QStringLiteral("a breakpoint halts, as a breakpoint"));
    check(classify(ReasonLine, false) == Event::Halt && stopReason(ReasonLine) == toDebugStop::Step, QStringLiteral("a new line halts, as a step"));
    check(classify(ReasonEnter, false) == Event::Halt && classify(ReasonReturn, false) == Event::Halt && classify(ReasonHandler, false) == Event::Halt,
          QStringLiteral("entering, returning and a handler halt"));
    check(classify(ReasonUnhandled, false) == Event::Halt && stopReason(ReasonUnhandled) == toDebugStop::Exception, QStringLiteral("an unhandled exception halts, as an exception"));
    check(classify(ReasonInterpreterStarting, false) == Event::GoOn, QStringLiteral("the start of a call is gone past"));
    check(classify(ReasonTimeout, false) == Event::GoOn, QStringLiteral("a timeout is gone past"));
    check(classify(ReasonKnlExit, false) == Event::Ending && classify(ReasonExit, false) == Event::Ending && classify(ReasonAbort, false) == Event::Ending,
          QStringLiteral("exit and abort end the call"));
    check(classify(ReasonLine, true) == Event::Ending, QStringLiteral("terminated ends the call whatever the reason"));
    check(reasonName(ReasonKnlExit) == QLatin1String("kernel exit") && resultName(ErrorTimeout) == QLatin1String("timeout") && reasonName(99) == QLatin1String("reason 99"),
          QStringLiteral("names for the log"));
    check(StepIntoFlags == 44 && StepOverFlags == 32 && StepOutFlags == 512, QStringLiteral("the flags of CONTINUE"));
}

void units()
{
    check(unitType(7) == QLatin1String("PROCEDURE") && unitType(8) == QLatin1String("FUNCTION") && unitType(9) == QLatin1String("PACKAGE") &&
              unitType(11) == QLatin1String("PACKAGE BODY") && unitType(12) == QLatin1String("TRIGGER") && unitType(0).isEmpty() && unitType(-1).isEmpty(),
          QStringLiteral("unit types from LibunitType"));
    check(unitNamespace(QStringLiteral("PACKAGE BODY")) == NamespaceBody && unitNamespace(QStringLiteral("procedure")) == NamespaceSpecOrTopLevel &&
              unitNamespace(QStringLiteral("PACKAGE")) == NamespaceSpecOrTopLevel && unitNamespace(QStringLiteral("TRIGGER")) == NamespaceTrigger &&
              unitNamespace(QString()) == NamespaceNone,
          QStringLiteral("namespaces"));
}

void texts()
{
    check(valueProblem(Success).isEmpty() && valueProblem(ErrorNullValue).isEmpty(), QStringLiteral("a value and a null are no problem"));
    check(valueProblem(ErrorNoSuchObject) == QLatin1String("not available at this line") && valueProblem(ErrorNoDebugInfo).contains(QLatin1String("debug information")),
          QStringLiteral("problems in words"));
    check(valueProblem(77).contains(QLatin1String("result 77")), QStringLiteral("an unknown result is named"));

    check(cursorText(QStringLiteral("flags:1, rowcount:3, knlflags:0")) == QLatin1String("open, 3 row(s) fetched"), QStringLiteral("open cursor: ") + cursorText(QStringLiteral("flags:1, rowcount:3, knlflags:0")));
    check(cursorText(QStringLiteral("flags:3, rowcount:1")) == QLatin1String("open, last fetch found a row, 1 row(s) fetched"), QStringLiteral("found: ") + cursorText(QStringLiteral("flags:3, rowcount:1")));
    check(cursorText(QStringLiteral("flags:5, rowcount:7, knlflags:0")).contains(QLatin1String("found nothing")), QStringLiteral("not found"));
    check(cursorText(QStringLiteral("flags:0, rowcount:0, knlflags:0")) == QLatin1String("closed"), QStringLiteral("closed"));

    check(lobText(QStringLiteral("open=F, temp=T, length=100, chunksize=16300, data=xxxx")) == QLatin1String("xxxx... (100 characters)"),
          QStringLiteral("a LOB cut: ") + lobText(QStringLiteral("open=F, temp=T, length=100, chunksize=16300, data=xxxx")));
    check(lobText(QStringLiteral("open=T, temp=F, length=3, chunksize=8132, data=abc")) == QLatin1String("abc (3 characters)"), QStringLiteral("a LOB whole"));
    check(lobText(QStringLiteral("open=F, temp=T")) == QLatin1String("open=F, temp=T"), QStringLiteral("other text as it is"));
    const QString raw = QStringLiteral("\nORA-06502: PL/SQL: value or conversion error\nORA-06512: at \"HR.P\", line 28\nORA-06512: at line 2\n"
                                       "Help: https://docs.oracle.com/error-help/db/ora-06502/\nerror at SQL position 0 [1.1]:\nBEGIN\n^\n"
                                       "last SQL statement: BEGIN HR.P; END;");
    check(runError(raw) == QLatin1String("ORA-06502: PL/SQL: value or conversion error\nORA-06512: at \"HR.P\", line 28\nORA-06512: at line 2"),
          QStringLiteral("a run's error without the driver's lines: ") + runError(raw));
    check(cursorText(QStringLiteral("flags:32, rowcount:0")) == QLatin1String("not initialized, closed"), QStringLiteral("an uninitialized ref cursor"));
    check(cursorText(QStringLiteral("something else")) == QLatin1String("something else"), QStringLiteral("text not in the format stays as it is"));

    // owner, name, LibunitType, line, entry point; outermost first
    const auto frame = [](const QStringList &fields) { return fields.join(QChar(31)) + QChar(30); };
    const QString text = frame({QString(), QString(), QStringLiteral("-1"), QStringLiteral("2"), QString()}) +
                         frame({QStringLiteral("HR"), QStringLiteral("ADD_RAISE"), QStringLiteral("7"), QStringLiteral("16"), QStringLiteral("ADD_RAISE")}) +
                         frame({QStringLiteral("HR"), QStringLiteral("PKG"), QStringLiteral("11"), QStringLiteral("7"), QStringLiteral("PKG.TOUCH")});
    const QList<toDebugFrame> frames = parseBacktrace(text);
    check(frames.size() == 3, QStringLiteral("three frames (%1)").arg(frames.size()));
    if (frames.size() == 3)
    {
        check(frames.at(0).index == 0 && frames.at(0).unit.name == QLatin1String("PKG") && frames.at(0).unit.type == QLatin1String("PACKAGE BODY") && frames.at(0).line == 7 &&
                  frames.at(0).routine == QLatin1String("PKG.TOUCH"),
              QStringLiteral("frame 0 is where the code is now: PKG body line 7"));
        check(frames.at(1).unit.owner == QLatin1String("HR") && frames.at(1).unit.type == QLatin1String("PROCEDURE") && frames.at(1).line == 16, QStringLiteral("frame 1: HR.ADD_RAISE line 16"));
        check(frames.at(2).unit.name.isEmpty() && frames.at(2).unit.type.isEmpty() && frames.at(2).line == 2 && frames.at(2).index == 2, QStringLiteral("frame 2: the anonymous block that called"));
    }

    const QString error = QStringLiteral("ORA-20001: no such employee\nORA-06512: at \"HR.ADD_RAISE\", line 12\nORA-06512: at line 2\n");
    const Place place = raisedAt(error);
    check(place.unit.owner == QLatin1String("HR") && place.unit.name == QLatin1String("ADD_RAISE") && place.line == 12, QStringLiteral("raised at HR.ADD_RAISE line 12"));
    const Place block = raisedAt(QStringLiteral("ORA-01476: divisor is equal to zero\nORA-06512: at line 4"));
    check(block.unit.name.isEmpty() && block.line == 4, QStringLiteral("raised in the anonymous block at line 4"));
    check(raisedAt(QStringLiteral("ORA-01013: user requested cancel")).line == 0, QStringLiteral("no place given"));
    check(firstMessage(error) == QLatin1String("ORA-20001: no such employee"), QStringLiteral("the first message"));
}

void assignments()
{
    QString statement, why;
    check(assignment(QStringLiteral("V_COUNT"), QStringLiteral("NUMBER(5)"), QStringLiteral(" 42 "), &statement, &why) && statement == QLatin1String("V_COUNT := 42;"), QStringLiteral("number: ") + statement);
    check(assignment(QStringLiteral("V"), QStringLiteral("pls_integer"), QStringLiteral("-1.5e3"), &statement, &why) && statement == QLatin1String("V := -1.5e3;"), QStringLiteral("number with exponent"));
    check(!assignment(QStringLiteral("V"), QStringLiteral("NUMBER"), QStringLiteral("4 2"), &statement, &why) && why.contains(QLatin1String("not a number")), QStringLiteral("not a number refused: ") + why);
    check(!assignment(QStringLiteral("V"), QStringLiteral("NUMBER"), QStringLiteral("1; DROP TABLE T"), &statement, &why), QStringLiteral("no statement through a number"));
    check(assignment(QStringLiteral("V_NAME"), QStringLiteral("VARCHAR2(30)"), QStringLiteral("O'Brien"), &statement, &why) && statement == QLatin1String("V_NAME := 'O''Brien';"),
          QStringLiteral("characters quoted: ") + statement);
    check(assignment(QStringLiteral("V_NAME"), QStringLiteral("VARCHAR2(30)"), QStringLiteral("  two  "), &statement, &why) && statement == QLatin1String("V_NAME := '  two  ';"),
          QStringLiteral("characters keep their spaces"));
    check(assignment(QStringLiteral("V_FLAG"), QStringLiteral("BOOLEAN"), QStringLiteral("true"), &statement, &why) && statement == QLatin1String("V_FLAG := TRUE;"), QStringLiteral("boolean"));
    check(!assignment(QStringLiteral("V_FLAG"), QStringLiteral("BOOLEAN"), QStringLiteral("yes"), &statement, &why), QStringLiteral("not a boolean refused"));
    check(assignment(QStringLiteral("V_DATE"), QStringLiteral("DATE"), QStringLiteral("null"), &statement, &why) && statement == QLatin1String("V_DATE := NULL;"), QStringLiteral("NULL for any type"));
    check(assignment(QStringLiteral("R.NAME"), QStringLiteral("employees.last_name%TYPE"), QStringLiteral("King"), &statement, &why) && statement == QLatin1String("R.NAME := 'King';"),
          QStringLiteral("an anchored type as characters"));
}
}

int main()
{
    events();
    units();
    texts();
    assignments();
    if (failures == 0)
        std::cout << "debugdbmstest: all passed\n";
    return failures == 0 ? 0 : 1;
}
