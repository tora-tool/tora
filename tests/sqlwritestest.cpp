// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Whether a WITH writes, read from the tokens of each database's own grammar.

#include "parsing/tosqlwrites.h"
#include "core/topgstatement.h"

#include <QtCore/QTextStream>

using namespace toSqlWrites;

int main()
{
    QTextStream out(stdout);
    int failed = 0;
    // a WITH: whether it writes is read from the statement after its queries
    // and from the beginning of each query, never from a name
    struct With { const char *sql; bool writes; Dialect dialect; };
    const With withs[] =
    {
        {"with x(i) as (select 7) insert into t select i from x", true, Postgres},
        {"with x as (select 1) update t set a = 1", true, Postgres},
        {"with x as (select 1) delete from t", true, Postgres},
        {"with x as (select 1) merge into t using x on (true) when matched then do nothing", true, Postgres},
        {"with x as (insert into t values (1) returning a) select * from x", true, Postgres},
        {"with a as (select 1), b as materialized (delete from t returning *) select * from a, b", true, Postgres},
        {"with recursive r(n) as (select 1 union all select n + 1 from r where n < 3) search depth first by n set o insert into t select n from r", true, Postgres},
        {"with x as (select 1 as merge) select * from x", false, Postgres},
        {"with x as (select 1 as insert, 2 as update, 3 as delete) select insert, update, delete from x", false, Postgres},
        {"with merge as (select 1 as a) select * from merge", false, Postgres},
        {"with update(delete) as not materialized (select 1) select delete from update", false, Postgres},
        {"with x as (select 1 as \"merge\") select * from x", false, Postgres},
        {"with x as (select 1) select * from t for update", false, Postgres},
        {"with x as (select 1) select * from t for no key update", false, Postgres},
        {"with x as (select 'insert into t' as a) select * from x -- delete\n", false, Postgres},
        {"with recursive r(n) as (select 1 union all select n + 1 from r where n < 3) cycle n set insert using update select * from r", false, Postgres},
        {"with recursive r(n) as (select 1) search breadth first by n set o, s as (select 2) select * from r, s", false, Postgres},
        {"with x as (select 1) (select * from x)", false, Postgres},
        {"with x as (select 1) table x", false, Postgres},
        {"with", false, Postgres},
        {"with x as", false, Postgres},
        {"with x as (select 1", false, Postgres},
        {"select 1", false, Postgres},
        {"with x as (select 1 as `update`) select * from x", false, MySql},
        {"with `delete` as (select 1 as `a(b`) select * from `delete`", false, MySql},
        {"with x as (select 'it\\'s (' as a) select * from x", false, MySql},
        {"with x as (select 1 as `a`) update t set a = 1", true, MySql},
        {"with x as (select 1) delete from t where a in (select * from x)", true, MySql},
        {"with x as (\n  # update totals\n  select 1 as a\n)\nselect a from x", false, MySql},
        {"with x as (\n  -- update totals\n  select 1 as a\n)\nselect a from x", false, MySql},
        {"with x as (select 1 as a) # totals\nupdate t set a = 1", true, MySql},
        {"with x as (select 1 as a) -- totals\nupdate t set a = 1", true, MySql},
        {"with x as (select 5--2 as a) update t set a = 1", true, MySql},
        {"with x as (select \"1) update\" as a) select a from x", false, MySql},
        {"with x as (select 'a\\\\' as a) update t set a = 1", true, MySql},
        {"with x as (select 1 /* ) delete */ as a) select a from x", false, MySql},
        {"with x as (\n  -- update totals\n  select 1 as a /* delete /* insert */ ) update */\n)\nselect a from x", false, Postgres},
        {"with x as (select $$1) update$$ as a) select a from x", false, Postgres},
        {"with changed as (\n  with src(v) as (values (7))\n  insert into t(i) select v from src returning i\n)\nselect * from changed", true, Postgres},
        {"with a as (with b as (with c as (delete from t returning *) select * from c) select * from b) select * from a", true, Postgres},
        {"with a as (with b as (select 1 as update) select * from b) select * from a", false, Postgres},
        {"with a as (select 1) (with b as (select 2) select * from b)", false, Postgres},
        {"WITH x AS (SELECT nq'[1) Don't edit 2) Update totals]' AS msg FROM dual)\nSELECT msg FROM x", false, Oracle},
        {"WITH x AS (SELECT q'[1) Don't edit 2) Update totals]' AS msg FROM dual)\nSELECT msg FROM x", false, Oracle},
        {"with x as (select 1 from dual) update t set a = 1", false, Oracle},
    };
    for (const With &each : withs)
        if (with(QString::fromUtf8(each.sql), each.dialect) != each.writes)
        {
            ++failed;
            out << "FAILED: a WITH that " << (each.writes ? "writes" : "reads") << ": " << each.sql << "\n";
        }

    // MySQL: the session's sql_mode decides where a text ends
    struct Mode { const char *sql; bool ansiQuotes, noBackslashEscapes, writes; };
    const char *backslash = "WITH x AS (SELECT 'C:\\' AS a, ') update' AS b) SELECT a,b FROM x";
    const char *real = "WITH x AS (SELECT 'C:\\' AS a) UPDATE t SET a = 1";
    const char *named = "WITH x AS (SELECT 1 AS \"a\\\") UPDATE t SET a = 1";
    // ANSI_QUOTES alone: a backslash in a quoted name is a character, the quote after it ends the name
    const char *nameRead = "WITH x AS (SELECT 1 AS \"C:\\\", 2 AS \") update\") SELECT * FROM x";
    const char *nameWrite = "WITH x AS (SELECT 1 AS \"C:\\\") UPDATE t SET label = \"other\"";
    const Mode modes[] =
    {
        {nameRead, true, false, false},
        {nameRead, true, true, false},
        {nameWrite, true, false, true},
        {nameWrite, true, true, true},
        {backslash, false, true, false},
        {backslash, true, true, false},
        {real, false, true, true},
        {real, true, true, true},
        {named, true, false, true},
        {named, true, true, true},
        {named, false, true, true},
    };
    for (const Mode &each : modes)
        if (with(QString::fromUtf8(each.sql), MySql, 0, each.ansiQuotes, each.noBackslashEscapes) != each.writes)
        {
            ++failed;
            out << "FAILED: a WITH that " << (each.writes ? "writes" : "reads") << " with ANSI_QUOTES " << each.ansiQuotes
                << ", NO_BACKSLASH_ESCAPES " << each.noBackslashEscapes << ": " << each.sql << "\n";
        }
    // the mode not known: a WITH writes only when it does in every reading
    if (withInEveryMode(QString::fromUtf8(backslash)) || !withInEveryMode("with x as (select 1) update t set a = 1")
        || !withInEveryMode("with x as (select 'a' as \"b\") update t set a = 1"))
    {
        ++failed;
        out << "FAILED: a WITH read in every mode\n";
    }

    out << (failed ? QString("%1 checks failed\n").arg(failed) : QString("all checks passed\n"));
    // PostgreSQL: the value of an option, through the grammar's lexer
    {
        struct { bool outside; const char *sql; } options[] = {
            {true, "reindex (concurrently) index i"},
            {true, "reindex (concurrently true) index i"},
            {true, "reindex (concurrently on) index i"},
            {true, "reindex (concurrently 1) index i"},
            {true, "reindex (concurrently 'on') index i"},
            {true, "reindex (verbose, concurrently 'TRUE') table t"},
            {true, "reindex index concurrently i"},
            {false, "reindex (concurrently false) index i"},
            {false, "reindex (concurrently off) index i"},
            {false, "reindex (concurrently 0) index i"},
            {false, "reindex (concurrently 'off') index i"},
            {false, "reindex (concurrently 'false', verbose) table t"},
            // a value that is not read is not taken for "on"
            {false, "reindex (concurrently 2) index i"},
            {false, "reindex (concurrently E'on') index i"},
            {false, "reindex (verbose 1) index i"},
            {false, "create view v as select 1 as concurrently"},
            {true, "create index concurrently i on t (n)"},
        };
        for (const auto &c : options)
            if (toPgStatement::outsideOnly(toSqlWrites::postgresWords(c.sql)) != c.outside)
            {
                out << "FAILED: outside a transaction only, by the grammar: " << c.sql << " [" << toSqlWrites::postgresWords(c.sql).join(' ') << "]\n";
                ++failed;
            }
    }
    return failed ? 1 : 0;
}
