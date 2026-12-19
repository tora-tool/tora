// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The block a debug run executes: its bind variables, and the block made
// for a routine from its rows of ALL_ARGUMENTS.

#include "debugger/todebugblock.h"
#include "debugger/todebugcall.h"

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

QString names(const QList<toDebugBindRef> &binds)
{
    QStringList list;
    for (const toDebugBindRef &bind : binds)
        list.append(bind.name + QLatin1Char('/') + (bind.in ? QStringLiteral("i") : QString()) + (bind.out ? QStringLiteral("o") : QString()));
    return list.join(QLatin1Char(' '));
}

void binds()
{
    check(names(toDebugBinds(QStringLiteral("BEGIN p(:a<char[10],in>, :b<char[10],out>, :c<char[10],inout>); END;"))) == QStringLiteral("a/i b/o c/io"),
          QStringLiteral("directions read from the last field"));
    check(names(toDebugBinds(QStringLiteral("BEGIN p(:a<char[10]>); END;"))) == QStringLiteral("a/i"), QStringLiteral("no direction is in"));
    check(names(toDebugBinds(QStringLiteral("BEGIN p(:a<char[10],in>, :a<char[10],in>); END;"))) == QStringLiteral("a/i"), QStringLiteral("a name once"));
    check(toDebugBinds(QStringLiteral("BEGIN x := ':a<char[10],in>'; y := 'it''s :b<int>'; END;")).isEmpty(), QStringLiteral("none inside strings"));
    check(toDebugBinds(QStringLiteral("BEGIN \"x:a<int>\" := 1; END;")).isEmpty(), QStringLiteral("none inside quoted names"));
    check(toDebugBinds(QStringLiteral("BEGIN -- :a<int>\n /* :b<int> */ NULL; END;")).isEmpty(), QStringLiteral("none inside comments"));
    check(toDebugBinds(QStringLiteral("BEGIN x := :new.y; END;")).isEmpty(), QStringLiteral("a colon without a type is no bind"));
    check(names(toDebugBinds(QStringLiteral("BEGIN -- x\n :r<char[4000],out> := 1; END;"))) == QStringLiteral("r/o"), QStringLiteral("after a comment line"));
    check(names(toDebugBinds(QStringLiteral("BEGIN x := q'[don't]'; p(:a<char[10],inout>); END;"))) == QStringLiteral("a/io"),
          QStringLiteral("a bind after a q-quoted string with a quote in it"));
}

// The statement at the cursor of the SQL Editor made the block a debug run executes
void prepared()
{
    auto made = [](const QString &statement) { return toDebugPrepareBlock(statement); };
    check(made(QStringLiteral("begin\n  p(1);\nend;")).text == QStringLiteral("begin\n  p(1);\nend;"), QStringLiteral("a block as it is"));
    check(made(QStringLiteral("declare x number;\nbegin\n  x := 1;\nend;\n/")).text == QStringLiteral("declare x number;\nbegin\n  x := 1;\nend;"),
          QStringLiteral("a block without the slash line"));
    check(made(QStringLiteral("begin null; end")).text == QStringLiteral("begin null; end;"), QStringLiteral("a block given its semicolon"));
    const toDebugBlockText exec = made(QStringLiteral("exec p(1, 'a')"));
    check(exec.text.contains(QStringLiteral("p(1, 'a')")) && exec.text.startsWith(QStringLiteral("BEGIN"), Qt::CaseInsensitive) && exec.rewritten && exec.error.isEmpty(),
          QStringLiteral("EXEC as a block: ") + exec.text + exec.error);
    check(made(QStringLiteral("call scott.pkg.p(1, ')')")).text == QStringLiteral("BEGIN scott.pkg.p(1, ')'); END;"), QStringLiteral("CALL of a procedure"));
    check(made(QStringLiteral("CALL f(:x, 2) INTO :r;")).text == QStringLiteral("BEGIN :r := f(:x, 2); END;"), QStringLiteral("CALL of a function INTO a bind"));
    check(made(QStringLiteral("call f(1) -- into :y\n into :r")).text == QStringLiteral("BEGIN :r := f(1); END;"), QStringLiteral("INTO behind a comment; the comment's INTO is no INTO"));
    check(made(QStringLiteral("call f(q'[ into :y ]') into :r")).text == QStringLiteral("BEGIN :r := f(q'[ into :y ]'); END;"), QStringLiteral("INTO inside a q-quoted string"));
    check(made(QStringLiteral("call p")).text.isEmpty() && !made(QStringLiteral("call p")).error.isEmpty(), QStringLiteral("CALL without brackets is refused"));
    check(!made(QStringLiteral("call o.m(1).n(2)")).error.isEmpty(), QStringLiteral("a method chain is refused"));
    check(!made(QStringLiteral("call p@remote(1)")).error.isEmpty(), QStringLiteral("a database link is refused"));
    check(!made(QStringLiteral("call f(1) into :r:i")).error.isEmpty(), QStringLiteral("an indicator after INTO is refused"));
    check(!made(QStringLiteral("select 1 from dual")).error.isEmpty(), QStringLiteral("a query is refused"));
    check(!made(QStringLiteral("begin null; end;\n/\nbegin null; end;\n/")).error.isEmpty(), QStringLiteral("two blocks are refused"));
    check(!made(QStringLiteral("set serveroutput on")).error.isEmpty(), QStringLiteral("a command of SQL*Plus is refused"));
    check(!made(QStringLiteral("begin x := 'never closed; end;")).error.isEmpty(), QStringLiteral("a text never closed is refused"));

    QStringList bound;
    QString error;
    const QString form = toDebugBindForm(QStringLiteral("begin :a := q'[don't :b]' || :x; -- :c\n p(:A, :y); end;"), &bound, &error);
    check(form == QStringLiteral("begin :A<char[4000],inout> := q'[don't :b]' || :X<char[4000],inout>; -- :c\n p(:A<char[4000],inout>, :Y<char[4000],inout>); end;"),
          QStringLiteral("bind form: ") + form);
    check(bound == QStringList({QStringLiteral("A"), QStringLiteral("X"), QStringLiteral("Y")}) && error.isEmpty(), QStringLiteral("bind names once, in order: ") + bound.join(QLatin1Char(',')));
    check(names(toDebugBinds(form)) == QStringLiteral("A/io X/io Y/io"), QStringLiteral("the engines read the bind form back"));
    bound.clear();
    check(toDebugBindForm(QStringLiteral("begin p(:1); end;"), &bound, &error).isEmpty() && !error.isEmpty(), QStringLiteral("a numbered bind is refused"));
    error.clear();
    check(toDebugBindForm(QStringLiteral("begin p(:x:i); end;"), &bound, &error).isEmpty() && !error.isEmpty(), QStringLiteral("an indicator is refused"));
    error.clear();
    check(toDebugBindForm(QStringLiteral("begin p(:\"x\"); end;"), &bound, &error).isEmpty() && !error.isEmpty(), QStringLiteral("a quoted bind is refused"));
}

toDebugArgument argument(int position, const QString &name, const QString &type, const QString &mode, bool defaulted = false)
{
    toDebugArgument a;
    a.position = position;
    a.name = name;
    a.dataType = type;
    a.inOut = mode;
    a.defaulted = defaulted;
    return a;
}

void passing()
{
    check(toDebugPassingOf(argument(1, QStringLiteral("D"), QStringLiteral("DATE"), QStringLiteral("IN"))).fromText
              == QStringLiteral("TO_DATE(%1, 'YYYY-MM-DD HH24:MI:SS')"),
          QStringLiteral("a date from text"));
    const toDebugPassing flag = toDebugPassingOf(argument(1, QStringLiteral("F"), QStringLiteral("PL/SQL BOOLEAN"), QStringLiteral("IN")));
    check(flag.declared == QStringLiteral("BOOLEAN") && flag.fromText.contains(QStringLiteral("'TRUE' THEN TRUE")) && flag.toText.contains(QStringLiteral("'FALSE'")),
          QStringLiteral("a boolean both ways"));
    check(toDebugPassingOf(argument(1, QStringLiteral("R"), QStringLiteral("RAW"), QStringLiteral("IN"))).fromText == QStringLiteral("HEXTORAW(%1)"), QStringLiteral("raw as hex"));
    check(toDebugPassingOf(argument(1, QStringLiteral("C"), QStringLiteral("REF CURSOR"), QStringLiteral("OUT"))).declared == QStringLiteral("SYS_REFCURSOR"), QStringLiteral("a cursor"));
    toDebugArgument record = argument(1, QStringLiteral("R"), QStringLiteral("PL/SQL RECORD"), QStringLiteral("IN"));
    record.typeOwner = QStringLiteral("HR");
    record.typeName = QStringLiteral("EMP_PKG");
    record.typeSubname = QStringLiteral("EMP_REC");
    const toDebugPassing r = toDebugPassingOf(record);
    check(r.declared == QStringLiteral("HR.EMP_PKG.EMP_REC") && r.fromText.isEmpty() && r.toText.isEmpty(), QStringLiteral("a record of a package type is filled by the user"));
    toDebugArgument number = argument(1, QStringLiteral("N"), QStringLiteral("NUMBER"), QStringLiteral("IN"));
    number.plsType = QStringLiteral("INTEGER");
    check(toDebugPassingOf(number).declared == QStringLiteral("INTEGER"), QStringLiteral("the PL/SQL type of a number"));
}

void blocks()
{
    toDebugRoutine function;
    function.owner = QStringLiteral("HR");
    function.package = QStringLiteral("EMP_PKG");
    function.name = QStringLiteral("RAISE_PAY");
    function.arguments = {argument(0, QString(), QStringLiteral("NUMBER"), QStringLiteral("OUT")),
                          argument(1, QStringLiteral("P_ID"), QStringLiteral("NUMBER"), QStringLiteral("IN")),
                          argument(2, QStringLiteral("P_WHEN"), QStringLiteral("DATE"), QStringLiteral("IN/OUT")),
                          argument(3, QStringLiteral("P_NOTE"), QStringLiteral("VARCHAR2"), QStringLiteral("OUT")),
                          argument(4, QStringLiteral("P_DRY"), QStringLiteral("PL/SQL BOOLEAN"), QStringLiteral("IN"), true)};
    const QString block = toDebugCallBlock(function, {QStringLiteral("P_DRY")});
    const QString expected = QStringLiteral(
        "DECLARE\n"
        "  P_ID NUMBER := TO_NUMBER(:in1<char[4000],in>);\n"
        "  P_WHEN DATE := TO_DATE(:in2<char[4000],in>, 'YYYY-MM-DD HH24:MI:SS');\n"
        "  P_NOTE VARCHAR2(32767);\n"
        "  tora_result NUMBER;\n"
        "BEGIN\n"
        "  tora_result := HR.EMP_PKG.RAISE_PAY(\n"
        "    P_ID => P_ID,\n"
        "    P_WHEN => P_WHEN,\n"
        "    P_NOTE => P_NOTE);\n"
        "  :out2<char[4000],out> := TO_CHAR(P_WHEN, 'YYYY-MM-DD HH24:MI:SS');\n"
        "  :out3<char[4000],out> := SUBSTR(P_NOTE, 1, 4000);\n"
        "  :result<char[4000],out> := TO_CHAR(tora_result);\n"
        "END;");
    check(block == expected, QStringLiteral("a function with in, in out, out and a default left out:\n") + block);
    check(names(toDebugBinds(block)) == QStringLiteral("in1/i in2/i out2/o out3/o result/o"), QStringLiteral("the block's binds: ") + names(toDebugBinds(block)));

    toDebugRoutine procedure;
    procedure.name = QStringLiteral("Mixed Case");
    procedure.arguments = {argument(1, QString(), QString(), QStringLiteral("IN"))};  // ALL_ARGUMENTS' row for no parameters
    check(toDebugCallBlock(procedure) == QStringLiteral("BEGIN\n  \"Mixed Case\";\nEND;"), QStringLiteral("no parameters, a quoted name: ") + toDebugCallBlock(procedure));

    toDebugRoutine quoted;
    quoted.name = QStringLiteral("P");
    toDebugArgument odd = argument(1, QStringLiteral("odd name"), QStringLiteral("VARCHAR2"), QStringLiteral("IN"));
    quoted.arguments = {odd};
    check(toDebugCallBlock(quoted).contains(QStringLiteral("\"odd name\" => A1")), QStringLiteral("a quoted parameter gets a plain variable: ") + toDebugCallBlock(quoted));
}
}

int main()
{
    binds();
    passing();
    blocks();
    prepared();
    if (failures)
        return 1;
    std::cout << "debugcall: all passed\n";
    return 0;
}
