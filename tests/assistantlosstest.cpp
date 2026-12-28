// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// What a statement could lose for good, read from its text: what TOra asks
// about on Development and Test connections, and what it does not.
#include "assistant/toassistantloss.h"
#include "parsing/toscriptsplit.h"

#include <QtCore/QCoreApplication>

#include <iostream>

using namespace toAssistantLoss;

namespace
{
int failures = 0, checks = 0;

void check(bool ok, const QString &what, const QString &got = QString())
{
    ++checks;
    if (!ok)
    {
        std::cout << "FAILED: " << what.toStdString() << (got.isEmpty() ? "" : "\n   got: " + got.toStdString()) << "\n";
        ++failures;
    }
}

const auto Oracle = toAssistantContext::Oracle, MySql = toAssistantContext::MySql, Postgres = toAssistantContext::Postgres;

Session of(toAssistantContext::Dialect dialect, bool autoCommit = false, bool mariaDb = false)
{
    Session session;
    session.dialect = dialect;
    session.autoCommit = autoCommit;
    session.mariaDb = mariaDb;
    return session;
}

// What the database would say: tables by name, "MyISAM" and its like have no
// transactions; what is there already
struct Database
{
    QHash<QString, QString> engines;
    QStringList there;
};

QList<Loss> judge(const QStringList &statements, const Session &session, const Database &database = Database())
{
    const Reading reading = read(statements, session);
    Answers answers;
    for (const Wanted &one : wanted(reading))
    {
        QList<QStringList> rows;
        const QString name = one.schema.isEmpty() ? one.name : one.schema + "." + one.name;
        if (one.what == Wanted::Engine)
        {
            if (database.engines.contains(name))
                rows << QStringList { database.engines.value(name), database.engines.value(name) == "InnoDB" ? "YES" : "NO", one.schema, one.name };
        }
        else if (!one.query(session.dialect).isEmpty())
            rows << QStringList { database.there.contains(one.type + " " + name) ? "1" : "0" };
        answers.insert(one.key(), Answer::of(one, rows));
    }
    return losses(reading, answers);
}

QString said(const QList<Loss> &losses)
{
    QStringList all;
    for (const Loss &loss : losses)
        all << QString::number(loss.statement) + "/" + QString::number(loss.rank) + " " + loss.sentence + " [" + loss.line + "]";
    return all.join("\n        ");
}

void asks(const QString &sql, const Session &session, const QString &sentence, int rank = -1, const Database &database = Database())
{
    const QList<Loss> all = judge({ sql }, session, database);
    bool found = false;
    for (const Loss &loss : all)
        found = found || (loss.sentence.contains(sentence) && (rank < 0 || loss.rank == rank));
    check(found, "asked about: " + sql + "\n   wanted: " + sentence, all.isEmpty() ? QString("nothing") : said(all));
}

void silent(const QString &sql, const Session &session, const Database &database = Database())
{
    const QList<Loss> all = judge({ sql }, session, database);
    check(all.isEmpty(), "not asked about: " + sql, said(all));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const Session ora = of(Oracle), my = of(MySql), maria = of(MySql, false, true), pg = of(Postgres);
    const Session oraAuto = of(Oracle, true), myAuto = of(MySql, true), pgAuto = of(Postgres, true);
    const QString oraNow = "Oracle commits it at once: it cannot be rolled back.", myNow = "MySQL commits it at once: it cannot be rolled back.";
    const QString autoNow = "Your setting \"auto commit\" is on: it is committed at once and cannot be rolled back.";

    // ---- the wording, whole
    {
        const QList<Loss> one = judge({ "DROP TABLE EMPLOYEES_OLD" }, ora);
        check(one.size() == 1 && one.first().sentence == "This removes the table EMPLOYEES_OLD and its rows. " + oraNow && one.first().line == "DROP TABLE EMPLOYEES_OLD"
              && one.first().rank == 0, "a DROP, word by word", said(one));
    }
    {
        const QList<Loss> one = judge({ "begin\n  null;\n  null;\n  execute immediate v_sql;\nend;" }, ora);
        check(one.size() == 1 && one.first().sentence == "This block builds a statement while it runs (EXECUTE IMMEDIATE, line 4), and TOra cannot read it beforehand. "
              "It may remove or change data for good." && one.first().line == "a block with dynamic SQL that TOra cannot read" && one.first().rank == 1,
              "dynamic SQL that cannot be read, word by word", said(one));
    }
    asks("begin execute immediate 'drop table STAGE_ROWS'; end;", ora, "This block contains drop table STAGE_ROWS. " + oraNow, 0);

    // ---- DROP, TRUNCATE, PURGE
    asks("TRUNCATE TABLE EMPLOYEES_OLD", ora, "This removes all rows of EMPLOYEES_OLD. " + oraNow, 0);
    asks("truncate table hr.\"Old Rows\"", ora, "all rows of hr.Old Rows");
    asks("drop table if exists a, `b c`.d", my, "This removes the tables a, b c.d and their rows. " + myNow, 0);
    asks("/* tidy */ drop view v", my, "This removes the view v. ");
    asks("drop package body p", ora, "This removes the package body p.");
    asks("drop table log cascade constraints", ora, "the table log and its rows");
    asks("drop user scott cascade", ora, "the user scott and everything in it");
    asks("drop user scott", ora, "This removes the user scott.");
    asks("drop database shop", my, "the database shop and everything in it");
    asks("drop materialized view log on emp", ora, "This removes the materialized view log on emp.");
    asks("drop temporary table t", my, "It takes effect at once and cannot be rolled back.");
    asks("purge table t", ora, "This removes the table t from the recycle bin. " + oraNow, 0);
    asks("purge recyclebin", ora, "This empties the recycle bin.");
    asks("/*!50000 drop table t */", my, "This removes the table t and its rows.");
    asks("(drop table t)", my, "the table t");
    silent("drop prepare s", my);

    // ---- ALTER
    asks("ALTER TABLE EMPLOYEES DROP COLUMN COMMISSION_PCT", ora, "This removes the column COMMISSION_PCT from EMPLOYEES, with everything in it. " + oraNow, 0);
    asks("alter table t drop (a, b)", ora, "the columns a, b from t");
    asks("alter table t set unused (a)", ora, "the column a from t");
    asks("alter table t set unused column a", ora, "the column a from t");
    asks("alter table t drop unused columns", ora, "the unused columns of t");
    asks("alter table t add x int, drop y", my, "the column y from t", 0);
    asks("alter table sales drop partition P2019 update indexes", ora, "This removes the partition P2019 of sales, with its rows.", 0);
    asks("alter table sales drop partition p1, p2", my, "the partition p1, p2 of sales");
    asks("alter table sales drop partition for (date '2019-01-01')", ora, "This removes a partition of sales");
    asks("alter table sales truncate partition p1 drop storage", ora, "all rows of the partition p1 of sales");
    asks("alter table sales truncate partition all", my, "all rows of sales");
    asks("alter table t discard tablespace", my, "This removes the rows of t.");
    asks("alter table t engine = blackhole", my, "to the engine BLACKHOLE");
    asks("alter ignore table t add unique (a)", maria, "ALTER IGNORE removes rows of t");
    asks("ALTER TABLE EMPLOYEES MODIFY (NAME VARCHAR2(5), HIRE_DATE DATE)", ora,
         "This changes the type of HIRE_DATE in EMPLOYEES. Values that do not fit may be shortened or rounded. " + oraNow, 2);
    asks("alter table t modify t timestamp(0)", ora, "the type of t in t");
    asks("alter table t modify column a int", my, "the type of a in t");
    asks("alter table t change a b varchar(5)", my, "the type of a in t");
    asks("alter table t convert to character set latin1", my, "the character set of t");
    asks("alter type addr drop attribute zip", ora, "the attribute zip from the type addr");
    for (const char *kept : { "alter table t add (c date)", "alter table t modify (name varchar2(5))", "alter table t modify (n number(3) not null)",
                              "alter table t drop constraint c", "alter table t drop primary key", "alter table t drop unique (a)", "alter table t rename column a to b",
                              "alter table t move", "alter table t modify partition p shrink space", "alter session set nls_date_format = 'DD'", "alter user u account lock",
                              "alter table t split partition p at (5) into (partition a, partition b)", "alter index i rebuild", "alter package p compile" })
        silent(kept, ora);
    for (const char *kept : { "alter table t add c int", "alter table t drop index i", "alter table t drop foreign key f", "alter table t drop primary key",
                              "alter table t rename to u", "alter table t alter column a set default 1", "alter table t alter a drop default", "alter table t engine = InnoDB",
                              "alter table t order by a", "alter user u account lock" })
        silent(kept, my);
    {
        const QList<Loss> one = judge({ "alter table t add " + QString("a_long_name_").repeated(20) + " int, drop column b" }, my);
        check(one.size() == 1 && one.first().line == "alter table t drop column b", "a long ALTER is listed by the clause that removes", said(one));
    }

    // ---- rows
    for (const char *waits : { "update emp set sal = 1", "delete from emp", "merge into emp e using x on (e.id = x.id) when matched then update set a = 1", "insert into emp values (1)",
                               "begin update emp set sal = 1; delete from dept; end;", "begin execute immediate 'delete from emp'; end;" })
        silent(waits, ora);
    asks("UPDATE EMPLOYEES SET A = 1", oraAuto, "This changes rows of EMPLOYEES. " + autoNow, 2);
    asks("delete from hr.employees where 1 = 1", oraAuto, "This deletes rows of hr.employees. " + autoNow);
    asks("merge into emp e using x on (e.id = x.id) when matched then update set a = 1", oraAuto, "This changes rows of emp.");
    silent("insert into emp values (1)", oraAuto);
    silent("begin update emp set sal = 1; end;", oraAuto); // TOra's auto commit does not follow a block
    asks("with x as (delete from emp returning *) select * from x", pgAuto, "This deletes rows of emp.");
    asks("insert into emp values (1) on conflict (id) do update set a = 2", pgAuto, "This changes rows of emp.");
    silent("insert into emp values (1) on conflict (id) do nothing", pgAuto);
    silent("insert into emp values (1)", pgAuto);
    asks("insert into emp values (1) on duplicate key update a = 2", myAuto, "This changes rows of emp.");
    asks("replace into emp values (1)", myAuto, "This changes rows of emp.");
    asks("load data infile 'x' replace into table emp", myAuto, "This changes rows of emp.");
    silent("load data infile 'x' into table emp", myAuto);

    // ---- tables without transactions
    Database shop;
    shop.engines = { { "items", "MyISAM" }, { "orders", "InnoDB" }, { "other.items", "InnoDB" }, { "v", "" } };
    asks("update items set a = 1", my, "items is a MyISAM table, which does not support transactions: this takes effect at once and cannot be rolled back.", 2, shop);
    asks("UPDATE orders o JOIN items i ON o.id = i.id SET o.a = 1", my, "items is a MyISAM table", 2, shop);
    asks("delete i from orders o join items i on o.id = i.id", my, "items is a MyISAM table", 2, shop);
    silent("delete o from orders o join items i on o.id = i.id", my, shop);
    asks("delete from i using orders o join items i on o.id = i.id", my, "items is a MyISAM table", 2, shop);
    asks("update v set a = 1", my, "TOra could not find out whether v supports transactions. If it does not, this cannot be rolled back.", 2, shop);
    asks("update nowhere set a = 1", my, "TOra could not find out whether nowhere supports transactions.", 2, shop);
    asks("insert into items values (1) on duplicate key update a = 2", my, "items is a MyISAM table", 2, shop);
    asks("set statement max_statement_time = 1 for delete from items", maria, "items is a MyISAM table", 2, shop);
    asks("analyze format=json delete from items", maria, "items is a MyISAM table", 2, shop);
    silent("explain delete from items", my, shop);
    silent("update orders set a = (select max(b) from items)", my, shop);
    silent("delete from orders where id in (select id from items)", my, shop);
    silent("update other.items set a = 1", my, shop);
    silent("insert into items values (1)", my, shop);
    {
        const QList<Loss> after = judge({ "use other", "update items set a = 1" }, my, shop);
        check(after.isEmpty(), "USE in the script says whose table it is", said(after));
    }

    // ---- blocks and dynamic SQL
    asks("begin execute immediate q'[truncate table t]'; end;", ora, "This block contains truncate table t.", 0);
    asks("begin execute immediate 'dr' || 'op table t'; end;", ora, "This block contains drop table t.", 0);
    asks("begin execute immediate 'DROP TABLE ' || v; end;", ora, "It begins with DROP TABLE.", 0);
    asks("begin execute immediate 'begin execute immediate ''drop table t''; end;'; end;", ora, "This block contains drop table t.", 0);
    asks("begin dbms_utility.exec_ddl_statement('drop table t'); end;", ora, "This block contains drop table t.", 0);
    asks("begin dbms_sql.parse(c, v_sql, dbms_sql.native); end;", ora, "TOra cannot read it beforehand", 1);
    asks("call dbms_utility.exec_ddl_statement('drop table t')", ora, "This removes the table t", 0);
    asks("begin update emp set a = 1; execute immediate 'create table t (a int)'; end;", ora,
         "This block contains UPDATE emp. create table t in the same block commits it: it cannot be rolled back.", 2);
    asks("begin forall i in 1 .. 3 update emp set a = 1; execute immediate 'grant select on t to ' || u; end;", ora, "This block contains UPDATE emp.", 2);
    for (const char *kept : { "begin pkg.purge_all(1); end;", "call refresh_totals()", "begin null; end;", "begin execute immediate 'select count(*) from ' || t into n; end;",
                              "begin execute immediate 'create table t (a int)'; end;", "begin execute immediate 'create index i on ' || t; end;",
                              "begin execute immediate 'alter session set nls_date_format = ' || f; end;", "begin execute immediate 'insert into ' || t || ' values (1)'; end;",
                              "begin execute immediate 'update ' || t || ' set a = 1'; end;", "begin dbms_output.put_line('drop table t'); end;",
                              "declare x varchar2(20) := 'drop table t'; begin null; end;", "begin open c for v_sql; end;", "begin x := replace(a, b); end;" })
        silent(kept, ora);
    asks("begin execute immediate 'create ' || v; end;", ora, "TOra cannot read it beforehand", 1); // may be OR REPLACE
    asks("begin not atomic drop table t; end", maria, "This block contains drop table t. MariaDB commits it at once", 0);
    asks("begin not atomic if 1 then truncate t; end if; end", maria, "This block contains truncate t.", 0);
    asks("begin not atomic declare exit handler for sqlexception delete from items; select 1; end", maria, "This block contains DELETE FROM items. items is a MyISAM table", 2, shop);
    asks("begin not atomic select case when a then 1 else 2 end; insert into items values (case when 1 then 2 else 3 end) on duplicate key update a = 1; end", maria,
         "items is a MyISAM table", 2, shop);
    silent("begin not atomic select truncate(1.5, 1), if(1, replace('a', 'b', 'c'), 2); update orders set a = 1; end", maria, shop);
    asks("execute immediate 'drop table t'", maria, "This removes the table t and its rows.", 0);
    asks("execute immediate concat('drop table ', @t)", maria, "It begins with DROP TABLE.", 0);
    asks("execute s", my, "This runs a statement that TOra cannot read beforehand.", 1);
    {
        const QList<Loss> known = judge({ "prepare s from 'drop table t'", "execute s", "deallocate prepare s" }, my);
        check(known.size() == 1 && known.first().statement == 2 && known.first().sentence.contains("the table t"), "a prepared statement is read where it was written out", said(known));
        const QList<Loss> harmless = judge({ "prepare s from 'select 1'", "execute s" }, my);
        check(harmless.isEmpty(), "and one that only reads is not asked about", said(harmless));
        const QList<Loss> hidden = judge({ "prepare s from @text", "execute s" }, my);
        check(hidden.size() == 1 && hidden.first().statement == 2 && hidden.first().rank == 1, "one from a variable cannot be read", said(hidden));
    }

    // ---- the same in other spellings, and what reaches where no rollback does
    asks("begin \"DBMS_UTILITY\".\"EXEC_DDL_STATEMENT\"('drop table t purge'); end;", ora, "This block contains drop table t purge.", 0);
    asks("begin sys.dbms_utility.exec_ddl_statement(parse_string => 'drop table t'); end;", ora, "This block contains drop table t.", 0);
    asks("begin dbms_sql.parse(language_flag => 1, statement => 'truncate table t', c => n); end;", ora, "This block contains truncate table t.", 0);
    silent("begin \"dbms_utility\".exec_ddl_statement('drop table t'); end;", ora);   // in small letters and quotes it is another name
    // a job runs its text later, in a session of its own, and commits there
    asks("begin dbms_scheduler.create_job(job_name => 'J', job_type => 'PLSQL_BLOCK', job_action => 'begin execute immediate ''drop table t purge''; end;', "
         "enabled => true); end;", ora, "This block contains drop table t purge.", 0);
    asks("begin dbms_scheduler.create_job('J', 'PLSQL_BLOCK', 'begin delete from emp; end;'); end;", ora,
         "This block contains DELETE FROM emp. A job runs it, later and in a session of its own, which commits it: it cannot be rolled back.", 2);
    asks("begin dbms_scheduler.create_job('J', 'NIGHTLY', 'plsql_block', 'begin delete from emp; end;'); end;", ora, "A job runs it", 2);
    asks("begin dbms_scheduler.create_program(program_name => 'P', program_action => 'begin delete from emp; end;', program_type => 'PLSQL_BLOCK'); end;", ora,
         "A job runs it", 2);
    asks("begin dbms_scheduler.create_job('J', 'EXECUTABLE', '/bin/rm'); end;", ora, "This makes a job that runs a program or a script on the database server.", 1);
    asks("begin dbms_scheduler.create_job(job_name => 'J', job_type => 'PLSQL_BLOCK', job_action => v_text); end;", ora, "TOra cannot read it beforehand", 1);
    asks("begin dbms_scheduler.create_job(job_name => 'J', job_type => v_type, job_action => 'x'); end;", ora, "TOra cannot read it beforehand", 1);
    asks("declare n number; begin dbms_job.submit(n, 'delete from emp;'); end;", ora, "A job runs it", 2);
    asks("begin update emp set a = 1; dbms_scheduler.create_job('J', 'STORED_PROCEDURE', 'pkg.nightly'); end;", ora,
         "DBMS_SCHEDULER.CREATE_JOB in the same block commits it", 2);
    for (const char *kept : { "begin dbms_scheduler.create_job('J', 'STORED_PROCEDURE', 'pkg.nightly'); end;",
                              "begin dbms_scheduler.create_job(job_name => 'J', program_name => 'P', enabled => true); end;",
                              "begin dbms_scheduler.create_job('J', 'PROG', systimestamp); end;",
                              "begin dbms_scheduler.create_job('J', 'PLSQL_BLOCK', 'begin pkg.nightly; end;'); end;",
                              "begin dbms_scheduler.create_job('J', 'PLSQL_BLOCK', 'pkg.nightly;'); end;",
                              "declare n number; begin dbms_job.submit(n, 'pkg.nightly;'); end;", "begin dbms_scheduler.run_job('J'); end;" })
        silent(kept, ora);
    // FLASHBACK TABLE to an earlier time
    asks("flashback table emp to timestamp systimestamp - interval '3' second", ora,
         "This puts emp back as it was at an earlier time. Rows added since, and what was changed since, are gone. " + oraNow, 0);
    asks("FLASHBACK TABLE hr.emp, hr.dept TO SCN 1234", ora, "This puts hr.emp, hr.dept back as it was", 0);
    asks("begin execute immediate 'flashback table emp to restore point before_load'; end;", ora, "This block contains FLASHBACK TABLE emp.", 0);
    silent("flashback table emp to before drop", ora);
    silent("flashback table emp to before drop rename to emp2", ora);
    // the server's logs
    asks("reset binary logs and gtids", my, "This deletes every binary log file of the server.", 0);
    asks("RESET MASTER", maria, "This deletes every binary log file of the server.", 0);
    asks("reset replica all", my, "forget where it stands in the log of its source, and how it connects to it. It takes effect at once", 0);
    asks("reset slave", maria, "forget where it stands in the log of its source.", 0);
    asks("begin not atomic reset master; end", maria, "This block contains reset master.", 0);
    silent("reset persist", my);
    silent("reset query cache", maria);
    // PostgreSQL: a file of the server, a program there
    asks("copy emp to '/var/tmp/emp.csv'", pg, "This writes the file /var/tmp/emp.csv on the database server, over what that file holds now.", 2);
    asks("copy (select * from emp) to program 'cat > /tmp/x'", pg, "This runs a program on the database server", 1);
    asks("COPY emp (a, b) FROM PROGRAM 'curl http://x'", pg, "This runs a program on the database server", 1);
    for (const char *kept : { "copy emp to stdout", "copy emp from stdin", "copy emp from '/var/tmp/emp.csv'", "copy emp (a, b) to stdout with (format csv)",
                              "copy (select 'to program' from emp) to stdout" })
        silent(kept, pg);
    // autocommit switched on in the session itself: every change is final
    {
        Session on = maria;
        on.sessionCommits = true;
        const QString final = "The autocommit of this session is on: the server commits it at once, and it cannot be rolled back.";
        asks("analyze delete from orders", on, "This deletes rows of orders. " + final, 2, shop);
        asks("update orders set a = 1", on, final, 2, shop);
        asks("begin not atomic delete from orders; end", on, "This block contains DELETE FROM orders. " + final, 2, shop);
        silent("analyze delete from orders", maria, shop);
        silent("select 1", on, shop);
    }

    // ---- code without a copy, and what is made again
    Database old;
    old.there = { "PROCEDURE add_bonus", "VIEW V", "VIEW v", "TABLE t", "FUNCTION f", "PROCEDURE P" };
    asks("create or replace procedure add_bonus() select 1", maria, "This replaces the procedure add_bonus. TOra has no copy of the source it has now and cannot put it back.", 2, old);
    asks("create or replace definer = `a`@`b` sql security invoker view v as select 1", my, "This replaces the view v.", 2, old);
    asks("alter view v as select 2", my, "This replaces the view v.", 2, old);
    asks("create or replace table t (a int)", maria, "This removes the table t and its rows, and makes it again. MariaDB commits it at once", 0, old);
    asks("create or replace temporary table t (a int)", maria, "TOra could not find out whether there is one now.", 0, old);
    asks("create or replace function f() returns int language sql as 'select 1'", pgAuto, "This replaces the function f.", 2, old);
    asks("begin execute immediate 'create or replace procedure p is begin null; end;'; end;", ora, "TOra has no copy of the source it has now", 2, old);
    silent("create or replace procedure fresh() select 1", maria, old);
    silent("create or replace table fresh (a int)", maria, old);
    silent("create or replace function f() returns int language sql as 'select 1'", pg, old);
    silent("create or replace synonym s for t", ora, old);
    for (const char *made : { "create table t (a int)", "create index i on t (a)", "create view v as select 1 from dual", "create table t as select * from emp", "grant select on t to u",
                              "comment on table t is 'drop table t'", "rename a to b" })
        silent(made, ora);
    silent("create trigger g before insert on t for each row delete from items", my, shop);

    // ---- sessions
    asks("alter system kill session '12,345' immediate", ora, "This ends session 12,345. Its work that is not committed is rolled back.");
    asks("kill 12", my, "This ends session 12.");
    silent("kill query 12", my);
    silent("alter system switch logfile", ora);

    // ---- PostgreSQL: what waits for Commit is not asked about
    for (const char *waits : { "drop table t", "truncate t", "alter table t drop column a", "alter table t alter column a type int", "update t set a = 1",
                               "do $$ begin execute 'drop table ' || x; end $$", "drop schema s cascade" })
        silent(waits, pg);
    asks("drop table t", pgAuto, "This removes the table t and its rows. " + autoNow, 0);
    asks("alter table only t drop column if exists a cascade", pgAuto, "the column a from t", 0);
    asks("alter table t alter column a set data type int using a::int", pgAuto, "the type of a in t", 2);
    asks("alter table t alter a type int", pgAuto, "the type of a in t");
    silent("alter table t alter column a drop not null", pgAuto);
    silent("alter table t drop constraint c", pgAuto);
    silent("do $$ begin delete from t; end $$", pgAuto);
    for (const Session &either : { pg, pgAuto })
        asks("drop database d", either, "PostgreSQL runs this outside a transaction: it takes effect at once and cannot be rolled back.", 0);

    // ---- a script
    {
        const QStringList script { "update emp set a = 1", "delete from items", "select 1", "insert into emp values (2)", "begin not atomic create table x (a int); end" };
        const QList<Loss> all = judge(script, maria, shop);
        shop.engines.insert("emp", "InnoDB");
        const QList<Loss> known = judge(script, maria, shop);
        check(known.size() == 2 && known.at(0).statement == 1 && known.at(0).line == "UPDATE emp (statement 5 commits it: create table x)"
              && known.at(1).statement == 2 && known.at(1).line == "DELETE FROM items (MyISAM has no transactions)", "a later statement that commits takes an earlier change with it",
              said(known) + " / " + said(all));
        const QList<Loss> before = judge({ "begin not atomic create table x (a int); end", "update emp set a = 1" }, maria, shop);
        check(before.isEmpty(), "a change behind it still waits", said(before));
    }
    {
        // more than fit: DROP, TRUNCATE and dropped columns first, then what cannot be read
        QStringList script;
        for (int i = 1; i <= 6; ++i)
            script << QString("delete from items where id = %1").arg(i) << "begin not atomic execute immediate @a; end";
        for (int i = 1; i <= 3; ++i)
            script << QString("begin not atomic drop table d%1; end").arg(i);
        script << "begin not atomic alter table t drop column c; end";
        const QList<Loss> all = judge(script, maria, shop);
        int left = 0;
        const QStringList ten = shown(all, 10, left);
        check(all.size() == 16 && ten.size() == 10 && left == 6, "ten of sixteen", QString("%1, %2, %3").arg(all.size()).arg(ten.size()).arg(left));
        check(ten.value(0) == "Statement 13: a block with drop table d1" && ten.value(2) == "Statement 15: a block with drop table d3"
              && ten.value(3) == "Statement 16: a block with alter table t drop column c" && ten.value(4).startsWith("Statement 2: a block with dynamic SQL")
              && ten.filter("DELETE").isEmpty(), "what removes comes first", ten.join(" | "));
        const QStringList full = shown(all, 0, left);
        check(full.size() == 16 && left == 0 && full.first().startsWith("Statement 1: DELETE FROM items"), "the full list in the script's order", full.join(" | "));
        const QStringList few = shown(judge({ "delete from items", "begin not atomic drop table d1; end" }, maria, shop), 10, left);
        check(few.size() == 2 && few.first().startsWith("Statement 1: DELETE"), "a list that fits keeps the script's order", few.join(" | "));
        // the question shows its list a second time only when a line of it is not whole, or lines are left out
        bool cut = false;
        shown(judge({ "delete from items", "begin not atomic drop table d1; end" }, maria, shop), 10, left, true, &cut);
        check(!cut && left == 0, "nothing is cut of short lines");
        QStringList names;
        for (int i = 1; i <= 30; ++i)
            names << QString("table_%1").arg(i);
        const QList<Loss> wide = judge({ "delete from items", "begin not atomic drop table " + names.join(", ") + "; end" }, maria, shop);
        const QStringList lines = shown(wide, 10, left, true, &cut);
        check(cut && left == 0 && lines.size() == 2 && lines.at(1).size() == 160 && lines.at(1).endsWith("..."), "a long line is cut, and says so", lines.join(" | "));
        cut = false;
        const QStringList uncut = shown(wide, 0, left, true, &cut);
        check(!cut && uncut.value(1).endsWith("table_30"), "in the full list it is whole", uncut.join(" | "));
        const QStringList sentence = shown(judge({ "drop table " + names.join(", ") }, maria, shop), 10, left, false, &cut);
        check(!cut && sentence.value(0).contains("table_30"), "the sentence about one statement is never cut", sentence.join(" | "));
    }

    // ---- quotes read by sql_mode
    {
        Session unsure = my;
        unsure.textModes = toScriptSplit::ModesUnknown;
        asks("drop table \"t\"", unsure, "This removes");
        Session ansi = my;
        ansi.textModes = toScriptSplit::AnsiQuotes;
        asks("drop table \"my t\"", ansi, "the table my t and its rows");
    }

    // ---- what cannot be made of the text ends all the same
    for (const char *odd : { "", ";", "drop", "alter", "alter table", "alter table t drop", "truncate", "create or replace", "update", "delete from", "begin", "begin execute immediate; end;",
                             "with", "kill", "purge", "execute", "prepare", "merge into", "begin dbms_sql.parse(; end;", "alter table t modify (", "drop table (((", "set statement for", "\"", "'" })
        for (const Session &session : { ora, my, maria, pg, oraAuto, myAuto, pgAuto })
            judge({ odd }, session);

    std::cout << (failures ? "" : "all ") << checks - failures << " of " << checks << " checks passed\n";
    return failures ? 1 : 0;
}
