// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
//
// Substitution variables (&name): which names a statement asks for, what the
// statement becomes, and the commands that steer it.
#include "core/tosubstitution.h"

#include <QtCore/QCoreApplication>
#include <cstdio>

static int failures = 0;

static void check(const char *what, const QString &got, const QString &want)
{
    if (got == want)
        std::printf("ok    %s\n", what);
    else
    {
        ++failures;
        std::printf("FAIL  %s\n      got  [%s]\n      want [%s]\n", what, qPrintable(got), qPrintable(want));
    }
}

static QString names(const QString &text, const toSubstitution::State &state)
{
    QStringList ret;
    for (const toSubstitution::Wanted &each : toSubstitution::wanted(text, state))
        ret << each.Name + (each.Keep ? "!" : "");
    return ret.join(",");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toSubstitution;
    typedef QMap<QString, QString> Values;

    {
        State s;
        check("a name is asked for once, in the order written", names("select &col, &Col from &tab where x = &col", s), "COL,TAB");
        check("&& marks the name to keep", names("select &&owner..t, &owner from dual", s), "OWNER!");
        check("inside a string it counts", names("select 'AT&T' from dual", s), "T");
        check("inside a quoted name too", names("select \"a&b\" from dual", s), "B");
        check("not inside a line comment", names("select 1 -- &gone\nfrom &tab", s), "TAB");
        check("not inside a block comment", names("select /* &gone */ &kept from dual", s), "KEPT");
        check("-- inside a string is no comment", names("select '--' || &a from dual", s), "A");
        check("-- inside a q-string is no comment", names("select q'[it's -- ]' || &a from dual", s), "A");
        check("a doubled quote stays inside the string", names("select 'it''s -- &in' from dual", s), "IN");
        check("a lone prefix is text", names("select 1 from dual where 1 = 1 & 2 and 'a & b' = 'x'", s), "");
        check("digits are a name", names("select &1, &2 from dual", s), "1,2");
        check("no prefix, nothing", names("select 1 from dual", s), "");

        Values v; v["COL"] = "ename"; v["TAB"] = "emp";
        check("replaced as text", apply("select &col from &tab where &COL is not null", v, s), "select ename from emp where ename is not null");
        check("a dot ends the name and goes", apply("select * from &tab..x, &tab.2", v, s), "select * from emp.x, emp2");
        check("a name without a value stays", apply("select &other from &tab", v, s), "select &other from emp");
        check("a comment is left alone", apply("select &col -- &col\nfrom dual", v, s), "select ename -- &col\nfrom dual");
        check("single & is not kept", names("select &col from dual", s), "COL");

        Values o; o["OWNER"] = "scott";
        check("&& replaced", apply("select * from &&owner..emp", o, s), "select * from scott.emp");
        check("and kept: asked no more", names("select * from &owner..dept, &&owner..emp", s), "");
        check("and used without a value given", apply("select * from &owner..dept", Values(), s), "select * from scott.dept");
    }
    {
        State s;
        Command c = command("define dept = 10", s);
        check("DEFINE name = value", QString::number(c.What) + s.Defined.value("DEPT"), "110");
        command("DEF who = 'King of ''x'", s);
        check("DEFINE takes the quotes away", s.Defined.value("WHO"), "King of ''x");
        check("a defined name is not asked for", names("select &dept, &who, &new from dual", s), "NEW");
        check("DEFINE name shows it", command("define dept", s).Message, "DEFINE DEPT = \"10\"");
        check("DEFINE lists", command("DEFINE", s).Message, "DEFINE DEPT = \"10\"\nDEFINE WHO = \"King of ''x\"");
        command("undefine dept nothere;", s);
        check("UNDEFINE takes it away", names("select &dept from dual", s), "DEPT");
        check("not a command", QString::number(command("select 1 from dual", s).What), "0");
        check("SET SERVEROUTPUT is not ours", QString::number(command("set serveroutput on", s).What), "0");
        check("DEFINED is no DEFINE", QString::number(command("defined x", s).What), "0");
    }
    {
        State s;
        command("set define off", s);
        check("SET DEFINE OFF: nothing asked", names("select 'AT&T' from dual", s), "");
        check("SET DEFINE OFF: nothing replaced", apply("select '&a' from dual", Values(), s), "select '&a' from dual");
        command("SET SCAN ON;", s);
        check("SET SCAN ON: on again", names("select '&a' from dual", s), "A");
        command("set define ^", s);
        check("SET DEFINE c: the new prefix", names("select '&a', ^b from dual", s), "B");
        command("set define on", s);
        check("SET DEFINE ON keeps the prefix", names("select '&a', ^b from dual", s), "B");
        check("SET DEFINE with nonsense says so and changes nothing", QString::number(command("set define xy", s).What) + names("select ^b from dual", s), "1B");
    }
    {
        State s;
        Command c = command("ACCEPT dept NUMBER DEFAULT 10 PROMPT 'Which department? ' HIDE", s);
        check("ACCEPT asks", QString("%1|%2|%3|%4|%5").arg(c.What).arg(c.Name, c.Prompt, c.Default).arg(c.Hide), "2|DEPT|Which department? |10|1");
        c = command("accept who prompt Your name:", s);
        check("ACCEPT with an unquoted prompt", c.Name + "|" + c.Prompt, "WHO|Your name:");
        c = command("accept x", s);
        check("ACCEPT without a prompt", c.Prompt, "Value for X");
        accepted("dept", "20", s);
        check("the answer is its value", apply("select &dept from dual", Values(), s), "select 20 from dual");
    }
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
