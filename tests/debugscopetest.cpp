// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// What the debugger finds visible at a line of a unit's source: the names
// DBMS_DEBUG is asked for, since it cannot list them itself.

#include "debugger/todebugscope.h"

#include <QtCore/QStringList>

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

QString names(const QList<toDebugDeclared> &list)
{
    QStringList result;
    for (const toDebugDeclared &declared : list)
        result.append(declared.name);
    return result.join(QLatin1Char(' '));
}

const toDebugDeclared *find(const QList<toDebugDeclared> &list, const QString &name)
{
    for (const toDebugDeclared &declared : list)
        if (declared.name == name)
            return &declared;
    return nullptr;
}

void expect(const QString &source, int line, const QString &locals, const QString &routine, const QString &what, const QString &globals = QString())
{
    const toDebugScope scope = toDebugScopeAt(source, line);
    check(scope.complete, what + QStringLiteral(": the source is understood"));
    check(names(scope.locals) == locals, QStringLiteral("%1, line %2: locals \"%3\", expected \"%4\"").arg(what).arg(line).arg(names(scope.locals), locals));
    check(scope.routine == routine, QStringLiteral("%1, line %2: routine \"%3\", expected \"%4\"").arg(what).arg(line).arg(scope.routine, routine));
    check(names(scope.globals) == globals, QStringLiteral("%1, line %2: globals \"%3\", expected \"%4\"").arg(what).arg(line).arg(names(scope.globals), globals));
}

const QString Procedure = QStringLiteral(
    "PROCEDURE add_raise (p_emp IN NUMBER, p_pct NUMBER DEFAULT 10) IS\n"   // 1
    "  TYPE t_rec IS RECORD (name VARCHAR2(30), salary NUMBER(8, 2));\n"    // 2
    "  TYPE t_list IS TABLE OF t_rec INDEX BY PLS_INTEGER;\n"               // 3
    "  v_count NUMBER := 0;\n"                                              // 4
    "  c_max CONSTANT NUMBER := 5;\n"                                       // 5
    "  CURSOR c_emp IS SELECT employee_id FROM employees;\n"                // 6
    "  l_list t_list;\n"                                                    // 7
    "  FUNCTION helper (p_x NUMBER) RETURN NUMBER IS\n"                     // 8
    "    h_local NUMBER;\n"                                                 // 9
    "  BEGIN\n"                                                             // 10
    "    h_local := p_x * 2;\n"                                             // 11
    "    RETURN h_local;\n"                                                 // 12
    "  END;\n"                                                              // 13
    "BEGIN\n"                                                               // 14
    "  FOR i IN 1 .. c_max LOOP\n"                                          // 15
    "    v_count := v_count + helper(i);\n"                                 // 16
    "  END LOOP;\n"                                                         // 17
    "  DECLARE\n"                                                           // 18
    "    v_inner VARCHAR2(10);\n"                                           // 19
    "  BEGIN\n"                                                             // 20
    "    v_inner := 'x';\n"                                                 // 21
    "  END;\n"                                                              // 22
    "  FOR r IN c_emp LOOP\n"                                               // 23
    "    NULL;\n"                                                           // 24
    "  END LOOP;\n"                                                         // 25
    "END;\n");                                                              // 26

void procedure()
{
    const QString all = QStringLiteral("P_EMP P_PCT V_COUNT C_MAX C_EMP L_LIST");
    expect(Procedure, 16, all + QStringLiteral(" I"), QStringLiteral("ADD_RAISE"), QStringLiteral("procedure, in a numeric FOR loop"));
    expect(Procedure, 14, all, QStringLiteral("ADD_RAISE"), QStringLiteral("procedure, at BEGIN"));
    expect(Procedure, 11, QStringLiteral("P_X H_LOCAL"), QStringLiteral("HELPER"), QStringLiteral("nested function: its own frame"));
    expect(Procedure, 21, all + QStringLiteral(" V_INNER"), QStringLiteral("ADD_RAISE"), QStringLiteral("procedure, in a nested block"));
    expect(Procedure, 24, all + QStringLiteral(" R"), QStringLiteral("ADD_RAISE"), QStringLiteral("procedure, in a cursor FOR loop"));

    const toDebugScope scope = toDebugScopeAt(Procedure, 16);
    const toDebugDeclared *parameter = find(scope.locals, QStringLiteral("P_EMP"));
    check(parameter && parameter->kind == toDebugDeclared::Parameter && parameter->type == QLatin1String("NUMBER") && parameter->line == 1, QStringLiteral("P_EMP: a parameter of NUMBER on line 1"));
    const toDebugDeclared *constant = find(scope.locals, QStringLiteral("C_MAX"));
    check(constant && constant->kind == toDebugDeclared::Constant && constant->line == 5, QStringLiteral("C_MAX: a constant on line 5"));
    const toDebugDeclared *cursor = find(scope.locals, QStringLiteral("C_EMP"));
    check(cursor && cursor->kind == toDebugDeclared::Cursor, QStringLiteral("C_EMP: a cursor"));
    const toDebugDeclared *list = find(scope.locals, QStringLiteral("L_LIST"));
    check(list && list->kind == toDebugDeclared::Variable && list->type == QLatin1String("t_list"), QStringLiteral("L_LIST: of type t_list, as written"));
    const toDebugDeclared *index = find(scope.locals, QStringLiteral("I"));
    check(index && index->kind == toDebugDeclared::LoopIndex && index->type.isEmpty(), QStringLiteral("I: a loop index"));
    const toDebugScope loop = toDebugScopeAt(Procedure, 24);
    const toDebugDeclared *record = find(loop.locals, QStringLiteral("R"));
    check(record && record->kind == toDebugDeclared::LoopRecord, QStringLiteral("R: a loop record"));

    check(scope.types.size() == 2, QStringLiteral("two types (%1)").arg(scope.types.size()));
    const toDebugDeclaredType rec = scope.types.value(QStringLiteral("T_REC"));
    check(rec.kind == toDebugDeclaredType::Record && rec.fields.size() == 2 && rec.fields.value(0).first == QLatin1String("NAME") && rec.fields.value(0).second == QLatin1String("VARCHAR2(30)") &&
              rec.fields.value(1).first == QLatin1String("SALARY") && rec.fields.value(1).second == QLatin1String("NUMBER(8, 2)"),
          QStringLiteral("T_REC: a record of NAME VARCHAR2(30), SALARY NUMBER(8, 2)"));
    const toDebugDeclaredType table = scope.types.value(QStringLiteral("T_LIST"));
    check(table.kind == toDebugDeclaredType::IndexBy && table.element == QLatin1String("t_rec"), QStringLiteral("T_LIST: an index-by table of t_rec"));
    // the types of a scope that does not hold the line are known too
    check(toDebugScopeAt(Procedure, 11).types.contains(QStringLiteral("T_REC")), QStringLiteral("types are known in the nested function"));
}

const QString Body = QStringLiteral(
    "PACKAGE BODY pkg IS\n"                         // 1
    "  g_calls NUMBER := 0;\n"                      // 2
    "  CURSOR g_cur IS SELECT 1 FROM dual;\n"       // 3
    "  PROCEDURE touch (p NUMBER) IS\n"             // 4
    "    l NUMBER;\n"                               // 5
    "  BEGIN\n"                                     // 6
    "    l := p;\n"                                 // 7
    "  END touch;\n"                                // 8
    "  FUNCTION total RETURN NUMBER IS\n"           // 9
    "    TYPE t_names IS VARRAY(10) OF VARCHAR2(30);\n" // 10
    "  BEGIN\n"                                     // 11
    "    RETURN g_calls;\n"                         // 12
    "  END;\n"                                      // 13
    "BEGIN\n"                                       // 14
    "  g_calls := 1;\n"                             // 15
    "END pkg;\n");                                  // 16

void package()
{
    const QString globals = QStringLiteral("G_CALLS G_CUR");
    expect(Body, 7, QStringLiteral("P L"), QStringLiteral("TOUCH"), QStringLiteral("package body, in a procedure"), globals);
    expect(Body, 12, QString(), QStringLiteral("TOTAL"), QStringLiteral("package body, in a function without variables"), globals);
    expect(Body, 15, QString(), QString(), QStringLiteral("package body, its initialization"), globals);
    check(toDebugScopeAt(Body, 7).types.value(QStringLiteral("T_NAMES")).kind == toDebugDeclaredType::Varray, QStringLiteral("T_NAMES: a varray"));

    const QString spec = QStringLiteral(
        "PACKAGE pkg AUTHID DEFINER IS\n"
        "  g_public VARCHAR2(10);\n"
        "  c_limit CONSTANT PLS_INTEGER := 3;\n"
        "  TYPE t_cur IS REF CURSOR;\n"
        "  TYPE t_ids IS TABLE OF NUMBER;\n"
        "  PROCEDURE touch (p NUMBER);\n"
        "END;\n");
    expect(spec, 2, QString(), QString(), QStringLiteral("package specification"), QStringLiteral("G_PUBLIC C_LIMIT"));
    const toDebugScope scope = toDebugScopeAt(spec, 2);
    check(scope.types.value(QStringLiteral("T_CUR")).kind == toDebugDeclaredType::RefCursor, QStringLiteral("T_CUR: a ref cursor"));
    check(scope.types.value(QStringLiteral("T_IDS")).kind == toDebugDeclaredType::NestedTable && scope.types.value(QStringLiteral("T_IDS")).element == QLatin1String("NUMBER"),
          QStringLiteral("T_IDS: a nested table of NUMBER"));
}

void others()
{
    const QString trigger = QStringLiteral(
        "TRIGGER trg BEFORE UPDATE ON t FOR EACH ROW\n"
        "DECLARE\n"
        "  v_old NUMBER;\n"
        "BEGIN\n"
        "  v_old := :OLD.n;\n"
        "END;\n");
    expect(trigger, 5, QStringLiteral("V_OLD"), QString(), QStringLiteral("trigger"));

    const QString block = QStringLiteral(
        "DECLARE\n"
        "  n NUMBER;\n"
        "  \"Mixed Case\" VARCHAR2(5);\n"
        "BEGIN\n"
        "  n := 1;\n"
        "END;\n");
    expect(block, 5, QStringLiteral("N Mixed Case"), QString(), QStringLiteral("anonymous block"));
    expect(QStringLiteral("BEGIN\n  NULL;\nEND;\n"), 2, QString(), QString(), QStringLiteral("block without declarations"));

    const QString function = QStringLiteral(
        "FUNCTION f (a IN OUT NOCOPY VARCHAR2, b employees.salary%TYPE) RETURN NUMBER IS\n"
        "BEGIN\n"
        "  RETURN 1;\n"
        "END f;\n");
    expect(function, 3, QStringLiteral("A B"), QStringLiteral("F"), QStringLiteral("function"));
    const toDebugScope scope = toDebugScopeAt(function, 3);
    check(find(scope.locals, QStringLiteral("A")) && find(scope.locals, QStringLiteral("A"))->type == QLatin1String("VARCHAR2"), QStringLiteral("A: VARCHAR2, the mode left out"));
    check(find(scope.locals, QStringLiteral("B")) && find(scope.locals, QStringLiteral("B"))->type == QLatin1String("employees.salary%TYPE"), QStringLiteral("B: an anchored type, as written"));

    // A line outside any routine of a procedure (its first line, before IS)
    expect(Procedure, 1, QStringLiteral("P_EMP P_PCT V_COUNT C_MAX C_EMP L_LIST"), QStringLiteral("ADD_RAISE"), QStringLiteral("procedure, its first line"));

    // Windows line ends count as one
    QString windows = block;
    windows.replace(QLatin1String("\n"), QLatin1String("\r\n"));
    expect(windows, 5, QStringLiteral("N Mixed Case"), QString(), QStringLiteral("anonymous block with Windows line ends"));

    // Syntax the grammar does not take: what it understood is still given, and it says so
    const QString broken = QStringLiteral(
        "PROCEDURE p (a NUMBER) IS\n"
        "  v NUMBER;\n"
        "BEGIN\n"
        "  v := a +* ;\n"
        "END;\n");
    const toDebugScope partial = toDebugScopeAt(broken, 4);
    check(!partial.complete, QStringLiteral("broken source: not complete"));
    check(find(partial.locals, QStringLiteral("A")) && find(partial.locals, QStringLiteral("V")), QStringLiteral("broken source: A and V are still found (%1)").arg(names(partial.locals)));

    check(toDebugNormalName(QStringLiteral("v_Count")) == QLatin1String("V_COUNT") && toDebugNormalName(QStringLiteral("\"v_Count\"")) == QLatin1String("v_Count"), QStringLiteral("normal names"));
}
}

// What a block calls, and where a package's routines begin
void calls()
{
    auto listed = [](const QList<QStringList> &all) {
        QStringList out;
        for (const QStringList &parts : all)
            out.append(parts.join(QLatin1Char('.')));
        return out.join(QLatin1Char(' '));
    };
    bool complete = false;
    const QString block = QStringLiteral(
        "declare\n"
        "  l_list sys.odcinumberlist := sys.odcinumberlist(1);\n"
        "  l_n number := tora_f(2);\n"
        "  procedure tora_p(p in number) is begin hr.other(p); end;\n"
        "begin\n"
        "  tora_p(1);\n"
        "  pkg.r(l_list(1), \"Mixed\".q);\n"
        "  scott.pkg.r2;\n"
        "  x@remote(1);\n"
        "  for i in 1 .. 2 loop l_n := i + nvl(l_n, 0); end loop;\n"
        "  select pkg.f(1) into l_n from dual;\n"
        "end;");
    const QString found = listed(toDebugCalledNames(block, &complete));
    check(complete, QStringLiteral("the block is understood"));
    check(found == QStringLiteral("SYS.ODCINUMBERLIST TORA_F HR.OTHER PKG.R Mixed.Q SCOTT.PKG.R2 PKG.F"),
          QStringLiteral("called names: ") + found);

    const QString body = QStringLiteral(
        "PACKAGE BODY tora_pkg IS\n"                             // 1
        "  PROCEDURE r(p IN NUMBER);\n"                          // 2 forward declaration
        "  PROCEDURE r(p IN NUMBER) IS\n"                        // 3
        "    PROCEDURE r(q IN DATE) IS BEGIN NULL; END;\n"      // 4 nested namesake
        "  BEGIN\n"                                              // 5
        "    r(SYSDATE);\n"                                      // 6
        "  END;\n"                                               // 7
        "  FUNCTION r(p IN VARCHAR2) RETURN NUMBER IS\n"        // 8 overload
        "  BEGIN\n"                                              // 9
        "    RETURN 1;\n"                                        // 10
        "  END;\n"                                               // 11
        "  PROCEDURE other IS BEGIN NULL; END;\n"                // 12
        "END;");
    QStringList lines;
    for (int line : toDebugRoutineHeaders(body, QStringLiteral("R"), &complete))
        lines.append(QString::number(line));
    check(complete && lines.join(QLatin1Char(',')) == QStringLiteral("3,8"), QStringLiteral("header lines of R: ") + lines.join(QLatin1Char(',')));
    check(toDebugRoutineHeaders(body, QStringLiteral("MISSING")).isEmpty(), QStringLiteral("no line for a routine the body has not"));

    // A quoted member: the name the call gives is the stored spelling, and
    // the header of that spelling is found, not its upper-case namesake
    const QString mixedBody = QStringLiteral(
        "PACKAGE BODY pkg IS\n"                                  // 1
        "  PROCEDURE \"MiXeD\" IS BEGIN NULL; END;\n"           // 2
        "  PROCEDURE mixed IS BEGIN NULL; END;\n"                // 3
        "END;");
    const QList<QStringList> quoted = toDebugCalledNames(QStringLiteral("begin pkg.\"MiXeD\"; end;"), &complete);
    const QString member = quoted.value(0).value(1);
    QStringList mixedLines;
    for (int line : toDebugRoutineHeaders(mixedBody, member, &complete))
        mixedLines.append(QString::number(line));
    check(complete && member == QStringLiteral("MiXeD") && mixedLines.join(QLatin1Char(',')) == QStringLiteral("2"),
          QStringLiteral("quoted member ") + member + QStringLiteral(" at lines ") + mixedLines.join(QLatin1Char(',')));
    const QList<QStringList> plain = toDebugCalledNames(QStringLiteral("begin pkg.mixed; end;"), &complete);
    QStringList plainLines;
    for (int line : toDebugRoutineHeaders(mixedBody, plain.value(0).value(1), &complete))
        plainLines.append(QString::number(line));
    check(plainLines.join(QLatin1Char(',')) == QStringLiteral("3"), QStringLiteral("unquoted member at lines ") + plainLines.join(QLatin1Char(',')));
}

int main()
{
    calls();
    procedure();
    package();
    others();
    if (failures == 0)
        std::cout << "debugscopetest: all passed\n";
    return failures == 0 ? 0 : 1;
}
