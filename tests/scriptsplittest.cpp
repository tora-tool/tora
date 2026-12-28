// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the cutting of a script into its statements, as the worksheet's Run
// Script and the assistant's run_script do it: by the rules of SQL*Plus.
#include <chrono>
#include <thread>
#include <QElapsedTimer>
#include <QRegularExpression>
#include "parsing/toscriptsplit.h"

#include <QtCore/QCoreApplication>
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

QString shape(const QList<toScriptSplit::Statement> &statements)
{
    QStringList parts;
    for (const toScriptSplit::Statement &each : statements)
        parts << QString("%1-%2%3%4").arg(each.firstLine).arg(each.lastLine).arg(each.block ? "b" : "").arg(each.sqlplus ? "p" : "");
    return parts.join(' ');
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toScriptSplit;

    // A package body with blank lines between its procedures: one statement.
    // (Cut by blank lines it would be three pieces, none of which compiles.)
    const QString body =
        "create or replace package body emp_api as\n"   // 1
        "\n"                                             // 2
        "  procedure hire(p_name varchar2) is\n"         // 3
        "  begin\n"                                      // 4
        "    insert into emp (ename) values (p_name);\n" // 5
        "  end hire;\n"                                  // 6
        "\n"                                             // 7
        "\n"                                             // 8
        "  procedure fire(p_id number) is\n"             // 9
        "  begin\n"                                      // 10
        "    delete from emp where empno = p_id;\n"      // 11
        "\n"                                             // 12
        "    if sql%rowcount = 0 then\n"                 // 13
        "      raise no_data_found;\n"                   // 14
        "    end if;\n"                                  // 15
        "  end fire;\n"                                  // 16
        "\n"                                             // 17
        "end emp_api;\n"                                 // 18
        "/\n";                                           // 19
    QList<Statement> cut = split(body);
    check(cut.size() == 1 && cut[0].block && cut[0].firstLine == 1 && cut[0].lastLine == 18 && cut[0].sql.startsWith("create or replace package body emp_api")
          && cut[0].sql.endsWith("end emp_api;") && cut[0].sql.contains("procedure fire") && cut[0].sql.count('\n') == 17,
          "a package body with blank lines between its procedures is one statement, lines 1 to 18: " + shape(cut));

    // A script that mixes plain SQL, a block and a CREATE ended by "/"
    const QString mixed =
        "set serveroutput on\n"                               // 1
        "-- set up\n"                                         // 2
        "insert into emp (ename)\n"                           // 3
        "values ('KING; the first');\n"                       // 4
        "\n"                                                  // 5
        "update emp set ename = upper(ename); select count(*) from emp;\n"  // 6
        "begin\n"                                             // 7
        "  for r in (select ename from emp) loop\n"           // 8
        "    dbms_output.put_line(r.ename);\n"                // 9
        "\n"                                                  // 10
        "  end loop;\n"                                       // 11
        "end;\n"                                              // 12
        "/\n"                                                 // 13
        "create or replace function emp_count return number is\n"  // 14
        "  n number;\n"                                       // 15
        "begin\n"                                             // 16
        "  select count(*) into n from emp;\n"                // 17
        "  return n;\n"                                       // 18
        "end;\n"                                              // 19
        "/\n"                                                 // 20
        "exec dbms_output.put_line(emp_count)\n"              // 21
        "select emp_count from dual\n"                        // 22
        "/\n"                                                 // 23
        "create table t (a number, b varchar2(10));\n"        // 24
        "drop table t";                                        // 25
    cut = split(mixed);
    check(shape(cut) == "1-1p 2-4 6-6 6-6 7-12b 14-19b 21-21b 22-22 24-24 25-25", "the mixed script, by lines: " + shape(cut));
    check(cut.size() == 10 && cut[0].sql == "set serveroutput on" && cut[1].sql.endsWith("values ('KING; the first')")
          && cut[2].sql == "update emp set ename = upper(ename)" && cut[3].sql == "select count(*) from emp"
          && cut[4].sql.startsWith("begin") && cut[4].sql.endsWith("end;") && cut[5].sql.startsWith("create or replace function") && cut[5].sql.endsWith("end;")
          && cut[6].sql == "BEGIN dbms_output.put_line(emp_count); END;" && cut[7].sql == "select emp_count from dual"
          && cut[8].sql == "create table t (a number, b varchar2(10))" && cut[9].sql == "drop table t",
          "the mixed script: statements without their semicolon, blocks with theirs, EXEC as a block");

    // SET that is SQL is not a command of SQL*Plus
    cut = split("set transaction read only;\nset role all;\nSET FEEDBACK OFF\nprompt hello; world\n@other.sql\n");
    check(shape(cut) == "1-1 2-2 3-3p 4-4p 5-5p" && cut[0].sql == "set transaction read only" && cut[3].sql == "prompt hello; world",
          "SET TRANSACTION and SET ROLE are statements; SET FEEDBACK, PROMPT and @file are lines of SQL*Plus: " + shape(cut));

    // quotes and comments end nothing; a type needs its slash
    cut = split("select q'{a;b}' x, 'it''s; fine' y, \"odd;name\" from dual /* not; here */ -- nor; here\n;\ncreate type t as object (a number);\n/\n");
    check(shape(cut) == "1-2 3-3b" && cut[1].sql == "create type t as object (a number);", "texts, names and comments with semicolons; a type: " + shape(cut));
    check(split("").isEmpty() && split("\n\n-- nothing\n/\n").isEmpty(), "nothing to run");
    check(bare("select 'a' /* b */ from dual -- c") == "SELECT '' FROM DUAL", "bare: " + bare("select 'a' /* b */ from dual -- c"));

    // What ends a statement in a script comes off its end, and nothing else:
    // the "/" alone on the last line, and where asked the semicolons. The end
    // of a comment or of a text is no such sign, nor a "/" that shares its line.
    {
        struct Case
        {
            const char *sql;
            Dialect dialect;
            bool semicolon;
            const char *without;
        };
        const Case cases[] = {
            // the line of the script, with blanks around it
            { "create procedure p is begin null; end;\n/", Oracle, false, "create procedure p is begin null; end;" },
            { "create procedure p is begin null; end;\n  /  \n\n", Oracle, false, "create procedure p is begin null; end;" },
            { "create procedure p is begin null; end;\r\n/\r\n", Oracle, false, "create procedure p is begin null; end;" },
            { "create procedure p is begin null; end;", Oracle, false, "create procedure p is begin null; end;" },
            { "/", Oracle, false, "" },
            // a comment at the end keeps its last sign, with the line of the script behind it or without
            { "create procedure p is begin null; end; /* end of P */", Oracle, false, "create procedure p is begin null; end; /* end of P */" },
            { "create procedure p is begin null; end; /* end of P */\n/\n", Oracle, false, "create procedure p is begin null; end; /* end of P */" },
            { "create procedure p is begin null; end;\n/* end\n/", Oracle, false, "create procedure p is begin null; end;\n/* end\n/" },
            { "select 1 from dual /* a */", Oracle, true, "select 1 from dual /* a */" },
            { "select 1 from dual; /* a */", Oracle, true, "select 1 from dual; /* a */" },
            { "select 1 from dual -- a;", Oracle, true, "select 1 from dual -- a;" },
            { "select 1 from dual -- a\n;", Oracle, true, "select 1 from dual -- a" },
            // a "/" that shares its line is a sign of the text: a division, the last sign of wrapped code
            { "select 8 /", Oracle, true, "select 8 /" },
            { "create procedure p wrapped\na000000\nabcd\nQx7/", Oracle, false, "create procedure p wrapped\na000000\nabcd\nQx7/" },
            // one line of the script, not every "/" there is
            { "create procedure p is begin null; end;\n/\n/", Oracle, false, "create procedure p is begin null; end;\n/" },
            // in a text
            { "select '\n/", Oracle, true, "select '\n/" },
            { "select q'[a;]'", Oracle, true, "select q'[a;]'" },
            { "select 'a;'", MySql, true, "select 'a;'" },
            { "select `a;`;", MySql, true, "select `a;`" },
            { "select 1 /*! ; */", MySql, true, "select 1 /*! ; */" },
            { "select $q$;$q$", Postgres, true, "select $q$;$q$" },
            { "do $$ begin null; end $$;", Postgres, true, "do $$ begin null; end $$" },
            // semicolons: only where asked, all of them, and behind the line of the script too
            { "begin null; end;", Oracle, false, "begin null; end;" },
            { "select 1 from dual;", Oracle, true, "select 1 from dual" },
            { "select 1 from dual ; ;\n/\n", Oracle, true, "select 1 from dual" },
            { "select 1;\n", Postgres, true, "select 1" },
            { "  select 1;", MySql, true, "  select 1" },
        };
        for (const Case &each : cases)
        {
            const QString got = withoutEnd(QString::fromLatin1(each.sql), each.dialect, each.semicolon);
            check(got == QString::fromLatin1(each.without),
                  QString("withoutEnd of [%1]%2: [%3]").arg(QString::fromLatin1(each.sql), each.semicolon ? " with semicolons" : "", got));
        }
    }

    // A comment, then a command of SQL*Plus, then a block: the command is
    // its line and the block stays whole (the command was taken for the
    // block's first line, and the block was cut at its first semicolon)
    cut = split("-- load the data\nset serveroutput on\nbegin\n  dbms_output.put_line(1);\n  dbms_output.put_line(2);\nend;\n/\n");
    check(shape(cut) == "2-2p 3-6b" && cut[0].sql == "set serveroutput on" && cut[1].sql.startsWith("begin") && cut[1].sql.endsWith("end;")
          && cut[1].sql.contains("put_line(2)"), "a comment, SET SERVEROUTPUT ON and a block: " + shape(cut));
    cut = split("/* header */\nREM about this\n-- more\nprompt starting\nselect 1 from dual;\n");
    check(shape(cut) == "2-2p 4-4p 5-5" && cut[2].sql == "select 1 from dual", "REM and PROMPT after comments: " + shape(cut));
    // a comment inside a statement does not let a line of it pass for a command
    cut = split("select a\n-- the columns\n, b\nfrom t;\n");
    check(shape(cut) == "1-4", "a comment inside a statement: " + shape(cut));

    // the report commands
    cut = split("repheader center 'Report'\nrepfooter off\ncompute sum of sal on deptno\nselect sal from emp;\n");
    check(shape(cut) == "1-1p 2-2p 3-3p 4-4", "REPHEADER, REPFOOTER and COMPUTE are lines of SQL*Plus: " + shape(cut));

    // DOC to a line with # alone: text for the reader, lines of ##### inside
    cut = split("DOC\n#########\n  Read this; it is not SQL.\n#########\n#\nselect 1 from dual;\n");
    check(shape(cut) == "1-5p 6-6" && cut[0].sql.endsWith("#") && cut[1].sql == "select 1 from dual", "a DOC block: " + shape(cut));

    // " -" at the end of a command's line goes on to the next line
    cut = split("ttitle left 'Sales' -\n       center 'by month' -\n       right 'page'\nselect 1 from dual;\n");
    check(shape(cut) == "1-3p 4-4" && cut[0].sql == "ttitle left 'Sales' center 'by month' right 'page'",
          "a command over three lines: " + shape(cut) + " " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("execute cdbview.create_cdbview(false,'SYS',-\n    'CDB_X')\nselect 1 from dual;\n");
    check(shape(cut) == "1-2b 3-3" && cut[0].sql == "BEGIN cdbview.create_cdbview(false,'SYS', 'CDB_X'); END;",
          "a hyphen right after a comma goes on too: " + shape(cut) + " " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec dbms_stats.gather_schema_stats( -\n  ownname => 'SCOTT')\nselect 1 from dual;\n");
    check(shape(cut) == "1-2b 3-3" && cut[0].sql == "BEGIN dbms_stats.gather_schema_stats( ownname => 'SCOTT'); END;",
          "EXEC over two lines: " + shape(cut) + " " + (cut.isEmpty() ? QString() : cut[0].sql));
    // ...but not a hyphen that ends a word, nor REM, nor SQL, where "-" is minus
    cut = split("prompt -----\nrem a remark -\nselect 1 -\n1 from dual;\n");
    check(shape(cut) == "1-1p 2-2p 3-4" && cut[2].sql == "select 1 -\n1 from dual",
          "PROMPT -----, a REM and SQL with a minus at the end of a line: " + shape(cut));

    // PostgreSQL: SET and BEGIN are SQL; semicolons in dollar quotes, escape
    // strings and nested comments end nothing; a psql command is its line
    cut = split("set search_path to hr;\nbegin;\n"
                "create function f() returns int language plpgsql as $$\nbegin\n  return 1;\nend;\n$$;\n"
                "do $body$ begin perform 1; end $body$;\n"
                "select E'it\\'s; fine', 'a;b', $1 from t /* a /* nested; */ comment */;\n"
                "\\d t\n"
                "commit;\n", Postgres);
    check(shape(cut) == "1-1 2-2 3-7 8-8 9-9 10-10p 11-11", "a PostgreSQL script: " + shape(cut));
    check(cut.size() == 7 && cut[0].sql == "set search_path to hr" && cut[1].sql == "begin"
          && cut[2].sql.endsWith("end;\n$$") && cut[3].sql == "do $body$ begin perform 1; end $body$"
          && cut[5].sql == "\\d t", "the statements of a PostgreSQL script");
    // $1 and a$b are no dollar quotes
    cut = split("select a$b, $1 from t;\nselect 2;\n", Postgres);
    check(shape(cut) == "1-1 2-2", "a parameter and a name with $: " + shape(cut));
    // the same text the Oracle way: SET is SQL*Plus's, BEGIN opens a block
    cut = split("set search_path to hr;\nbegin;\nselect 1;");
    check(shape(cut) == "1-1p 2-3b", "SET and BEGIN for Oracle: " + shape(cut));

    // MySQL: SET is SQL, # is a comment, a backslash escapes in strings, and
    // DELIMITER changes what ends a statement until the next DELIMITER
    cut = split("set @a = 1;\n# a comment; still one\nselect 'it\\'s; one', \"x;y\", `a;b` from t;\n"
                "DELIMITER $$\n"
                "create procedure p()\nbegin\n  select 1;\n  select 2;\nend$$\n"
                "DELIMITER ;\n"
                "call p();\n", MySql);
    check(shape(cut) == "1-1 2-3 5-9 11-11", "a MySQL script: " + shape(cut));
    check(cut.size() == 4 && cut[0].sql == "set @a = 1" && cut[2].sql.startsWith("create procedure p()") && cut[2].sql.endsWith("end")
          && cut[3].sql == "call p()", "the statements of a MySQL script");
    // under a DELIMITER of its own plain statements still end at their
    // semicolon (each is run, each result shown); a body stays whole
    cut = split("DELIMITER //\nselect 1; select 2//\ninsert into t values (1);\nselect 3//\n"
                "create procedure p()\nbegin\n  select 1;\n  select 2;\nend//\n"
                "begin not atomic\n  select 1;\n  select 2;\nend//\nDELIMITER ;\nselect 4;\n", MySql);
    check(shape(cut) == "2-2 2-2 3-3 4-4 5-9 10-13 15-15", "statements under a DELIMITER of their own: " + shape(cut));
    check(cut.size() == 7 && cut[0].sql == "select 1" && cut[1].sql == "select 2" && cut[2].sql == "insert into t values (1)"
          && cut[3].sql == "select 3" && cut[4].sql.endsWith("end") && cut[5].sql.startsWith("begin not atomic") && cut[5].sql.endsWith("end"),
          "the statements under a DELIMITER of their own");
    // a routine ended by "/", as in Oracle; BEGIN alone is a transaction
    cut = split("create definer=`root`@`%` procedure p()\nbegin\n  select 1;\nend;\n/\nbegin;\nselect 1;\n", MySql);
    check(shape(cut) == "1-4 6-6 7-7", "a MySQL routine ended by /: " + shape(cut));

    // a statement that is all in /*! ... */ is one the server carries out
    // (a dump made by mysqldump starts and ends with such lines); a plain
    // comment by itself is none
    cut = split("/*!40101 SET @probe = 1 */;\n/* only a note */;\n/*M! set @m = 1 */;\nselect 1;\n", MySql);
    check(shape(cut) == "1-1 3-3 4-4", "statements in executable comments: " + shape(cut));
    check(cut.size() == 3 && cut[0].sql == "/*!40101 SET @probe = 1 */", "an executable comment goes to the server as written");
    cut = split("/*! set @probe = 1 */;\nselect 1;\n");
    check(shape(cut) == "2-2", "for Oracle /*! is a comment as any other: " + shape(cut));

    // PostgreSQL: a nested comment by itself is no statement, and one before
    // a statement leaves the statement's first word what it is
    cut = split("select 1; /* top /* inner */ outer */\n", Postgres);
    check(shape(cut) == "1-1" && cut[0].sql == "select 1", "a nested comment after the last statement: " + shape(cut));
    cut = split("/* top /* inner */ outer */ select 1;\nselect 2;\n", Postgres);
    check(shape(cut) == "1-1 2-2" && bare(cut[0].sql, Postgres) == "SELECT 1",
          "a nested comment before a statement: " + shape(cut) + " " + (cut.isEmpty() ? QString() : bare(cut[0].sql, Postgres)));
    cut = split("/* only /* a */ note */;\n/* a /* b /* c */ */ */ select 3;\n", Postgres);
    check(shape(cut) == "2-2" && bare(cut[0].sql, Postgres) == "SELECT 3", "comments nested twice, and one alone: " + shape(cut));
    check(bare("select /* a /* b */ c */ 1 -- d", Postgres) == "SELECT 1", "bare, nested: " + bare("select /* a /* b */ c */ 1 -- d", Postgres));
    // elsewhere a comment ends at the first "*/"
    check(bare("select /* a /* b */ 1") == "SELECT 1", "bare, not nested for Oracle: " + bare("select /* a /* b */ 1"));

    // Oracle: the comment after an EXEC is no part of the block made of it
    cut = split("exec p(1); -- report\nselect 1 from dual;\n");
    check(shape(cut) == "1-1b 2-2" && cut[0].sql == "BEGIN p(1); END;", "EXEC with a comment after it: " + shape(cut) + " " + (cut.isEmpty() ? QString() : cut[0].sql));
    // an alternative-quoted text holds quotes and "--" that end nothing
    cut = split("exec p(q'[it's--fine]'); -- comment\n");
    check(cut.size() == 1 && cut[0].sql == "BEGIN p(q'[it's--fine]'); END;", "EXEC with q'[...]' and a comment: " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec p('a--b', q'!x'y!') -- c\n");
    check(cut.size() == 1 && cut[0].sql == "BEGIN p('a--b', q'!x'y!'); END;", "EXEC with a string holding -- and q'!...!': " + (cut.isEmpty() ? QString() : cut[0].sql));
    // national text, in any case of its letters; a name that ends in q is no text
    cut = split("exec p(nq'[it's--fine]'); -- note\n");
    check(cut.size() == 1 && cut[0].sql == "BEGIN p(nq'[it's--fine]'); END;", "EXEC with nq'[...]': " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec p(Nq'{a'b;--c}', nQ'<d'e>'); -- note\n");
    check(cut.size() == 1 && cut[0].sql == "BEGIN p(Nq'{a'b;--c}', nQ'<d'e>'); END;", "EXEC with Nq and nQ: " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("select nq'[it's; good]' from dual;\nselect NQ'!a'b; c!' from dual;\n");
    check(cut.size() == 2 && cut[0].sql == "select nq'[it's; good]' from dual" && cut[1].sql == "select NQ'!a'b; c!' from dual",
          "nq'[...]' holding a semicolon: " + QString::number(cut.size()) + " [" + (cut.isEmpty() ? QString() : cut[0].sql) + "]");
    cut = split("select seq'x' from dual;\nselect 2 from dual;\n");
    check(cut.size() == 2 && cut[1].sql == "select 2 from dual", "a name that ends in q before a text: " + QString::number(cut.size()));
    cut = split("select xnq'[a]' from dual;\nselect 2 from dual;\n");
    check(cut.size() == 2 && cut[1].sql == "select 2 from dual", "a name that ends in nq before a text: " + QString::number(cut.size()));
    cut = split("exec p(1) -- report\n");
    check(shape(cut) == "1-1b" && cut[0].sql == "BEGIN p(1); END;", "EXEC without a semicolon, with a comment: " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec p('a -- b', \"x--y\") ; -- c\n");
    check(shape(cut) == "1-1b" && cut[0].sql == "BEGIN p('a -- b', \"x--y\"); END;", "hyphens in a text and a name stay: " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec p(1 /* -- in a comment */, 2);\n");
    check(shape(cut) == "1-1b" && cut[0].sql == "BEGIN p(1 /* -- in a comment */, 2); END;", "hyphens in a block comment stay: " + (cut.isEmpty() ? QString() : cut[0].sql));
    cut = split("exec p(1)\nexec q;\n");
    check(shape(cut) == "1-1b 2-2b" && cut[0].sql == "BEGIN p(1); END;" && cut[1].sql == "BEGIN q; END;", "EXEC with and without a semicolon: " + shape(cut));

    // MySQL: "--" is a comment only before a blank or the line's end
    cut = split("select 5--2; select 8;\nselect 9;\n", MySql);
    check(shape(cut) == "1-1 1-1 2-2" && cut[0].sql == "select 5--2", "minus minus is no comment for MySQL: " + shape(cut));
    check(bare("select 5--2", MySql) == "SELECT 5--2", "bare, minus minus: " + bare("select 5--2", MySql));
    cut = split("select 5 -- two; select 8;\nselect 9;\nselect 10 --\n;\nselect 11;--\tx; y\n", MySql);
    check(shape(cut) == "1-2 3-4 5-5" && bare(cut[0].sql, MySql) == "SELECT 5 SELECT 9", "a real comment of two hyphens: " + shape(cut)
          + " " + (cut.isEmpty() ? QString() : bare(cut[0].sql, MySql)));
    // elsewhere two hyphens are a comment whatever follows
    cut = split("select 5--2; select 8;\nselect 9;\n", Postgres);
    check(shape(cut) == "1-2", "minus minus is a comment for PostgreSQL: " + shape(cut));

    // MySQL: with NO_BACKSLASH_ESCAPES a backslash ends no text
    {
        const QString script = "select 'C:\\'; select 2;\nselect 3;\n";
        cut = split(script, MySql);
        check(shape(cut) == "1-2", "a backslash escapes the quote by default: " + shape(cut));
        cut = split(script, MySql, NoBackslashEscapes);
        check(shape(cut) == "1-1 1-1 2-2" && cut[0].sql == "select 'C:\\'", "NO_BACKSLASH_ESCAPES: the text ends at its quote: " + shape(cut));
        check(bare("select 'C:\\' as a, ') update' as b", MySql) != bare("select 'C:\\' as a, ') update' as b", MySql, true, NoBackslashEscapes),
              "bare reads a backslash by the mode");
        check(bare("select 'C:\\' as a, ') update' as b", MySql, true, NoBackslashEscapes) == "SELECT '' AS A, '' AS B",
              "bare, NO_BACKSLASH_ESCAPES: " + bare("select 'C:\\' as a, ') update' as b", MySql, true, NoBackslashEscapes));
        // a SET in the script changes the reading for what comes after it
        cut = split("set sql_mode = 'NO_BACKSLASH_ESCAPES';\n" + script + "set session sql_mode = '';\n" + script, MySql);
        check(shape(cut) == "1-1 2-2 2-2 3-3 4-4 5-6", "SET sql_mode in the script, on and off again: " + shape(cut));
        cut = split("set sql_mode = '';\n" + script, MySql, NoBackslashEscapes);
        check(shape(cut) == "1-1 2-3", "SET sql_mode = '' in the script: " + shape(cut));
        // ANSI_QUOTES: double quotes hold a name, where no backslash escapes
        cut = split("select 1 as \"a\\\"; select 2;\n", MySql, AnsiQuotes);
        check(shape(cut) == "1-1 1-1", "ANSI_QUOTES: a name in double quotes: " + shape(cut));
        cut = split("select 1 as \"a\\\"; select 2;\n", MySql);
        check(shape(cut) == "1-1", "double quotes hold a text by default: " + shape(cut));

        check(textModesAfter("select 1", NoBackslashEscapes) == NoBackslashEscapes, "no SET keeps the modes");
        check(textModesAfter("SET sql_mode = 'ANSI_QUOTES,NO_BACKSLASH_ESCAPES'", 0) == (AnsiQuotes | NoBackslashEscapes), "SET to two modes");
        check(textModesAfter("set @@session.sql_mode := \"no_backslash_escapes, strict_trans_tables\"", NoBackslashEscapes | AnsiQuotes) == (NoBackslashEscapes | AnsiQuotes | ModesUnknown),
              "with ANSI_QUOTES what stands in double quotes is no text: unknown");
        check(textModesAfter("set @@session.sql_mode := \"no_backslash_escapes, strict_trans_tables\"", 0) == NoBackslashEscapes, "SET in double quotes, lower case");
        check(textModesAfter("/* c */ -- d\nSET sql_mode /* path */ = 'NO_BACKSLASH_ESCAPES'", 0) == NoBackslashEscapes, "comments before and inside the SET");
        check(textModesAfter("SET SESSION `sql_mode` = 'ANSI_QUOTES'", 0) == AnsiQuotes, "the variable in backticks");
        check(textModesAfter("SET @sql_mode = 'NO_BACKSLASH_ESCAPES'", 0) == 0, "a variable of the user's with that name changes nothing");
        check(textModesAfter("SET @saved = @@sql_mode", AnsiQuotes) == (AnsiQuotes | ModesUnknown), "the mode read in a SET: not followed");
        check(textModesAfter("SET sql_mode = @saved_mode", NoBackslashEscapes) == (NoBackslashEscapes | ModesUnknown), "SET to a variable: unknown");
        check(textModesAfter("SET a = 1, sql_mode = 'ANSI_QUOTES'", 0) == ModesUnknown, "a SET of several: unknown");
        check(textModesAfter("EXECUTE apply_mode", 0) == ModesUnknown && textModesAfter("execute s using @a", AnsiQuotes) == (AnsiQuotes | ModesUnknown),
              "EXECUTE runs text that is not seen: unknown");
        check(textModesAfter("PREPARE apply_mode FROM 'SET SESSION sql_mode = ''NO_BACKSLASH_ESCAPES'''", 0) == 0, "PREPARE changes nothing");
        check(textModesAfter("SET SESSION sql_mode = 'ANSI'", 0) == AnsiQuotes, "ANSI holds ANSI_QUOTES");
        check(textModesAfter("SET sql_mode = ''", AnsiQuotes | NoBackslashEscapes) == 0, "SET to nothing");
        check(textModesAfter("SET sql_mode = concat(@@sql_mode, ',NO_BACKSLASH_ESCAPES')", AnsiQuotes) == (AnsiQuotes | ModesUnknown), "SET to an expression: unknown");
        check(textModesAfter("SET sql_mode = DEFAULT", 0) == ModesUnknown, "SET to DEFAULT: unknown");
        check(textModesAfter("SET GLOBAL sql_mode = 'NO_BACKSLASH_ESCAPES'", 0) == 0, "SET GLOBAL leaves this session alone");
        check(textModesAfter("SET @@global.sql_mode = 'NO_BACKSLASH_ESCAPES'", AnsiQuotes) == AnsiQuotes, "SET @@global leaves this session alone");
        check(textModesAfter("SET GLOBAL sql_mode = '', SESSION sql_mode = 'NO_BACKSLASH_ESCAPES'", 0) == ModesUnknown, "global and session in one SET: unknown");
        check(textModesAfter("update t set sql_mode = 'NO_BACKSLASH_ESCAPES'", 0) == 0, "a column of that name");
    }

    // MySQL: sql_mode left at something that cannot be read ahead. Where
    // the rest reads the same in every mode it is cut; where not, it is
    // handed on whole and cut when the mode is known.
    {
        const QString uncertain = "SET SESSION sql_mode=concat(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES');\n";
        cut = split(uncertain + "SELECT 1 AS a;\nSELECT 2;\n", MySql);
        check(shape(cut) == "1-1 2-2 3-3" && !cut[1].undecided && !cut[2].undecided, "the rest reads one way: cut as ever: " + shape(cut));
        cut = split(uncertain + "SELECT 'C:\\' AS path;\nSELECT 2;\n", MySql);
        check(cut.size() == 2 && shape(cut) == "1-1 2-3" && cut[1].undecided && cut[1].sql.startsWith("SELECT 'C:\\' AS path;\nSELECT 2;"),
              "a text that ends by the mode: the rest is undecided: " + shape(cut));
        if (cut.size() == 2)
        {
            QList<Statement> rest = splitRest(cut[1], MySql, NoBackslashEscapes);
            check(shape(rest) == "2-2 3-3" && rest.value(0).sql == "SELECT 'C:\\' AS path" && rest.value(1).sql == "SELECT 2",
                  "the rest, the mode known to have no escapes: " + shape(rest));
            rest = splitRest(cut[1], MySql, 0);
            check(shape(rest) == "2-3", "the rest, the mode known to escape: " + shape(rest));
        }
        // statements that agree stay cut, up to the first that does not
        cut = split("select 0;\n" + uncertain + "select 1; select 'it\\'s; done' as value1; select 3;\nselect 4;\n", MySql, NoBackslashEscapes);
        check(cut.size() == 4 && shape(cut) == "1-1 2-2 3-3 3-4" && cut[3].undecided && cut[3].sql.trimmed().startsWith("select 'it"),
              "undecided from the middle of a line: " + shape(cut) + " [" + cut.value(3).sql + "]");
        if (cut.size() == 4)
        {
            QList<Statement> rest = splitRest(cut[3], MySql, 0);
            check(shape(rest) == "3-3 3-3 4-4" && rest.value(0).sql == "select 'it\\'s; done' as value1" && rest.value(2).sql == "select 4",
                  "the rest of the line and the lines after it, escapes on: " + shape(rest) + " [" + rest.value(0).sql + "]");
        }
        // EXECUTE of what was prepared
        cut = split("PREPARE m FROM 'SET SESSION sql_mode = ''NO_BACKSLASH_ESCAPES''';\nEXECUTE m;\nSELECT 'C:\\' AS a, ') update' AS b;\nSELECT 2;\n", MySql);
        check(cut.size() == 3 && shape(cut) == "1-1 2-2 3-4" && cut[2].undecided, "EXECUTE, then a text that ends by the mode: " + shape(cut));
        cut = split("PREPARE m FROM 'select 1';\nEXECUTE m;\nDEALLOCATE PREPARE m;\n", MySql);
        check(shape(cut) == "1-1 2-2 3-3" && !cut.value(2).undecided, "EXECUTE, and nothing after it depends on the mode: " + shape(cut));
        // DELIMITER in force where the undecided rest begins
        cut = split("DELIMITER //\n" + QString(uncertain).replace(";\n", "//\n") + "select 'C:\\' as a; select 2//\nselect 3//\n", MySql);
        check(cut.size() == 2 && cut[1].undecided && cut[1].delimiter == "//", "undecided under DELIMITER: " + shape(cut) + " " + cut.value(1).delimiter);
        if (cut.size() == 2)
        {
            const QList<Statement> rest = splitRest(cut[1], MySql, NoBackslashEscapes);
            check(shape(rest) == "3-3 3-3 4-4" && rest.value(0).sql == "select 'C:\\' as a" && rest.value(2).sql == "select 3",
                  "the rest under DELIMITER, lines of the whole script: " + shape(rest) + " [" + rest.value(0).sql + "]");
        }
        // a mode set in a comment the server runs by its version: the server decides
        check(textModesAfter("/*!40101 SET SESSION sql_mode = 'NO_BACKSLASH_ESCAPES' */", 0) == ModesUnknown
              && textModesAfter("/*M!100100 SET sql_mode = '' */", AnsiQuotes) == (AnsiQuotes | ModesUnknown)
              && textModesAfter("/*!50000 EXECUTE m */", 0) == ModesUnknown
              && textModesAfter("select /*!80000 1 + */ 1", NoBackslashEscapes) == NoBackslashEscapes,
              "a mode set in an executable comment: unknown");
        cut = split("/*!40101 SET SESSION sql_mode = 'NO_BACKSLASH_ESCAPES' */;\nSELECT 'C:\\' AS path;\nSELECT 2;\n", MySql);
        check(cut.size() == 2 && shape(cut) == "1-1 2-3" && cut[1].undecided, "the rest after an executable comment that sets the mode: " + shape(cut));
        if (cut.size() == 2)
        {
            const QList<Statement> rest = splitRest(cut[1], MySql, NoBackslashEscapes);
            check(shape(rest) == "2-2 3-3" && rest.value(0).sql == "SELECT 'C:\\' AS path" && rest.value(1).sql == "SELECT 2",
                  "that rest, the comment having run: " + shape(rest));
            check(shape(splitRest(cut[1], MySql, 0)) == "2-3", "that rest, the comment passed over");
        }
        // the mode not known as the script starts
        cut = split("SELECT 0;\nSELECT 'C:\\' AS path;\nSELECT 2;\n", MySql, ModesUnknown);
        check(cut.size() == 2 && shape(cut) == "1-1 2-3" && !cut[0].undecided && cut[1].undecided, "unknown from the start: cut where the readings agree: " + shape(cut));
        cut = split("SELECT 'C:\\' AS path;\nSELECT 2;\n", MySql, ModesUnknown | AnsiQuotes);
        check(cut.size() == 1 && shape(cut) == "1-2" && cut[0].undecided && cut[0].sql.startsWith("SELECT 'C:"),
              "unknown from the start, the first statement read two ways: all undecided: " + shape(cut));
        cut = split("SELECT 1;\nSELECT 2;\n", MySql, ModesUnknown);
        check(shape(cut) == "1-1 2-2" && !cut.value(1).undecided, "unknown from the start, one reading: cut as ever");
        cut = splitUnrun("SELECT 'C:\\' AS path;\nSELECT 2;\n", MySql, NoBackslashEscapes);
        check(shape(cut) == "1-1 2-2", "the tab's mode decides for the statement at the cursor: " + shape(cut));
        cut = splitUnrun("SELECT 'C:\\' AS path;\nSELECT 2;\n", MySql, 0);
        check(shape(cut) == "1-2", "and the other way: " + shape(cut));
        // a SET earlier in the text has not run: the tab's mode holds to the end
        cut = splitUnrun("SET SESSION sql_mode='';\nSELECT 'C:\\' AS path;\nSELECT 20;\n", MySql, NoBackslashEscapes);
        check(shape(cut) == "1-1 2-2 3-3" && cut.value(1).sql == "SELECT 'C:\\' AS path" && cut.value(2).sql == "SELECT 20",
              "an unexecuted SET does not change the cut at the cursor: " + shape(cut));
        cut = splitUnrun("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';\nSELECT 'C:\\' AS path;\nSELECT 20;\n", MySql, 0);
        check(shape(cut) == "1-1 2-3", "nor one that would set the mode: " + shape(cut));
        cut = splitUnrun("SELECT 10;\nSELECT 'C:\\' AS path;\nSELECT 20;\n", MySql, ModesUnknown);
        check(cut.size() == 2 && shape(cut) == "1-1 2-3" && cut[1].undecided, "at the cursor with the mode unknown: undecided from the second line: " + shape(cut));
        cut = splitUnrun("SET SESSION sql_mode='';\nSELECT 'C:\\' AS path;\nSELECT 20;\n", MySql, ModesUnknown);
        check(cut.size() == 2 && cut[1].undecided, "and a SET in the text does not make it known: " + shape(cut));
        // where a statement stands: the "/" that ends it is not its end
    {
        QList<Statement> at = splitUnrun("SELECT 10 FROM dual; SELECT 20 FROM dual\n  /\n", Oracle, 0);
        check(at.size() == 2 && at.value(1).sql == "SELECT 20 FROM dual" && at.value(1).firstLine == 1 && at.value(1).lastLine == 1
              && at.value(1).firstColumn == 21 && at.value(1).endColumn == 40,
              QString("a statement ended by \"/\" ends on its own line: %1 at %2-%3").arg(shape(at)).arg(at.value(1).firstColumn).arg(at.value(1).endColumn));
        at = splitUnrun("SELECT 10 FROM dual; BEGIN\n NULL;\nEND;\n/\n", Oracle, 0);
        check(at.size() == 2 && at.value(1).sql == "BEGIN\n NULL;\nEND;" && at.value(1).lastLine == 3 && at.value(1).endColumn == 4,
              QString("a block ended by \"/\": %1, ends at %2").arg(shape(at)).arg(at.value(1).endColumn));
        // a comment behind a statement on its line does not begin the next
        at = splitUnrun("SELECT 10; -- ten\nSELECT 20;\n", Postgres, 0);
        check(shape(at) == "1-1 2-2" && at.value(1).sql == "SELECT 20", "a line comment behind a statement: " + shape(at) + " " + at.value(1).sql);
        at = splitUnrun("SELECT 10; /* ten */\nSELECT 20;\n", Oracle, 0);
        check(shape(at) == "1-1 2-2" && at.value(1).sql == "SELECT 20", "a block comment behind a statement: " + shape(at));
        at = splitUnrun("SELECT 10; /* ten */ SELECT 20;\n", Oracle, 0);
        check(shape(at) == "1-1 1-1" && at.value(1).sql == "SELECT 20" && at.value(1).firstColumn == 21, "and one between two on a line: " + shape(at));
        at = splitUnrun("SELECT 10; /*!50000 SELECT 20 */;\n", MySql, 0);
        check(at.size() == 2, "a comment MySQL runs is a statement: " + shape(at));
        at = splitUnrun("-- above\nSELECT 20;\n", Oracle, 0);
        check(shape(at) == "1-2", "a comment on its own line above a statement is part of it: " + shape(at));
        at = splitUnrun("SELECT 10; -- ten\n-- above\nSELECT 20;\n", Oracle, 0);
        check(shape(at) == "1-1 2-3", "also under a line with a comment behind its statement: " + shape(at));
        // a blank line ends a statement between statements only
        at = splitUnrun("select 1\n\nselect 2\n", Oracle, 0, true);
        check(shape(at) == "1-1 3-3", "a blank line ends a statement: " + shape(at));
        at = splitUnrun("select 1\n\nselect 2\n", Oracle, 0);
        check(shape(at) == "1-3", "and does not unless asked: " + shape(at));
        // where a written end may have been forgotten
        check(at.value(0).blankInside == 2, QString("the blank line inside is named: %1").arg(at.value(0).blankInside));
        at = splitUnrun("select 1\n\nselect 2\n", Oracle, 0, true);
        check(at.value(0).blankInside == 0 && at.value(1).blankInside == 0, "not where blank lines may end");
        at = splitUnrun("select 1;\n\nselect 2;\n-- note\n\nselect 3 from\n\n  dual;\n", Oracle, 0);
        check(shape(at) == "1-1 3-3 4-8" && at.value(0).blankInside == 0 && at.value(1).blankInside == 0 && at.value(2).blankInside == 7,
              QString("not between ended statements, nor under a comment alone: %1 %2").arg(shape(at)).arg(at.value(2).blankInside));
        at = splitUnrun("select (1\n\n) from dual;\nbegin\n  null;\n\nend;\n/\n", Oracle, 0);
        check(at.value(0).blankInside == 0 && at.value(1).blankInside == 0, "not inside brackets or a block");
        at = splitUnrun("select 1\n\nselect 2;\n", Postgres, 0);
        check(at.value(0).blankInside == 2, "PostgreSQL too");
        at = splitUnrun("select 1\n\nselect 2;\n", MySql, 0);
        check(at.value(0).blankInside == 2, "MySQL too");
        // A unit behind a blank line ends what stands above it, its ; missing,
        // in every mode: nothing of the unit stands alone
        {
            struct Case { const char *text; Dialect dialect; const char *shape; };
            const Case cases[] = {
                { "SELECT 1 FROM dual\n\nBEGIN\n IF 1 = 0 THEN\n  NULL;\n  DELETE FROM demo WHERE id=7;\n END IF;\nEND;\n/\nSELECT 42 FROM dual;\n", Oracle, "1-1 3-8b 10-10" },
                { "-- c\nSELECT 1 FROM dual\n\nDECLARE\n n NUMBER;\nBEGIN\n IF 1 = 0 THEN\n  COMMIT;\n END IF;\nEND;\n/\nSELECT 42 FROM dual;\n", Oracle, "1-2 4-10b 12-12" },
                { "SELECT 1 FROM dual\r\n\r\nBEGIN\r\n IF 1 = 0 THEN\r\n  DELETE FROM demo WHERE id=7;\r\n END IF;\r\nEND;\r\n/\r\nSELECT 42 FROM dual;\r\n", Oracle, "1-1 3-7b 9-9" },
                { "SELECT 1 FROM dual\n\nCREATE OR REPLACE PROCEDURE p IS\nBEGIN\n DELETE FROM demo WHERE id=7;\nEND;\n/\nSELECT 42 FROM dual;\n", Oracle, "1-1 3-6b 8-8" },
                { "SELECT 1\n\nCREATE PROCEDURE p()\nBEGIN\n IF 1 = 0 THEN\n  DELETE FROM demo WHERE id=7;\n END IF;\nEND;\nSELECT 42;\n", MySql, "1-1 3-8 9-9" },
                { "SELECT 1\n\nCREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n DELETE FROM demo WHERE id=7;\nEND;\nSELECT 42;\n", Postgres, "1-1 3-6 7-7" },
                // BEGIN ATOMIC as a parameter and its type: no body opens in brackets
                { "CREATE FUNCTION f(begin atomic) RETURNS integer LANGUAGE SQL AS $$ SELECT 1 $$;\nSELECT 42;\nSELECT 43;\n", Postgres, "1-1 2-2 3-3" },
                { "CREATE FUNCTION f(begin atomic) RETURNS integer LANGUAGE SQL\nBEGIN ATOMIC\n SELECT 1;\n DELETE FROM demo WHERE id=7;\nEND;\nSELECT 42;\n", Postgres, "1-5 6-6" },
            };
            for (const Case &one : cases)
                for (const bool ends : { false, true })
                {
                    const QList<Statement> cut = splitUnrun(one.text, one.dialect, 0, ends);
                    check(shape(cut) == one.shape, QString("a unit behind a blank line, its ; missing above (%1): %2, wanted %3 in\n%4")
                                                       .arg(ends ? "blank lines end" : "only written ends", shape(cut), one.shape, one.text));
                }
            // The text above a unit, with no written end, is marked, and is
            // run neither alone nor in a script; its ; written, it is not
            struct Marked { const char *text; Dialect dialect; const char *shape; int unitLine; const char *blankShape = nullptr; bool blankMarked = false; };
            const Marked marked[] = {
                { "DELETE FROM demo WHERE id=7\n\nBEGIN\n COMMIT;\nEND;\n/\n", Oracle, "1-1 3-5b", 3 },
                { "SET SQLBLANKLINES ON\nDELETE FROM demo WHERE id=7\n\nBEGIN\n COMMIT;\nEND;\n/\n", Oracle, "1-1p 2-2 4-6b", 4, nullptr, true },
                { "SELECT 1 FROM dual\n\nBEGIN\n IF 1 = 0 THEN\n  DELETE FROM demo WHERE id=7;\n END IF;\nEND;\n/\nSELECT 42 FROM dual;\n", Oracle, "1-1 3-7b 9-9", 3 },
                { "UPDATE demo SET a = 1\n\n<<outer>>\nBEGIN\n COMMIT;\nEND;\n/\n", Oracle, "1-1 3-6b", 3 },
                { "DELETE FROM demo WHERE id=7\n\nCREATE PROCEDURE p()\nBEGIN\n COMMIT;\nEND;\n\nSELECT 42;\n", MySql, "1-1 3-6 8-8", 3 },
                { "DELETE FROM demo WHERE id=7\n\nCREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n COMMIT;\nEND;\nSELECT 42;\n", Postgres, "1-1 3-6 7-7", 3 },
            };
            for (const Marked &one : marked)
            {
                for (const int mode : { 0, 1, 2 }) // the script; the cursor with only written ends; with blank lines ending
                {
                    const QList<Statement> cut = mode == 0 ? split(one.text, one.dialect, 0) : splitUnrun(one.text, one.dialect, 0, mode == 2);
                    const Statement *above = nullptr;
                    for (const Statement &each : cut)
                        if (!each.sqlplus && !above)
                            above = &each;
                    // where blank lines end statements the text above ends there by the user's choice
                    // (and SET SQLBLANKLINES ON says they do not)
                    const int wanted = mode == 2 && !one.blankMarked ? 0 : one.unitLine;
                    // MySQL: with no DELIMITER a routine ends at a blank line behind its END only where blank lines may end
                    const QString want = mode == 2 && one.blankShape ? one.blankShape : one.shape;
                    check(shape(cut) == want && above && above->unitBelow == wanted,
                          QString("cut %1: %2 (wanted %3), the text above marked %4 (wanted %5) in\n%6").arg(mode).arg(shape(cut), want)
                              .arg(above ? above->unitBelow : -1).arg(wanted).arg(one.text));
                    for (const Statement &each : cut)
                        check(&each == above || each.unitBelow == 0, "only the text above is marked");
                }
                // its end written: nothing is marked, and the same pieces stand
                QString ended = one.text;
                ended.replace(QRegularExpression("^((?:SET SQLBLANKLINES ON\n)?[^\n]+)\n"), "\\1;\n");
                for (const Statement &each : split(ended, one.dialect, 0))
                    check(each.unitBelow == 0, "with its ; written nothing is marked: " + ended);
            }
        }
        // Many blank lines and a long comment before the next word: looked
        // at once, not once for each blank line
        {
            const QString text = "SELECT 1\n" + QString("\n").repeated(400) + "/*" + QString(256000, 'x') + "*/ FROM demo;\n";
            for (const Dialect dialect : { Oracle, MySql, Postgres })
            {
                QElapsedTimer timer;
                timer.start();
                const QList<Statement> cut = splitUnrun(text, dialect, 0);
                check(cut.size() == 1 && timer.elapsed() < 150, QString("400 blank lines and a long comment: %1 statements in %2 ms").arg(cut.size()).arg(timer.elapsed()));
            }
        }
        at = splitUnrun("-- alone\n\nselect 2;\n", Oracle, 0, true);
        check(shape(at) == "3-3", "a comment above a blank line belongs to nothing: " + shape(at));
        at = splitUnrun("SELECT $$\n\nSELECT 30;\n\n$$ AS script;\nSELECT 2;\n", Postgres, 0, true);
        check(shape(at) == "1-5 6-6" && at.value(0).sql == "SELECT $$\n\nSELECT 30;\n\n$$ AS script", "not inside dollar quotes: " + shape(at));
        at = splitUnrun("SELECT $$\nSELECT 30;\n$$;\n", Postgres, 0, true);
        check(at.size() == 1 && at.value(0).sql == "SELECT $$\nSELECT 30;\n$$", "dollar quotes keep their semicolon and their end: " + at.value(0).sql);
        at = splitUnrun("select 1 /*\n\nselect 3;\n\n*/ from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5", "not inside a comment: " + shape(at));
        at = splitUnrun("select 'a\n\nb' from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-3", "not inside a text: " + shape(at));
        at = splitUnrun("begin\n  null;\n\n  null;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5b 7-7", "not inside a block, but behind its slash: " + shape(at));
        at = splitUnrun("begin\n  null;\n\n  null;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b", "not inside a block, but behind its slash, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("begin\n  if true then\n    null;\n  end if;\n\n  null;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b 9-9", "END IF is no end of the block: " + shape(at));
        at = splitUnrun("begin\n  if true then\n    null;\n  end if;\n\n  null;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-9b", "END IF is no end of the block, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("create type t as object (a number);\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-1b 3-3", "a type without a body ends at its slash: " + shape(at));
        at = splitUnrun("create type t as object (a number);\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-3b", "a type without a body ends at its slash, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("create procedure p() begin\n select 1;\n\n select 2;\nend\n\nselect 3;\n", MySql, 0, true);
        check(shape(at) == "1-5 7-7", "a MySQL routine with a blank line in its body: " + shape(at));
        at = splitUnrun("DELIMITER //\nSELECT 10// SELECT 20//\nDELIMITER ;\n", MySql, 0, true);
        check(at.size() == 2 && at.value(1).sql == "SELECT 20" && at.value(1).firstColumn == 12 && at.value(1).endColumn == 23,
              QString("under DELIMITER the delimiter is no part of the statement: %1 [%2]").arg(shape(at), at.value(1).sql) + QString(" %1-%2").arg(at.value(1).firstColumn).arg(at.value(1).endColumn));
        // nothing inside a block that is still open is a statement of its own
        at = splitUnrun("BEGIN\n IF FALSE THEN\n   BEGIN NULL; END;\n\n   COMMIT;\n END IF;\nEND;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b 9-9", "a blank line behind an inner END: " + shape(at));
        at = splitUnrun("declare\n function f return number is\n begin\n  return 1;\n end;\n\nbegin\n null;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-9b 11-11", "a blank line behind a local function: " + shape(at));
        at = splitUnrun("declare\n function f return number is\n begin\n  return 1;\n end;\n\nbegin\n null;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-11b", "a blank line behind a local function, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("begin\n x := case when a then 1 else 2 end;\n\n commit;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5b 7-7", "a blank line behind a CASE expression: " + shape(at));
        at = splitUnrun("begin\n x := case when a then 1 else 2 end;\n\n commit;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b", "a blank line behind a CASE expression, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("begin\n case\n when a then null;\n end case;\n\n commit;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b 9-9", "a blank line behind END CASE: " + shape(at));
        at = splitUnrun("begin\n case\n when a then null;\n end case;\n\n commit;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-9b", "a blank line behind END CASE, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("create package p is\n procedure a;\n\n procedure b;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5b 7-7", "a package with blank lines: " + shape(at));
        at = splitUnrun("create package p is\n procedure a;\n\n procedure b;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b", "a package with blank lines, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("create package body p is\n procedure a is begin null; end;\n\n procedure b is begin null; end;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5b 7-7", "a package body with blank lines: " + shape(at));
        at = splitUnrun("create package body p is\n procedure a is begin null; end;\n\n procedure b is begin null; end;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-7b", "a package body with blank lines, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("with function f return number is begin return 1; end;\n\nselect f from dual;\n/\nselect 2 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-3b 5-5", "a query behind its function, a blank line between: " + shape(at));
        at = splitUnrun("with function f return number is begin return 1; end;\n\nselect f from dual;\n\nselect 2 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5b", "a query behind its function, a blank line between, and without a slash the unit goes on: " + shape(at));
        at = splitUnrun("create procedure p() begin\n if false then\n  begin select 1; end;\n\n  select 36;\n end if;\nend\n\nselect 3;\n", MySql, 0, true);
        check(shape(at) == "1-7 9-9", "a MySQL routine, a blank line behind an inner END: " + shape(at));
        // PostgreSQL, as psql: no end inside brackets or a body written BEGIN ATOMIC
        at = splitUnrun("CREATE RULE r AS ON INSERT TO t DO ALSO (INSERT INTO a VALUES (1); INSERT INTO b VALUES (2));\nSELECT 2;\n", Postgres, 0);
        check(shape(at) == "1-1 2-2" && at.value(0).sql.endsWith("VALUES (2))"), "a semicolon inside brackets ends nothing: " + shape(at));
        at = splitUnrun("CREATE FUNCTION f(a int) RETURNS int LANGUAGE sql\nBEGIN ATOMIC\n  SELECT 1;\n  SELECT CASE WHEN a > 0 THEN 1 ELSE 2 END;\nEND;\nSELECT 2;\n", Postgres, 0);
        check(shape(at) == "1-5 6-6" && at.value(0).sql.endsWith("END"), "a body written BEGIN ATOMIC keeps its semicolons: " + shape(at));
        at = splitUnrun("BEGIN;\nSELECT 1;\nEND;\n", Postgres, 0);
        check(shape(at) == "1-1 2-2 3-3", "a transaction's BEGIN opens no body: " + shape(at));
        at = splitUnrun("SELECT 1);\nSELECT 2;\n", Postgres, 0);
        check(shape(at) == "1-1 2-2", "a bracket closed that was never opened: " + shape(at));
        // a comment behind a statement, to its real end
        at = splitUnrun("SELECT 10; /* ten\n still ten */\nSELECT 20;\n", Postgres, 0);
        check(shape(at) == "1-1 3-3" && at.value(1).sql == "SELECT 20", "a comment behind a statement that goes on to the next line: " + shape(at));
        at = splitUnrun("SELECT 10; /* a /* b */ c */\nSELECT 20;\n", Postgres, 0);
        check(shape(at) == "1-1 2-2" && at.value(1).sql == "SELECT 20", "a nested one: " + shape(at) + " " + at.value(1).sql);
        at = splitUnrun("SELECT 10; /* ten\n still ten */ SELECT 20;\n", Oracle, 0);
        check(shape(at) == "1-1 2-2" && at.value(1).sql == "SELECT 20" && at.value(1).firstColumn == 14, "and a statement behind its end: " + shape(at));
        at = splitUnrun("SELECT 10; /* ten */ SELECT 20;\nSELECT 30;", Oracle, 0);
        check(shape(at) == "1-1 1-1 2-2", "three with a comment between the first two: " + shape(at));
        // line ends of Windows
        at = splitUnrun("SELECT $$\r\nSELECT 30;\r\n$$;\r\n", Postgres, 0, true);
        check(at.size() == 1 && at.value(0).sql == "SELECT $$\r\nSELECT 30;\r\n$$" && !at.value(0).rewritten, "dollar quotes with CR LF: " + at.value(0).sql);
        at = splitUnrun("select 1\r\n\r\nselect 2\r\n", Oracle, 0, true);
        check(shape(at) == "1-1 3-3" && at.value(0).endColumn == 8, "a blank line with CR LF: " + shape(at));

        // A blank line ends a statement only where the grammar says so
        at = splitUnrun("select a\n\nfrom t\n\nwhere a = 1;\nselect 2 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-5 6-6" && at.value(0).joined && at.value(0).sql == "select a\n\nfrom t\n\nwhere a = 1",
              "blank lines inside a query are no ends: " + shape(at));
        at = splitUnrun("select 1 from dual\n\nselect 2 from dual\n\n\nselect 3\n\nfrom dual\n", Oracle, 0, true);
        check(shape(at) == "1-1 3-3 6-8" && !at.value(0).joined && at.value(2).sql == "select 3\n\nfrom dual",
              "ends between queries, none inside the last: " + shape(at));
        at = splitUnrun("update t\n\nset a = 1\n\nwhere b = 2;\n", Oracle, 0, true);
        check(shape(at) == "1-5" && at.value(0).sql == "update t\n\nset a = 1\n\nwhere b = 2", "SET behind a blank line in an UPDATE is no command: " + shape(at));
        at = splitUnrun("select 1 from dual\n\nset serveroutput on\n\nselect 2 from dual\n", Oracle, 0, true);
        check(shape(at) == "1-1 3-3p 5-5", "SET behind a complete statement and a blank line is a command: " + shape(at));
        at = splitUnrun("select * from t\n\nstart with a = 1\nconnect by prior a = b;\n", Oracle, 0, true);
        check(shape(at) == "1-4", "START WITH behind a blank line is no command: " + shape(at));
        at = splitUnrun("select 1 from\n\nprompt it's here\nselect 2 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-1 3-3p 4-4", "PROMPT has no reading as SQL: " + shape(at));
        at = splitUnrun("select a\n\nfrom t\n\nwhere a = 1;\nselect 2;\n", Postgres, 0, true);
        check(shape(at) == "1-5 6-6", "PostgreSQL, blank lines inside a query: " + shape(at));
        at = splitUnrun("select 1\n\nselect 2\n\nfrom t;\n", MySql, 0, true);
        check(shape(at) == "1-1 3-5", "MySQL, an end and a blank line inside: " + shape(at));
        at = splitUnrun("select 1\n\nselect 2\n\nfrom t;\n", MySql, ModesUnknown, true);
        check(shape(at) == "1-1 3-5", "MySQL, the mode unknown and nothing that depends on it: " + shape(at));

        at = splitUnrun("create table t (a number)\n\n/\ncreate index i\non t (a);\n", Oracle, 0, true);
        check(shape(at) == "1-1 4-5" && !at.value(0).blankEnd, "a slash behind a blank line is the end written out: " + shape(at));
        at = splitUnrun("select a\n\n;\nfrom t\n", Postgres, 0, true);
        check(shape(at) == "1-1 4-4", "and a semicolon on a line of its own: " + shape(at));

        // SET SQLBLANKLINES: the blank lines below belong to their statements
        const QString merge = "SET SQLBLANKLINES ON\nMERGE INTO t\n\nUSING s ON (t.a = s.a)\n\nWHEN MATCHED THEN UPDATE SET t.b = s.b;\n";
        at = splitUnrun(merge, Oracle, 0, true);
        check(shape(at) == "1-1p 2-6" && at.value(1).sql.startsWith("MERGE INTO t") && at.value(1).sql.endsWith("s.b"),
              "SET SQLBLANKLINES ON above a MERGE: the MERGE alone is the statement: " + shape(at));
        at = splitUnrun(merge, Oracle, 0, false);
        check(shape(at) == "1-1p 2-6", "the same when only ; and / end a statement: " + shape(at));
        at = splitUnrun("set sqlbl on;\nselect 1 from dual\n\nselect 2 from dual;\nSET SQLBLANKLINES OFF\nselect 3 from dual\n\nselect 4 from dual;\n", Oracle, 0, true);
        check(shape(at) == "1-1p 2-4 5-5p 6-6 8-8", "ON to the next OFF, which gives the blank lines back: " + shape(at));
        at = splitUnrun("set sqlblanklines off\nselect 1 from dual\n\nselect 2 from dual;\n", Oracle, 0, false);
        check(shape(at) == "1-1p 2-4", "OFF gives no more than the preference: " + shape(at));

        // A blank line that may be an end does not lose what is open: a
        // routine, a bracket, the beginning of a unit
        {
            const QString routine = "CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n\n  SELECT 1;\n  DELETE FROM demo WHERE id = 7;\nEND;\nSELECT 2;\n";
            at = splitUnrun(routine, Postgres, 0, true);
            check(shape(at) == "1-6 7-7" && at.value(0).sql.endsWith("END"), "PostgreSQL, a blank line in a body written BEGIN ATOMIC: " + shape(at));
            at = splitUnrun(routine, Postgres, 0, false);
            check(shape(at) == "1-6 7-7", "the same with only written ends: " + shape(at));
            check(shape(split(routine, Postgres)) == "1-6 7-7", "the same as a script: " + shape(split(routine, Postgres)));
            at = splitUnrun("CREATE PROCEDURE p() LANGUAGE SQL\n\nBEGIN ATOMIC\n  SELECT 1;\n  DELETE FROM demo WHERE id = 7;\nEND;\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-6 7-7", "PostgreSQL, a blank line before BEGIN ATOMIC: " + shape(at));
            at = splitUnrun("SELECT 1\n\nCREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n  SELECT 1;\n  DELETE FROM demo WHERE id = 7;\nEND;\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-1 3-7 8-8", "PostgreSQL, a routine behind a query without its end: " + shape(at));
            at = splitUnrun("CREATE RULE r AS ON INSERT TO t DO ALSO (\n\n  INSERT INTO a VALUES (1);\n\n  DELETE FROM demo WHERE id = 7);\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-5 6-6", "PostgreSQL, blank lines inside the brackets of a rule: " + shape(at));
            at = splitUnrun("CREATE RULE r AS ON INSERT TO t\n\nDO ALSO (INSERT INTO a VALUES (1); DELETE FROM demo WHERE id = 7);\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-3 4-4", "PostgreSQL, a blank line before the brackets of a rule: " + shape(at));
            at = splitUnrun("create or replace\n\nprocedure p is\nbegin\n  delete from demo where id = 7;\nend;\n/\nselect 2 from dual;\n", Oracle, 0, true);
            check(shape(at) == "1-6b 8-8", "Oracle, a blank line between CREATE OR REPLACE and PROCEDURE: " + shape(at));
            at = splitUnrun("create\n\nor replace\n\nprocedure p is\nbegin\n  delete from demo where id = 7;\nend;\n/\n", Oracle, 0, true);
            check(shape(at) == "1-8b", "Oracle, two of them: " + shape(at));
            at = splitUnrun("select 1 from dual\n\ncreate or replace\n\nprocedure p is\nbegin\n  delete from demo where id = 7;\nend;\n/\nselect 2 from dual;\n", Oracle, 0, true);
            check(shape(at) == "1-1 3-8b 10-10", "Oracle, the same behind a query without its end: " + shape(at));
            at = splitUnrun("select 1 from dual\n\nselect 2 from dual\n\nbegin\n  delete from demo where id = 7;\n  null;\nend;\n/\n", Oracle, 0, true);
            check(shape(at) == "1-1 3-3 5-8b", "Oracle, a block behind two queries without ends: " + shape(at));
            at = splitUnrun("create\n\nprocedure p() begin\n  delete from demo where id = 7;\n  select 1;\nend\n\nselect 3;\n", MySql, 0, true);
            check(shape(at) == "1-6 8-8", "MySQL, a blank line between CREATE and PROCEDURE: " + shape(at));
            at = splitUnrun("select 1\n\ncreate procedure p() begin\n  delete from demo where id = 7;\n  select 1;\nend\n\nselect 3;\n", MySql, 0, true);
            check(shape(at) == "1-1 3-6 8-8", "MySQL, a routine behind a query without its end: " + shape(at));
            at = splitUnrun("begin not atomic\n  delete from demo where id = 7;\n  select 1;\nend\n\nselect 3;\n", MySql, 0, true);
            check(shape(at) == "1-4 6-6", "MariaDB, BEGIN NOT ATOMIC without a delimiter is whole: " + shape(at));
            at = splitUnrun("begin;\nselect 1;\ncommit;\n", MySql, 0, true);
            check(shape(at) == "1-1 2-2 3-3", "MySQL, a transaction's BEGIN is no body: " + shape(at));
            at = splitUnrun("select 1 from dual\n\n-- a note\n-- of two lines\n\nselect 2 from dual;\n", Oracle, 0, true);
            check(shape(at) == "1-1 6-6" && at.value(1).sql == "select 2 from dual", "comments alone between two blank lines belong to nothing: " + shape(at));
            at = splitUnrun("select 1\n\n-- a note\n\nfrom dual;\n", Oracle, 0, true);
            check(shape(at) == "1-5", "and a statement goes on behind them: " + shape(at));
            // A bracket that is never closed: no blank line below it is an
            // end, as no semicolon is. What is open belongs to the text above.
            at = splitUnrun("SELECT count(1\n\nSELECT 2;\n\nSELECT 3;\n\nSELECT (4);\n", Postgres, 0, true);
            check(shape(at) == "1-7", "PostgreSQL, a bracket left open takes the text below it: " + shape(at));
            at = splitUnrun("SELECT count(1\n\nSELECT 2\n\nSELECT 3\n\nSELECT 4;\n", Postgres, 0, true);
            check(shape(at) == "1-7", "PostgreSQL, the same without a semicolon in between: " + shape(at));
            at = splitUnrun("SELECT 0;\n\nSELECT count(1\n", Postgres, 0, true);
            check(shape(at) == "1-1 3-3", "PostgreSQL, a bracket left open at the end of the text: " + shape(at));
            at = splitUnrun("SELECT 0\n\nSELECT count(1\n\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-5", "PostgreSQL, what stands above an open bracket and its semicolons is not parted from it: " + shape(at));
            // END, CASE and BEGIN as names inside a body close and open nothing
            for (const Dialect dialect : { MySql, Postgres })
            {
                const QString head = dialect == MySql ? "CREATE PROCEDURE p()\nBEGIN\n" : "CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n";
                const QString name = dialect == MySql ? "MySQL" : "PostgreSQL";
                for (const QString &line : { QString("SELECT 1 AS end;"), QString("SELECT t.end FROM (SELECT 1 AS end) t WHERE 1 = t.end;"),
                                             QString("SELECT 1 FROM demo t WHERE 1 = t.end;"), QString("SELECT 1 AS /* a */ end;"), QString("SELECT t . -- x\n end FROM demo t;"),
                                             QString("SELECT 1 AS ending;"), QString("SELECT 1 AS end_date;"), QString("SELECT 1 AS \"end\";"),
                                             QString("SELECT 1 AS begin, 2 AS case;"), QString("SELECT t.case, t.begin FROM demo t;"),
                                             QString("SELECT CASE WHEN 1 = 1 THEN 2 END;"), QString("SELECT CASE WHEN 1 = 1 THEN 2 END AS end;"),
                                             QString("SELECT CASE WHEN t.end = 1 THEN CASE WHEN 2 = 2 THEN 3 END END FROM demo t;") })
                {
                    const QString text = head + " " + line + "\n\n DELETE FROM demo WHERE id=7;\nEND;\n\nSELECT 3;\n";
                    const int lines = int(line.count('\n'));
                    const QString wanted = QString("1-%1 %2-%2").arg(6 + lines).arg(8 + lines);
                    check(shape(splitUnrun(text, dialect, 0, true)) == wanted, name + ", blank lines can end, a body with [" + line + "]: " + shape(splitUnrun(text, dialect, 0, true)));
                    if (dialect == Postgres)
                    {
                        check(shape(splitUnrun(text, dialect, 0, false)) == wanted, name + ", written ends, a body with [" + line + "]: " + shape(splitUnrun(text, dialect, 0, false)));
                        check(shape(split(text, dialect)) == wanted, name + ", as a script, a body with [" + line + "]: " + shape(split(text, dialect)));
                    }
                }
            }
            at = splitUnrun("DELIMITER //\nCREATE PROCEDURE p()\nBEGIN\n SELECT 1 AS end;\n\n DELETE FROM demo WHERE id=7;\nEND//\nDELIMITER ;\n", MySql, 0, true);
            check(shape(at) == "2-7", "MySQL, the same under a delimiter: " + shape(at));
            // PostgreSQL: BEGIN alone opens no body; it is a name there
            {
                const auto three = [&](const QString &text, const QString &wanted, const QString &what)
                {
                    check(shape(splitUnrun(text, Postgres, 0, true)) == wanted, "PostgreSQL, blank lines can end, " + what + ": " + shape(splitUnrun(text, Postgres, 0, true)));
                    check(shape(splitUnrun(text, Postgres, 0, false)) == wanted, "PostgreSQL, written ends, " + what + ": " + shape(splitUnrun(text, Postgres, 0, false)));
                    check(shape(split(text, Postgres)) == wanted, "PostgreSQL, as a script, " + what + ": " + shape(split(text, Postgres)));
                };
                for (const QString &header : { QString("f(begin integer)"), QString("f(\"begin\" integer)"), QString("f(n integer)"), QString("begin()"),
                                               QString("public.begin()"), QString("f(OUT begin integer)") })
                    three("CREATE FUNCTION " + header + " RETURNS integer LANGUAGE SQL AS $$ SELECT 1 $$;\nSELECT 42;\nSELECT 43;\n", "1-1 2-2 3-3",
                          "a routine headed " + header);
                three("CREATE FUNCTION f(begin integer) RETURNS integer LANGUAGE SQL BEGIN /* x */ ATOMIC SELECT 1; END;\nSELECT 42;\nSELECT 43;\n", "1-1 2-2 3-3",
                      "a parameter named begin before a real body");
                three("CREATE FUNCTION begin() RETURNS integer LANGUAGE SQL\nBEGIN -- the body\n ATOMIC\n SELECT 1;\n DELETE FROM demo WHERE id=7;\nEND;\nSELECT 42;\n",
                      "1-6 7-7", "a function named begin with a real body");
                // a body inside a body is counted, though the server refuses it
                three("CREATE PROCEDURE outer_p() LANGUAGE SQL\nBEGIN ATOMIC\n CREATE PROCEDURE inner_p() LANGUAGE SQL\n BEGIN ATOMIC\n SELECT 1;\n END;\n"
                      " DELETE FROM demo WHERE id=7;\nEND;\nSELECT 2;", "1-8 9-9", "a procedure inside a body");
                three("CREATE PROCEDURE outer_p() LANGUAGE SQL\nBEGIN ATOMIC\n CREATE FUNCTION inner_f() RETURNS int LANGUAGE SQL BEGIN ATOMIC SELECT 1; END;\n"
                      " DELETE FROM demo WHERE id=7;\nEND;\nSELECT 2;", "1-5 6-6", "a function inside a body");
                three("CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n SELECT 1 AS begin;\n SELECT CASE WHEN true THEN 1 ELSE 2 END;\n DELETE FROM demo WHERE id=7;\nEND;\nSELECT 2;",
                      "1-6 7-7", "AS begin and a CASE in a body");
            }
            // No statement of a routine's body or of a rule's actions stands
            // alone, wherever the typing has got to
            {
                const QString routine = "CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n\n SELECT 1;\n DELETE FROM demo WHERE id=7;\n";
                const QString rule = "CREATE RULE r AS ON INSERT TO demo DO ALSO (\n\n SELECT 1;\n DELETE FROM demo WHERE id=7;\n";
                const QString nested = "CREATE PROCEDURE outer_p() LANGUAGE SQL\nBEGIN ATOMIC\n CREATE PROCEDURE inner_p() LANGUAGE SQL\n BEGIN ATOMIC\n SELECT 1;\n END;\n\n"
                                       " DELETE FROM demo WHERE id=7;\nEND;\n\nSELECT 2;";
                const QStringList texts { nested, routine, routine + "END", routine + "END\n\n", routine + "END\n\nSELECT 3;", routine + "END\n\nSELECT count(1",
                                          routine + "END\n\nSELECT count(1);", routine + "END;\nSELECT count(1", routine + "\n\nSELECT count(1",
                                          rule, rule + ")", rule + ");\n\nSELECT count(1", rule + "\n\nSELECT count(1", rule + ")\n\nSELECT count(1" };
                for (const QString &text : texts)
                    for (qsizetype size = 1; size <= text.size(); ++size)
                    {
                        const QString typed = text.left(size);
                        for (const Statement &each : splitUnrun(typed, Postgres, 0, true))
                            if (each.sql.startsWith("DELETE", Qt::CaseInsensitive) || each.sql.startsWith("SELECT 1", Qt::CaseInsensitive))
                            {
                                check(false, "PostgreSQL, a statement of a body stands alone after [" + typed + "]: " + each.sql);
                                break;
                            }
                    }
            }
            check(shape(split("SELECT count(1\n\nSELECT 2;\n\nSELECT 3;\n", Postgres)) == "1-5", "as a script it runs on, as in psql: " + shape(split("SELECT count(1\n\nSELECT 2;\n\nSELECT 3;\n", Postgres)));
            // a line that may be a command behind a statement that is not the one it goes on
            at = splitUnrun("SELECT 1 FROM dual\n\nUPDATE demo\n\nSET a=1 WHERE id=7;\n", Oracle, 0, true);
            check(shape(at) == "1-1 3-5" && at.value(1).sql == "UPDATE demo\n\nSET a=1 WHERE id=7",
                  "SET behind a blank line in an UPDATE that follows a query without its end: " + shape(at));
            at = splitUnrun("SELECT 1 FROM dual\n\nSET termout on\n\nSELECT 2 FROM dual;\n", Oracle, 0, true);
            check(shape(at) == "1-1 3-3p 5-5", "a command between two queries, the first without its end: " + shape(at));
            at = splitUnrun("SELECT 1 FROM dual\n\n-- a note\nSET termout on\nSELECT 2 FROM dual;\n", Oracle, 0, true);
            check(shape(at) == "1-1 4-4p 5-5", "a comment above that command: " + shape(at));
            at = splitUnrun("select 1\n\ndelimiter //\ncreate procedure p() begin select 1; select 2; end//\ndelimiter ;\nselect 3;\n", MySql, 0, true);
            check(shape(at) == "1-1 4-4 6-6", "MySQL, DELIMITER behind a query without its end: " + shape(at));
            at = splitUnrun("SELECT 1\n\n\\echo hello\nSELECT 2;\n", Postgres, 0, true);
            check(shape(at) == "1-1 3-3p 4-4", "PostgreSQL, a command of psql behind a query without its end: " + shape(at));
        }
        // no time: every blank line is looked at and none is an end, each named
        Judging judging;
        judging.milliseconds = -1;
        at = splitUnrun("select 1 from dual\n\nselect 2 from dual\n", Oracle, 0, true, &judging);
        check(shape(at) == "1-3" && judging.late.size() == 1 && judging.late.value(0).line == 2 && judging.late.value(0).before == 18,
              "the time ran out: joined, and the line named: " + shape(at));
        // a block without its slash, and whether more than the block stands in the text
        Judging slash;
        at = splitUnrun("begin\n  null;\nend;\n", Oracle, 0, true, &slash);
        check(shape(at) == "1-3b" && !at.value(0).noSlash, "a block alone without a slash is one unit: " + shape(at));
        at = splitUnrun("begin\n  null;\nend;\n\nselect 1 from dual;\n", Oracle, 0, true, &slash);
        check(shape(at) == "1-5b" && at.value(0).noSlash, "a block without a slash and a query below it: more was taken with it: " + shape(at));
        at = splitUnrun("begin\n  null;\nend;\n/\nselect 1 from dual;\n", Oracle, 0, true, &slash);
        check(shape(at) == "1-3b 5-5" && !at.value(0).noSlash && !at.value(1).noSlash, "with its slash nothing is marked: " + shape(at));
        at = splitUnrun("create or replace procedure p as\nbegin\n  null;\nend;\n\ngrant execute on p to public;\n", Oracle, 0, false, &slash);
        check(shape(at) == "1-6b" && at.value(0).noSlash, "a procedure without a slash and a GRANT below it: " + shape(at));

        std::atomic<bool> canceled(true);
        Judging given;
        given.canceled = &canceled;
        at = splitUnrun("select 1 from dual\n\nselect 2 from dual\n", Oracle, 0, true, &given);
        check(at.isEmpty(), "given up before it began: nothing is answered: " + shape(at));
        // Given up on the way, the cutting of a long text returns at once:
        // with many blank lines to judge, with comments between, and with
        // semicolons, which need no judging
        struct Long { Dialect dialect; QString line; int characters; bool fast; };
        for (const Long &each : { Long { Postgres, "select 1\n\n", 1000000, false }, Long { Postgres, "select 1 /*" + QString(85, 'x') + "*/\n\n", 1000000, false },
                                  Long { MySql, "select 1\n\nselect 2;\n", 2000000, false }, Long { Postgres, "select 1;\n", 1000000, true } })
        {
            const QString big = each.line.repeated(each.characters / each.line.size());
            std::atomic<bool> stop(false), over(false);
            Judging under;
            under.canceled = &stop;
            QElapsedTimer timer;
            timer.start();
            qint64 raised = 0;
            bool underWay = false;
            std::thread signal([&]()
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(each.fast ? 2 : 300));
                underWay = !over;
                raised = timer.elapsed();
                stop = true;
            });
            const QList<Statement> answer = splitUnrun(big, each.dialect, 0, true, &under);
            const qint64 done = timer.elapsed();
            over = true;
            signal.join();
            const QString what = QString("a text of %1 characters, [%2] over and over").arg(big.size()).arg(each.line.simplified().left(20));
            // the short one may be over before it is given up: then it is whole
            if (!underWay)
                check(each.fast && answer.size() == big.count(';'), what + QString(": it was over after %1 ms, before it was given up").arg(done));
            else
                check(done < raised + 100 && answer.isEmpty(),
                      what + QString(": given up after %1 ms, it returned after %2 ms with %3 statements").arg(raised).arg(done).arg(answer.size()));
        }
        // and a long routine with blank lines is read once, not again at each of them
        for (const Dialect dialect : { MySql, Oracle, Postgres })
        {
            QString routine = dialect == Postgres ? "create procedure p() language sql\nbegin atomic\n" : dialect == MySql ? "create procedure p()\nbegin\n"
                              : "create procedure p as\nbegin\n";
            routine += QString("  update demo set a = 1 where id = 7;\n\n").repeated(25000) + (dialect == Oracle ? "end;\n/\n" : "end;\n");
            QElapsedTimer timer;
            timer.start();
            at = splitUnrun(routine, dialect, 0, true);
            check(at.size() == 1 && timer.elapsed() < 5000,
                  QString("a routine of 25,000 statements and blank lines, dialect %1: %2 statement(s) after %3 ms").arg(int(dialect)).arg(at.size()).arg(timer.elapsed()));
        }
        at = splitUnrun("exec p(1)\r\n", Oracle, 0, true);
        check(at.size() == 1 && at.value(0).rewritten, "EXEC is marked as rewritten");
        at = splitUnrun("SELECT 10;\n\nSELECT 'C:\\' AS path;\n\nSELECT 20;\n", MySql, ModesUnknown, true);
        check(at.size() == 2 && at.value(1).undecided && at.value(1).firstLine == 3,
              "the mode unknown: undecided from the text that depends on it, blank lines or not: " + shape(at));
    }
    // a user variable of the name is no change of the mode
        cut = split("SET @sql_mode='NO_BACKSLASH_ESCAPES';\nselect 'C:\\'; select 2;\nselect 3;\n", MySql);
        check(shape(cut) == "1-1 2-3", "SET @sql_mode leaves the reading as it was: " + shape(cut));
    }

    // Found by the generator (f9generatortest)
    {
        // MySQL: a routine without DELIMITER ends at the semicolon behind the
        // END of its body, a blank line below or not: what follows is no
        // part of it (the driver would run it with the routine's text)
        QList<Statement> got = split("CREATE PROCEDURE p()\nBEGIN\n  SELECT 1;\nEND;\nDELETE FROM t WHERE id = 7;\n", MySql);
        check(shape(got) == "1-4 5-5", "a MySQL routine, then a DELETE on the next line: " + shape(got));
        for (const bool blankEnds : { false, true })
        {
            got = splitUnrun("CREATE PROCEDURE p()\nBEGIN\n  IF 1 THEN SELECT 2; END IF;\nEND;\nDELETE FROM t WHERE id = 7;\n", MySql, 0, blankEnds);
            check(shape(got) == "1-4 5-5", QString("the same at the cursor (blank lines end: %1): ").arg(blankEnds) + shape(got));
        }
        got = split("BEGIN NOT ATOMIC\nEND;\nSELECT 1;\n", MySql);
        check(shape(got) == "1-2 3-3", "an empty BEGIN NOT ATOMIC body: " + shape(got));
        // where blank lines may end, a block behind one ends the text above
        // it, though the grammar does not know BEGIN NOT ATOMIC
        got = splitUnrun("DELETE FROM t WHERE a = b\n\nBEGIN NOT ATOMIC\n  SELECT 1;\nEND;\n", MySql, 0, true);
        check(shape(got) == "1-1 3-5" && !got.value(0).unitBelow, "a DELETE, a blank line, BEGIN NOT ATOMIC, blank lines ending: " + shape(got));
        // and the text above it is not joined with it again afterwards
        got = splitUnrun("DELETE FROM `loop` WHERE\n`if` =\n`case`\n\nBEGIN NOT ATOMIC\n  SELECT 1;\nEND;\n", MySql, 0, true);
        check(shape(got) == "1-3 5-7", "a DELETE of three lines, a blank line, BEGIN NOT ATOMIC, blank lines ending: " + shape(got));
        // Oracle, blank lines ending: SET on the line behind a blank one
        // goes on with an UPDATE that is no whole statement above it
        got = splitUnrun("UPDATE t\n\nSET a\n= 1 WHERE id = 2;\n", Oracle, 0, true);
        check(shape(got) == "1-4", "UPDATE t, a blank line, SET a: one statement: " + shape(got));
        got = splitUnrun("SELECT 1 FROM dual\n\nSET SERVEROUTPUT ON\nSELECT 2 FROM dual;\n", Oracle, 0, true);
        check(shape(got) == "1-1 3-3p 4-4", "a whole statement, a blank line, SET SERVEROUTPUT ON: still a command: " + shape(got));
    }

    // MySQL routines whose body is one compound statement other than BEGIN:
    // IF, LOOP, WHILE, REPEAT, CASE end at their own END; nothing inside
    // stands alone, and the statement below stays its own
    {
        const QString below = "SELECT 42;\n";
        const QList<QPair<QString, QString>> bodies = {
            { "IF 1=0 THEN\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND IF;\n", "1-5 6-6" },
            { "WHILE 0 DO\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND WHILE;\n", "1-5 6-6" },
            { "REPEAT\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nUNTIL 1 END REPEAT;\n", "1-5 6-6" },
            { "lbl: LOOP\n  DELETE FROM demo WHERE id=7;\n  LEAVE lbl;\nEND LOOP lbl;\n", "1-5 6-6" },
            { "CASE 1\n  WHEN 0 THEN DELETE FROM demo WHERE id=7;\n  ELSE SELECT 1;\nEND CASE;\n", "1-5 6-6" },
            { "IF 1=0 THEN\n  BEGIN\n    DELETE FROM demo WHERE id=7;\n  END;\nEND IF;\n", "1-6 7-7" },
            { "IF (1=0) THEN\n  DELETE FROM demo WHERE id=7;\nEND IF;\n", "1-4 5-5" },
            // a row comparison: a comma in the bracket behind IF, still no function
            { "IF (1, 2) IN ((3, 4), (5, 6)) THEN\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND IF;\n", "1-5 6-6" },
            { "IF (1, 2) = (3, 4) THEN\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND IF;\n", "1-5 6-6" },
            { "WHILE IF(1, 0, 1) = 1 DO\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND WHILE;\n", "1-5 6-6" },
            { "IF CASE WHEN 1 THEN IF(1, 2, 3) END = 2 THEN\n  SELECT 1;\n  DELETE FROM demo WHERE id=7;\nEND IF;\n", "1-5 6-6" },
            { "BEGIN\n  SET @x = CASE WHEN 1 THEN IF(1, 2, 3) ELSE REPEAT('a', 2) END;\n  DELETE FROM demo WHERE id=7;\nEND;\n", "1-5 6-6" },
            // one statement, and functions spelled as compound statements
            { "SELECT IF(1, 2, 3), REPEAT('a', 2);\n", "1-2 3-3" },
            { "SET @x = CASE WHEN 1 THEN 2 END;\n", "1-2 3-3" },
            { "DROP TABLE IF EXISTS demo;\n", "1-2 3-3" },
        };
        for (const auto &body : bodies)
        {
            const QString script = "CREATE PROCEDURE p()\n" + body.first + below;
            QList<Statement> got = split(script, MySql);
            check(shape(got) == body.second && !got.value(0).bodyUnknown, "a MySQL routine whose body is " + body.first.section('\n', 0, 0) + ": " + shape(got));
            for (const bool blankEnds : { false, true })
            {
                got = splitUnrun(script, MySql, 0, blankEnds);
                check(shape(got) == body.second && !got.value(0).bodyUnknown,
                      QString("the same at the cursor (blank lines end: %1): ").arg(blankEnds) + shape(got));
            }
        }
        // text behind the END of a body, with no ; between: under written
        // ends one statement (the server refuses it), not refused here
        QList<Statement> got = splitUnrun("CREATE PROCEDURE p()\nBEGIN\n  SELECT 1;\nEND\n\nSELECT 63;\n", MySql, 0, false);
        check(shape(got) == "1-6" && !got.value(0).bodyUnknown, "a body's END, a blank line, a SELECT, written ends: " + shape(got));
        // a plain body with a CASE expression ends at its semicolon
        got = split("CREATE PROCEDURE p()\nSELECT CASE WHEN 1 THEN 2 END AS c FROM t;\nSELECT 42;\n", MySql);
        check(shape(got) == "1-2 3-3" && !got.value(0).bodyUnknown, "a plain body with a CASE expression: " + shape(got));
        // a function whose body is RETURN IF(...)
        got = split("CREATE FUNCTION f() RETURNS INT DETERMINISTIC RETURN IF(1, 2, 3);\nSELECT 42;\n", MySql);
        check(shape(got) == "1-1 2-2" && !got.value(0).bodyUnknown, "a function RETURN IF(1, 2, 3): " + shape(got));
        // CREATE PROCEDURE IF NOT EXISTS, a parameter called begin
        got = split("CREATE PROCEDURE IF NOT EXISTS p(begin INT)\nBEGIN\n  SELECT begin;\nEND;\nSELECT 42;\n", MySql);
        check(shape(got) == "1-4 5-5" && !got.value(0).bodyUnknown, "IF NOT EXISTS and a parameter called begin: " + shape(got));
        // an END that closes something else than is open: where the routine
        // ends is not known, so it is refused, and nothing in it stands alone
        got = split("CREATE PROCEDURE p()\nIF 1 THEN\n  DELETE FROM demo WHERE id=7;\nEND WHILE;\nSELECT 42;\n", MySql);
        check(got.size() == 1 && got.value(0).bodyUnknown, "an END WHILE closing an IF: refused: " + shape(got));
        // a routine not ended at the end of the text
        got = split("CREATE PROCEDURE p()\nBEGIN\n  SELECT 1;\n", MySql);
        check(got.size() == 1 && got.value(0).bodyUnknown, "a routine with no END: refused: " + shape(got));
        // between DELIMITER lines the delimiter ends it, the body is not read
        got = split("DELIMITER //\nCREATE PROCEDURE p()\nIF 1 THEN SELECT 1; END WHILE;\n//\nDELIMITER ;\n", MySql);
        check(got.size() == 1 && !got.value(0).bodyUnknown, "between DELIMITER lines, the body is not read: " + shape(got));
    }

    // MySQL, sql_mode set by an expression several times: every rest is read
    // every way once, so the work grows with the number of changes, not with
    // the number of ways they combine; past the bound nothing is known
    {
        const QString change = "SET SESSION sql_mode = CONCAT('NO_BACKSLASH_', 'ESCAPES');\nSELECT 'C:\\' AS path;\n";
        const auto readings = [&](int changes, int rows, bool &checked)
        {
            const QList<Statement> cut = split(change.repeated(changes) + QString("SELECT 1;\n").repeated(rows), MySql);
            const qint64 before = readingsDone();
            checked = true;
            for (const Statement &each : cut)
                if (each.undecided)
                {
                    checked = unendedInAnyReading(each).checked;
                    break;
                }
            return readingsDone() - before;
        };
        bool checked3 = false, checked7 = false, checked12 = true, checkedLong = true;
        const qint64 three = readings(3, 50, checked3), seven = readings(7, 50, checked7);
        readings(12, 50, checked12);
        readings(1, 50000, checkedLong);
        check(three <= 12 && seven <= 28 && checked3 && checked7, QString("readings for 3 and 7 changes: %1, %2").arg(three).arg(seven));
        check(!checked12, "12 changes of the mode: not all read, said so");
        check(!checkedLong, "one change above 500 KB: more than the bound to read again, said so");
    }

    // MySQL: a DELIMITER line below a statement with no end written is the
    // client's; the statement is ended by nothing written and refused, and
    // the routine below is cut by the new delimiter
    for (const QString &mark : { QString("//"), QString("$$"), QString(";;") })
        for (const QString &gap : { QString("\n\n"), QString("\n") })
        {
            const QString script = "SELECT 0" + gap + "DELIMITER " + mark + "\nCREATE PROCEDURE p()\nBEGIN\n IF 0 THEN SELECT 1;\n DELETE FROM demo WHERE id=7;\n END IF;\nEND"
                                   + mark + "\nDELIMITER ;\nSELECT 42;\n";
            const int delimiterLine = gap == "\n" ? 2 : 3;
            const QString wanted = QString("1-1 %1-%2 %3-%3").arg(delimiterLine + 1).arg(delimiterLine + 6).arg(delimiterLine + 8);
            for (const int how : { 0, 1, 2 })
            {
                const QList<Statement> got = how == 0 ? split(script, MySql) : splitUnrun(script, MySql, 0, how == 2);
                // where blank lines may end and one does, the SELECT is its own
                const bool refused = !(how == 2 && gap == "\n\n");
                check(shape(got) == wanted && got.value(0).delimiterBelow == refused && got.value(0).unitBelow == (refused ? delimiterLine : 0),
                      QString("SELECT 0 with no ;, DELIMITER %1 (%2 line ends, cut %3): %4, refused %5")
                          .arg(mark).arg(gap.size()).arg(how).arg(shape(got)).arg(got.value(0).delimiterBelow));
            }
        }

    // MySQL: an executable comment with no end, a DELIMITER line below it:
    // code to the server, so a statement ended by nothing written
    {
        const QList<Statement> got = split("/*!40101 SET @x = 1 */\n\nDELIMITER //\nCREATE PROCEDURE p()\nBEGIN\n SELECT 1;\nEND//\nDELIMITER ;\n", MySql);
        check(shape(got) == "1-1 4-7" && got.value(0).delimiterBelow && got.value(0).unitBelow == 3,
              "an executable comment with no end above DELIMITER: kept, refused: " + shape(got));
    }

    // Blank lines each followed by a comment: whether a block begins behind
    // them is read once for the whole run, not again from each of them
    // (the work grew with the square of their number)
    {
        const auto chain = [](int gaps, const QString &behind)
        { return "SELECT 1" + QString("\n\n/* note */").repeated(gaps) + "\n" + behind; };
        for (const Dialect dialect : { Oracle, MySql, Postgres })
            for (const bool blankEnds : { false, true })
            {
                qint64 read[2] = { 0, 0 };
                qint64 took = 0;
                for (int i = 0; i < 2; ++i)
                {
                    const qint64 before = lookaheadRead();
                    QElapsedTimer timer;
                    timer.start();
                    const QList<Statement> one = blankEnds ? splitUnrun(chain(i ? 1600 : 400, "FROM demo;\n"), dialect, 0, true)
                                                           : split(chain(i ? 1600 : 400, "FROM demo;\n"), dialect);
                    took = timer.elapsed();
                    read[i] = lookaheadRead() - before;
                    check(one.size() == 1 && one.value(0).firstLine == 1 && !one.value(0).unitBelow,
                          QString("SELECT 1, %1 blank lines with comments, FROM: one statement (dialect %2, blank ends %3): %4")
                          .arg(i ? 1600 : 400).arg(int(dialect)).arg(blankEnds).arg(shape(one)));
                }
                check(read[1] <= read[0] * 5 && took < 2000,
                      QString("read ahead for 400 and 1,600 blank lines with comments (dialect %1, blank ends %2): %3 and %4 tokens, %5 ms")
                      .arg(int(dialect)).arg(blankEnds).arg(read[0]).arg(read[1]).arg(took));
            }
        // a real block behind the run is still seen, from the far end
        const QString block = chain(1600, "BEGIN\n  NULL;\nEND;\n/\n");
        const QList<Statement> marked = split(block, Oracle);
        check(marked.size() == 2 && marked.value(0).unitBelow == 3 && shape(marked) == "1-1 3-3204b",
              "a block behind 1,600 blank lines with comments marks the text above: " + shape(marked)
              + QString(" unitBelow %1").arg(marked.value(0).unitBelow));
    }

    // MySQL: a mode set by an expression leaves the rest undecided. Each way
    // it may be read is checked before anything runs: read without
    // backslash escapes, the DELETE has no written end above a routine.
    {
        const QString script =
            "SET SESSION sql_mode = CONCAT('NO_BACKSLASH_', 'ESCAPES');\n" // 1
            "SELECT 'C:\\' AS path;\n"                                       // 2
            "DELETE FROM demo WHERE id=7\n"                                  // 3
            "\n"                                                             // 4
            "CREATE PROCEDURE p()\n"                                         // 5
            "BEGIN\n"                                                        // 6
            " SELECT 1;\n"                                                   // 7
            "END;\n";                                                        // 8
        const QList<Statement> first = split(script, MySql);
        check(first.size() == 2 && first.value(1).undecided && first.value(1).firstLine == 2, "the rest after SET sql_mode = CONCAT(..): " + shape(first));
        const QList<Statement> rest = splitRest(first.value(1), MySql, NoBackslashEscapes);
        check(shape(rest) == "2-2 3-3 5-8" && rest.value(1).unitBelow == 5,
              "read without backslash escapes, the DELETE alone, the routine below it at line 5: " + shape(rest)
              + QString(" unitBelow %1").arg(rest.value(1).unitBelow));
        const Unended found = unendedInAnyReading(first.value(1));
        check(found.line == 3 && found.unit == 5 && found.checked,
              QString("found before running: line %1, routine at %2").arg(found.line).arg(found.unit));
        // written ends everywhere: nothing to find in any reading
        QString ended = script;
        ended.replace("WHERE id=7\n", "WHERE id=7;\n");
        const Unended none = unendedInAnyReading(split(ended, MySql).value(1));
        check(!none.unit && none.checked, QString("with its ; the DELETE is found in no reading: line %1").arg(none.line));
        // two changes of the mode, the second inside the rest the first
        // leaves undecided: each reading of that rest is read every way again
        const QString twice =
            "SET SESSION sql_mode = CONCAT('ANSI_', 'QUOTES');\n"           // 1
            "SELECT 'C:\\' AS path;\n"                                       // 2
            "SET SESSION sql_mode = CONCAT('NO_BACKSLASH_', 'ESCAPES');\n" // 3
            "SELECT 'D:\\' AS path;\n"                                       // 4
            "DELETE FROM demo WHERE id=7\n"                                  // 5
            "\n"                                                             // 6
            "CREATE PROCEDURE p()\n"                                         // 7
            "BEGIN\n"                                                        // 8
            " SELECT 1;\n"                                                   // 9
            "END;\n";                                                        // 10
        const QList<Statement> outer = split(twice, MySql);
        const Statement undecided = outer.value(outer.size() - 1);
        bool nested = false;
        for (const Statement &each : splitRest(undecided, MySql, NoBackslashEscapes))
            nested = nested || each.undecided;
        const Unended deep = unendedInAnyReading(undecided);
        check(undecided.undecided && undecided.firstLine == 2 && nested && deep.unit == 7 && deep.line >= 2 && deep.line <= 5,
              QString("behind two changes of the mode (%1, the second undecided again: %2): line %3, routine at %4")
              .arg(shape(outer)).arg(nested).arg(deep.line).arg(deep.unit));
    }

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "script split: ok\n";
    return failures ? 1 : 0;
}
