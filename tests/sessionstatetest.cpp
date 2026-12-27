// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosessionstate.h"

#include <QtCore/QTextStream>

// The statements after which a SQL Editor tab keeps its session, and those
// after which it does not have to.
int main()
{
    QTextStream out(stdout);
    int failed = 0;
    const auto check = [&](bool wanted, const char *sql, toScriptSplit::Dialect dialect)
    {
        if (toSessionState::changes(QString::fromUtf8(sql), dialect) != wanted)
        {
            ++failed;
            out << "FAILED: " << (wanted ? "changes its session: " : "does not: ") << sql << "\n";
        }
    };
    using namespace toScriptSplit;
    // Oracle
    check(true, "alter session set nls_date_format = 'YYYY'", Oracle);
    check(true, "  -- the format\n ALTER  SESSION SET current_schema = HR", Oracle);
    check(true, "/* c */ begin dbms_session.set_identifier('x'); end;", Oracle);
    check(true, "declare n number; begin pkg.set_state(1); end;", Oracle);
    check(true, "call dbms_application_info.set_module('m', 'a')", Oracle);
    check(true, "exec dbms_session.set_role('R')", Oracle);
    check(true, "set role all", Oracle);
    check(true, "create private temporary table ora$ptt_t (a number) on commit preserve definition", Oracle);
    check(false, "create global temporary table t (a number)", Oracle);
    check(true, "<<outer>> begin null; end;", Oracle);
    check(false, "select 'alter session' from dual", Oracle);
    check(false, "update t set a = 1 -- begin", Oracle);
    check(false, "create or replace procedure p as begin null; end;", Oracle);
    check(false, "alter system set open_cursors = 300", Oracle);
    check(false, "insert into t values ('SET ROLE')", Oracle);
    check(false, "", Oracle);
    // MySQL and MariaDB
    check(true, "set session sql_mode = 'ANSI_QUOTES'", MySql);
    check(true, "SET @n = 5", MySql);
    check(true, "use tora_test", MySql);
    check(true, "# a comment\nUSE `other`", MySql);
    check(true, "create temporary table t (a int)", MySql);
    check(true, "prepare s from 'select 1'", MySql);
    check(true, "lock tables t write", MySql);
    check(true, "select @row := @row + 1 from t", MySql);
    check(true, "select count(*) into @n from t", MySql);
    check(true, "call fill_state()", MySql);
    check(true, "execute immediate 'set autocommit = 1'", MySql);
    check(true, "EXECUTE s", MySql);
    check(true, "select get_lock('tora', 0)", MySql);
    check(true, "do GET_LOCK ('tora', 0)", MySql);
    check(false, "select 'get_lock(1)', release_lock('tora')", MySql);
    check(false, "select 'set x = 1'", MySql);
    check(false, "select `set` from t", MySql);
    check(false, "update t set a = 1", MySql);
    check(false, "create table t (a int)", MySql);
    check(false, "select 'x@y := z'", MySql);
    // PostgreSQL
    check(true, "set search_path = hr, public", Postgres);
    check(true, "SET LOCAL statement_timeout = 0", Postgres);
    check(true, "reset all", Postgres);
    check(true, "do $$ begin perform set_config('a.b', 'c', false); end $$", Postgres);
    check(true, "select set_config('tora.x', 'y', false)", Postgres);
    check(true, "create temp table t (a int)", Postgres);
    check(true, "create temporary table t as select 1", Postgres);
    check(true, "prepare q as select 1", Postgres);
    check(true, "listen changes", Postgres);
    check(true, "declare c cursor with hold for select 1", Postgres);
    check(false, "select 'set search_path'", Postgres);
    check(false, "update t set a = 1", Postgres);
    check(false, "select $$ set_config( $$", Postgres);
    check(true, "select pg_advisory_lock(7)", Postgres);
    check(true, "select pg_try_advisory_lock_shared (7, 8)", Postgres);
    check(false, "select pg_advisory_xact_lock(7)", Postgres);
    check(false, "select 'pg_advisory_lock(7)'", Postgres);
    check(false, "create table t (a int)", Postgres);
    check(false, "select \"set\" from t", Postgres);
    out << (failed ? "FAILED\n" : "all checks passed\n");
    return failed ? 1 : 0;
}
