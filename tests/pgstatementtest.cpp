// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topgstatement.h"

#include <QtCore/QTextStream>

// Which PostgreSQL statements run by themselves (they only read) and which
// need a transaction opened before them. A statement wrongly read as
// "reads only" is committed by the server the moment it ends.
int main()
{
    QTextStream out(stdout);
    int failed = 0;
    using namespace toPgStatement;
    const auto reads = [&](bool wanted, const char *sql)
    {
        if (queryShaped(words(tokens(QString::fromUtf8(sql)))) != wanted)
        {
            ++failed;
            out << "FAILED: " << (wanted ? "begins as a read: " : "begins as no read: ") << sql << "\n";
        }
    };
    const auto same = [&](const char *sql, const char *wanted)
    {
        const QString got = tokens(QString::fromUtf8(sql)).join(' ');
        if (got != QLatin1String(wanted))
        {
            ++failed;
            out << "FAILED: tokens of " << sql << "\n   got    " << got << "\n   wanted " << wanted << "\n";
        }
    };

    // by its beginning alone: what it does is asked of the server
    reads(true, "select 1");
    reads(true, "  -- a note\n SELECT * FROM t");
    reads(true, "values (1), (2)");
    reads(true, "table t");
    reads(true, "show search_path");
    reads(true, "set search_path = hr");
    reads(true, "reset search_path");
    reads(true, "select * from t for update");
    reads(true, "with x as (insert into t values (1) returning id) select * from x");
    reads(true, "explain analyze update t set n = 1");
    reads(true, "/* insert */ select f()");
    reads(false, "set local search_path = hr");
    reads(false, "set transaction isolation level serializable");
    reads(false, "set session authorization hr");
    reads(false, "insert into t values (1)");
    reads(false, "update t set n = 1");
    reads(false, "lock table t");
    reads(false, "declare c cursor for select 1");
    reads(false, "call p()");
    reads(false, "do $$ begin null; end $$");

    // the user's own transaction control, read past comments
    {
        const QStringList w = words(tokens("rollback /* probe */ to savepoint s"));
        if (!controls(w) || !w.contains("TO"))
        {
            ++failed;
            out << "FAILED: rollback to a savepoint behind a comment: " << w.join(' ') << "\n";
        }
        if (!outsideOnly(words(tokens("create index /* c */ concurrently i on t (n)"))))
        {
            ++failed;
            out << "FAILED: CREATE INDEX CONCURRENTLY behind a comment\n";
        }
        // what the server refuses in a transaction, by the word's place in the statement
        const struct { bool outside; const char *sql; } cases[] = {
            {true, "vacuum t"},
            {true, "create unique index concurrently i on t (n)"},
            {true, "create index concurrently if not exists i on t (n)"},
            {true, "drop index concurrently i"},
            {true, "drop index concurrently if exists i"},
            {true, "reindex table concurrently t"},
            {true, "reindex (concurrently) index i"},
            {true, "reindex (verbose, concurrently true) table t"},
            {true, "reindex schema public"},
            {true, "reindex database tora_test"},
            {true, "alter table t detach partition p concurrently"},
            {true, "alter database d set tablespace s"},
            {true, "alter system set work_mem = '8MB'"},
            {true, "create database d"},
            {true, "drop tablespace s"},
            {true, "cluster"},
            {true, "cluster (verbose)"},
            {false, "create view v as select 1 as concurrently"},
            {false, "create table concurrently (n int)"},
            {false, "create index i on t (concurrently)"},
            {false, "create index i on concurrently (n)"},
            {false, "drop index i"},
            {false, "drop table concurrently"},
            {false, "comment on table t is 'concurrently'"},
            {false, "reindex table t"},
            {false, "reindex index concurrently_i"},
            {false, "reindex (concurrently false) table t"},
            {false, "reindex (concurrently off, verbose) index i"},
            {false, "reindex (concurrently 0) index i"},
            {false, "reindex (concurrently 'off') index i"},
            {false, "reindex (concurrently 'FALSE', verbose) table t"},
            {true, "reindex (concurrently 1) index i"},
            {true, "reindex (concurrently 'on') index i"},
            {true, "reindex (concurrently on) index i"},
            {true, "reindex (verbose false, concurrently) index i"},
            {false, "alter table t detach partition p"},
            {false, "alter table t rename column c to concurrently"},
            {false, "alter database d set work_mem = '8MB'"},
            {false, "alter database d rename to e"},
            {false, "cluster t using i"},
            {false, "cluster t"},
            {false, "refresh materialized view concurrently m"},
            {false, "select 'vacuum'"},
            {false, "insert into t values ('create index concurrently')"},
        };
        for (const auto &c : cases)
            if (outsideOnly(words(tokens(c.sql))) != c.outside)
            {
                ++failed;
                out << "FAILED: outside a transaction only, expected " << (c.outside ? "yes" : "no") << ": " << c.sql << "\n";
            }
        if (!definition(words(tokens("/* c */ create table t (n int)"))) || definition(words(tokens("select 'create'"))))
        {
            ++failed;
            out << "FAILED: DDL\n";
        }
    }

    same("select a.b, f(x) from \"T\" where c = 'x' and d = $1", "SELECT A B , F ( X ) FROM \"T\" WHERE C AND D $1");
    same("select e'a\\'b', E 'c', b'01', x'ff'", "SELECT , E , ,");
    same("unterminated 'string", "UNTERMINATED");
    same("unterminated $$ text", "UNTERMINATED");

    out << (failed ? QString("%1 checks failed\n").arg(failed) : QString("all checks passed\n"));
    return failed ? 1 : 0;
}
