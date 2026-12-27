// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tomysqlstatement.h"
#include "parsing/toscriptsplit.h"

#include <QtCore/QStringList>
#include <QtCore/QTextStream>

// What TOra takes a MySQL or MariaDB session's transaction to be after a
// run of statements. "Changes wait" wrongly read as "clean" loses them: the
// tab gives its session back and the pool rolls it back.
int main()
{
    QTextStream out(stdout);
    int failed = 0;
    const auto after = [&](bool changed, bool open, const QStringList &statements)
    {
        toMySqlStatement::State state;
        for (const QString &sql : statements)
            state = toMySqlStatement::note(sql, state);
        if (state.Changed != changed || state.Open != open)
        {
            ++failed;
            out << "FAILED: wanted changes " << changed << " open " << open << ", got " << state.Changed << " " << state.Open
                << " after: " << statements.join(" | ") << "\n";
        }
    };
    // the same with the session's autocommit on, as the server says it
    const auto committing = [&](bool changed, bool open, const QStringList &statements)
    {
        toMySqlStatement::State state;
        state.AutoCommit = true;
        for (const QString &sql : statements)
            state = toMySqlStatement::note(sql, state);
        if (state.Changed != changed || state.Open != open || !state.AutoCommit)
        {
            ++failed;
            out << "FAILED: with autocommit on, wanted changes " << changed << " open " << open << ", got " << state.Changed << " " << state.Open
                << " after: " << statements.join(" | ") << "\n";
        }
    };
    const QString insert = "insert into t values (1, 10)";

    // what a statement that reads calls like a function: a stored one may have changed data
    const auto calls = [&](const QString &sql, const QStringList &wanted, int modes = 0)
    {
        const QStringList got = toMySqlStatement::note(sql, toMySqlStatement::State(), modes).Called;
        for (const QString &name : wanted)
            if (!got.contains(name))
            {
                ++failed;
                out << "FAILED: \"" << name << "\" is not among what is called (" << got.join(",") << ") in: " << sql << "\n";
            }
        if (wanted.isEmpty() && !got.isEmpty())
        {
            ++failed;
            out << "FAILED: nothing is called, got " << got.join(",") << " in: " << sql << "\n";
        }
    };
    // the same, and nothing else
    const auto only = [&](const QString &sql, const QStringList &wanted)
    {
        const QStringList got = toMySqlStatement::note(sql, toMySqlStatement::State(), 0).Called;
        if (got != wanted)
        {
            ++failed;
            out << "FAILED: wanted called (" << wanted.join(",") << "), got (" << got.join(",") << ") in: " << sql << "\n";
        }
    };
    calls("select f()", {"F"});
    only("select count(*), shop.price_of (id) from t", {"PRICE_OF"});
    // the server's own functions and words are no stored function's name
    only("select row_count()", {});
    only("select found_rows()", {});
    only("select count(*), max(n) from t where id in (1, 2) and exists (select 1 from t) and not (n > 1)", {});
    only("select abs(-1), my_abs(2)", {"MY_ABS"});
    only("select concat(f(), now())", {"F"});
    only("select if(a > 0, f(a), 0), cast(g() as decimal(10,2)) from t", {"F", "G"});
    // ... unless a schema is named, or a space sets the name apart
    only("select shop.count(1)", {"COUNT"});
    only("select shop . now()", {"NOW"});
    only("select count (*) from t", {"COUNT"});
    only("select 1 from t where id in (1)", {});
    // a name with a letter outside A to Z is not looked up: it may be one
    only(QString::fromUtf8("select caf\u00e9(7)"), {QString()});
    only(QString::fromUtf8("select \u00e9crire(), now()"), {QString()});
    only(QString::fromUtf8("select shop.\u8a08\u7b97(1)"), {QString()});
    calls(QString::fromUtf8("select stra\u00dfe (1)"), {QString()});
    // one that starts with a digit is a name as a whole
    only("select 2fast()", {"2FAST"});

    // CREATE, DROP and ALTER FUNCTION: the stored functions are others afterwards
    const auto defines = [&](const QString &sql, bool wanted)
    {
        if (toMySqlStatement::note(sql, toMySqlStatement::State(), 0).Functions != wanted)
        {
            ++failed;
            out << "FAILED: wanted " << (wanted ? "a" : "no") << " change of the stored functions in: " << sql << "\n";
        }
    };
    defines("create function f() returns int return 1", true);
    defines("CREATE OR REPLACE DEFINER = current_user() FUNCTION f() returns int return 1", true);
    defines("create definer='a'@'b' aggregate function if not exists f(x int) returns int return 1", true);
    defines("create definer = `a` @ `b` function f() returns int return 1", true);
    defines("/* new */ drop function if exists shop.f", true);
    defines("alter function f comment 'x'", true);
    defines("create procedure p() select 1", false);
    defines("show create function f", false);
    defines("create table function_log (id int)", false);
    defines("select 'create function f'", false);
    defines("drop table functions", false);
    calls("set @x = f()", {"F"});
    calls("do f(1), g()", {"F", "G"});
    calls("with x as (select f() as n) select n from x", {"F"});
    calls("(select f())", {"F"});
    calls("values (f())", {"F"});
    calls("/* first */ SELECT\n  f\n  ( 1 )", {"F"});
    calls("select `my f`(1)", {QString()});
    calls("select \"f\"()", {QString()}, toScriptSplit::AnsiQuotes);
    // MariaDB: the statement behind ANALYZE and SET STATEMENT
    calls("analyze select f()", {"F"});
    calls("set statement max_statement_time = 5 for select f()", {"F"});
    // nothing that is not code, and no statement that does not run what it names
    calls("select 'f()', \"g()\" -- h()\n from t /* i() */", {});
    calls("select 1", {});
    calls("explain select f()", {});
    calls("create view v as select f()", {});
    calls("prepare s from 'select f()'", {});
    calls("show create function f", {});
    // (a statement that changes by its text needs no telling)
    calls("insert into t values (f())", {});

    // LOAD INDEX INTO CACHE commits, LOAD DATA changes
    after(false, false, {insert, "load index into cache t"});
    after(false, false, {insert, "LOAD  INDEX INTO CACHE t IGNORE LEAVES"});
    after(true, true, {"load data infile 'f' into table t"});
    {
        // (MariaDB does not commit for it)
        toMySqlStatement::State state;
        state.MariaDb = true;
        state = toMySqlStatement::note("load index into cache t", toMySqlStatement::note(insert, state));
        if (!state.Changed || !state.Open || !state.MariaDb)
        {
            ++failed;
            out << "FAILED: on MariaDB a change waits after LOAD INDEX INTO CACHE\n";
        }
    }
    // CACHE INDEX commits on MySQL, and not on MariaDB
    after(false, false, {insert, "cache index t in default"});
    {
        toMySqlStatement::State state;
        state.MariaDb = true;
        state = toMySqlStatement::note("CACHE  INDEX t IN default", toMySqlStatement::note(insert, state));
        if (!state.Changed || !state.Open)
        {
            ++failed;
            out << "FAILED: on MariaDB a change waits after CACHE INDEX\n";
        }
    }

    // autocommit on: a change is committed as it is made, and nothing waits
    committing(false, false, {insert});
    committing(false, false, {insert, "update t set n = 2", "select * from t"});
    committing(false, false, {"call fill()"});
    // ... but for a transaction that was opened, until it ends
    committing(true, true, {"start transaction", insert});
    committing(true, true, {"BEGIN", insert, "select * from t"});
    committing(true, true, {"begin work", insert, "savepoint s", "rollback to s"});
    committing(true, true, {"xa start 'x'", insert});
    committing(true, true, {"start transaction", insert, "commit and chain", insert});
    committing(false, false, {"start transaction", insert, "commit"});
    committing(false, false, {"start transaction", insert, "rollback", insert});
    committing(false, false, {"start transaction", insert, "create table u (n int)", insert});
    committing(false, false, {"start transaction", insert, "lock tables t write", insert});
    // a block is no transaction
    committing(false, false, {"begin not atomic insert into t values (1, 1); end"});
    // set on again inside a transaction, autocommit commits nothing
    committing(true, true, {"start transaction", insert, "set autocommit = 1"});
    committing(false, false, {"start transaction", insert, "set password = 'x'"});

    after(true, true, {insert});
    // what ends nothing: a prepared statement forgotten, the list of XA transactions
    after(true, true, {insert, "prepare s from 'select 1'", "drop prepare s"});
    after(true, true, {insert, "DEALLOCATE PREPARE s"});
    after(true, true, {insert, "xa recover"});
    after(false, true, {insert, "xa start 'x'"});
    after(false, false, {insert, "drop table t"});
    // MariaDB: ANALYZE and SET STATEMENT ... FOR run the statement they stand before
    after(true, true, {insert, "analyze select * from t"});
    after(true, true, {insert, "analyze format=json select * from t"});
    after(true, true, {insert, "ANALYZE FORMAT = JSON\nselect * from t"});
    after(true, true, {"analyze update t set n = 1"});
    after(true, true, {"analyze format=json delete from t"});
    after(true, true, {"set statement max_statement_time = 5 for update t set n = 1"});
    after(false, true, {"set statement max_statement_time = 5 for select * from t"});
    after(false, false, {insert, "analyze table t"});
    after(false, false, {insert, "set statement max_statement_time = 5 for commit"});
    after(false, false, {insert, "commit"});
    after(false, false, {insert, "rollback"});
    after(false, false, {insert, "/* done */ ROLLBACK WORK"});

    // a rollback to a savepoint ends nothing, with or without a comment in it
    after(true, true, {insert, "savepoint s", "update t set n = 20", "rollback to savepoint s"});
    after(true, true, {insert, "savepoint s", "rollback /* probe */ to savepoint s"});
    after(true, true, {insert, "rollback -- probe\n to s"});
    after(true, true, {insert, "ROLLBACK # probe\n WORK /* x */ TO SAVEPOINT s"});
    // a word in a string or a comment is none of the statement's
    after(false, false, {insert, "rollback /* to savepoint s */"});
    after(false, false, {insert, "commit -- and chain"});

    // /*! ... */ and /*M! ... */ are carried out by the server: their words count
    after(true, true, {insert, "savepoint s", "rollback /*! to savepoint s */"});
    after(true, true, {insert, "savepoint s", "ROLLBACK /*!50000 TO SAVEPOINT s */"});
    after(true, true, {insert, "savepoint s", "rollback /*M! to savepoint s */"});
    after(true, true, {insert, "savepoint s", "rollback /*M!100500 to savepoint s */"});
    after(true, true, {insert, "create /*! temporary */ table tmp_probe (id int)"});
    after(true, true, {insert, "/*!40101 set @probe = 1 */"});
    // ... on a server that carries them out. One that does not (a version
    // above its own, /*M! on MySQL) reads a comment: whatever either reading
    // leaves waiting stays so
    after(true, true, {insert, "set /*!99999 autocommit = 1, */ @probe = 1"});
    after(true, true, {insert, "set /*M! autocommit = 1, */ @probe = 1"});
    after(true, true, {insert, "/*! commit */"});
    after(true, true, {insert, "/*!99999 create table u (id int) */"});
    after(false, false, {insert, "commit /*! work */"});
    after(true, true, {"/*!50000 insert into t values (1, 10) */"});
    after(false, false, {insert, "rollback /* to savepoint s */"});
    after(false, false, {insert, "rollback /*! */ /* to savepoint s */"});

    // AND CHAIN: ended, and the next transaction open
    after(false, true, {insert, "commit and chain"});
    after(false, true, {insert, "rollback /* x */ and /* y */ chain"});
    after(false, false, {insert, "commit and no chain"});

    // DDL commits; a temporary table does not
    after(false, false, {insert, "create table u (id int)"});
    after(true, true, {insert, "create temporary table tmp_probe (id int)"});
    after(true, true, {insert, "create /* probe */ temporary table tmp_probe (id int)"});
    after(true, true, {insert, "CREATE OR REPLACE -- probe\n TEMPORARY TABLE tmp_probe (id int)"});
    after(true, true, {insert, "drop /* probe */ temporary table if exists tmp_probe"});
    after(false, false, {insert, "create table `temporary` (id int)"});
    after(false, false, {insert, "create /* temporary */ table u (id int)"});

    // what only reads leaves things as they are
    after(true, true, {insert, "select 'commit'"});
    after(true, true, {insert, "select * from t -- rollback"});
    after(false, true, {"select 1"});
    after(false, true, {"with x as (select 'update') select * from x"});
    after(true, true, {"with x as (select 1) update t set n = 1"});
    after(true, true, {"/* note */ # another\n -- third\n update t set n = 1"});

    // SET
    after(true, true, {insert, "set @x = 1"});
    after(false, false, {insert, "set autocommit = 1"});
    after(false, false, {insert, "set /* now */ @@session.autocommit := ON"});
    after(true, true, {insert, "set @note = 'autocommit = 1'"});

    // LOCK TABLES and UNLOCK TABLES
    after(true, true, {insert, "unlock tables"});
    after(false, false, {"lock tables t write", insert, "unlock tables"});

    // MariaDB's block is no transaction start
    after(true, true, {"begin /* c */ not atomic insert into t values (1, 1); end"});
    after(false, true, {insert, "begin"});
    after(false, true, {insert, "start /* c */ transaction"});

    // the session's sql_mode decides where a text ends
    {
        const toMySqlStatement::State clean;
        const QString sql = "with x as (select 'C:\\' as a, ') update' as b) select a, b from x";
        const toMySqlStatement::State byDefault = toMySqlStatement::note(sql, clean),
                                      plain = toMySqlStatement::note(sql, clean, toScriptSplit::NoBackslashEscapes),
                                      unknown = toMySqlStatement::note(sql, clean, toScriptSplit::ModesUnknown);
        if (!byDefault.Changed || plain.Changed || !unknown.Changed)
        {
            ++failed;
            out << "FAILED: a text that ends in a backslash: by default changed " << byDefault.Changed << ", with NO_BACKSLASH_ESCAPES changed "
                << plain.Changed << ", mode not known changed " << unknown.Changed << "\n";
        }
    }

    out << (failed ? QString("%1 checks failed\n").arg(failed) : QString("all checks passed\n"));
    return failed ? 1 : 0;
}
