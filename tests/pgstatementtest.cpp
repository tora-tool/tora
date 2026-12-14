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
        if (readsOnly(tokens(QString::fromUtf8(sql))) != wanted)
        {
            ++failed;
            out << "FAILED: " << (wanted ? "only reads: " : "needs a transaction: ") << sql << "\n";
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

    // plain cases
    reads(true, "select 1");
    reads(true, "  -- a note\n SELECT * FROM t");
    reads(true, "values (1), (2)");
    reads(true, "table t");
    reads(true, "show search_path");
    reads(true, "set search_path = hr");
    reads(false, "set local search_path = hr");
    reads(false, "insert into t values (1)");
    reads(false, "update t set n = 1");
    reads(false, "select * from t for update");
    reads(false, "select * into u from t");
    reads(false, "with x as (insert into t values (1) returning id) select * from x");

    // what stands in a string, a dollar-quoted text, a quoted name or a comment is no word
    reads(false, "with x as (select '--') insert into t select 1");
    reads(false, "with x as (select '-- a' as a), y as (update t set n = 1 returning n) select * from x, y");
    reads(false, "with x as (select '/*') insert into t select 1 -- */");
    reads(false, "with x as (select $$--$$) delete from t");
    reads(false, "with x as (select $q$ ' -- $q$) delete from t");
    reads(false, "with x as (select E'it\\'s --') delete from t");
    reads(false, "with x as (select \"--\" from u) delete from t");
    reads(true, "select 'insert into t' from u");
    reads(true, "select $$ update t set n = 1 $$");
    reads(true, "select \"UPDATE\", \"for\" from u");
    reads(true, "select 1 -- for update");
    reads(true, "select 1 /* outer /* inner */ delete */ from u");
    reads(true, "select $1::int, 'x' where $2 = 'insert'");
    reads(false, "select 1 /* note */ for /* note */ update");

    // EXPLAIN: with ANALYZE the statement is carried out
    reads(true, "explain select * from t");
    reads(true, "explain update t set n = 1");
    reads(true, "explain (costs off, format json) update t set n = 1");
    reads(true, "explain (analyze false) update t set n = 1");
    reads(true, "explain (analyze off, verbose) update t set n = 1");
    reads(true, "explain select analyze from t");
    reads(false, "explain analyze update t set n = 1");
    reads(false, "EXPLAIN ANALYSE VERBOSE update t set n = 1");
    reads(false, "explain (analyze) update t set n = 1");
    reads(false, "explain (analyze, buffers) update t set n = 1");
    reads(false, "explain (verbose true, costs true, analyze true) update t set n = 1");
    reads(false, "explain (format json, timing off, summary on, analyze) delete from t");
    reads(false, "explain ( /* c */ analyze ) update t set n = 1");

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
