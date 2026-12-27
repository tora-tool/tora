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
    const QString insert = "insert into t values (1, 10)";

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
