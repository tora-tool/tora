// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Which blank lines end a statement: the examples of
// docs/STATEMENT-SPLITTING.md, "Blank lines", and the cases the review of
// that note asked for. In a text here "|" stands for a blank line; the
// result names each of them, "/" an end and "+" none.

#include "parsing/tostatementends.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>

namespace
{
    int Failed = 0;

    QString ends(QString text, toScriptSplit::Dialect dialect, const toStatementEnds::Limits &limits = toStatementEnds::Limits(),
                 toStatementEnds::Decision *whole = nullptr)
    {
        text.replace("|", "\n\n");
        QList<toStatementEnds::Piece> pieces;
        qsizetype at = 0;
        for (;;)
        {
            const qsizetype blank = text.indexOf("\n\n", at);
            pieces << toStatementEnds::Piece { at, blank < 0 ? text.size() : blank };
            if (blank < 0)
                break;
            at = blank + 2;
        }
        const toStatementEnds::Decision decision = toStatementEnds::decide(text, pieces, dialect, 0, limits);
        if (whole)
            *whole = decision;
        QString said;
        for (bool end : decision.ends)
            said += end ? '/' : '+';
        return said;
    }

    void check(const char *what, const QString &is, const QString &wanted)
    {
        if (is == wanted)
            return;
        ++Failed;
        QTextStream(stdout) << "FAILED: " << what << ": is " << is << ", wanted " << wanted << "\n";
    }
}

int main()
{
    using namespace toScriptSplit;
    const Dialect all[] = { Oracle, MySql, Postgres };
    const char *const named[] = { "Oracle", "MySQL", "PostgreSQL" };

    for (int d = 0; d < 3; ++d)
    {
        const Dialect dialect = all[d];
        const QString dual = dialect == Oracle ? " from dual" : "";
        const auto is = [&](const char *what, const QString &text, const QString &wanted)
        {
            check(qPrintable(QString("%1: %2").arg(named[d], what)), ends(text, dialect), wanted);
        };
        // the table of the note
        is("UPDATE and its WHERE", "update t set a = 1|where id = 7", "+");
        is("DELETE and its AND", "delete from t where a = 1|and b = 2", "+");
        is("INSERT and its SELECT", "insert into t (a)|select a from s", "+");
        is("a union", "select a from t|union all|select a from s", "++");
        is("WITH and its query", "with x as (select 1" + dual + ")|select * from x", "+");
        is("two queries", "select 1" + dual + "|select 2" + dual, "/");
        is("a query and COMMIT, which could be its alias", "select * from employees|commit", "/");
        is("three statements", "select 1" + dual + "|update t set a = 1 where id = 7|commit", "//");
        is("a text with a blank line in it is not here: one piece", "select 'a' " + dual, "");
        // a word that starts a statement, standing where a name does, and no statement behind it
        is("SET as a name", "select|set|('t')", "++");
        is("a comment above the second query", "select 1" + dual + "|-- note\nselect 2" + dual, "/");
        is("a name that is no statement word begins nothing", "select 1" + dual + "|employees", "+");
        is("a statement just begun behind the line", "select 1" + dual + "|select", "/");
        is("and what is no beginning of one", "select 1" + dual + "|select from from", "+");
        is("a comma before the line", "select a,|b from t", "+");
    }

    // EXPLAIN and the write it explains are never parted
    for (Dialect dialect : { MySql, Postgres })
    {
        const char *name = dialect == MySql ? "MySQL" : "PostgreSQL";
        const auto is = [&](const char *what, const QString &text, const QString &wanted)
        {
            check(qPrintable(QString("%1: %2").arg(name, what)), ends(text, dialect), wanted);
        };
        for (const char *write : { "delete from t where id = 7", "insert into t values (7)", "update t set a = 1 where id = 7" })
        {
            for (const char *query : { "select 1", "select * from t", "select 1 as n" })
            {
                is("EXPLAIN between blank lines, before a write", QString("%1|explain|%2").arg(query, write), "/+");
                is("EXPLAIN under the query's line, a blank line before the write", QString("%1\nexplain|%2").arg(query, write), "+");
            }
            is("comment lines between EXPLAIN and the write", QString("select 1\nexplain\n-- one\n-- two\n-- three\n-- four|%1").arg(write), "+");
            is("a comment of four lines between them", QString("select 1\nexplain\n/* one\ntwo\nthree\nfour */|%1").arg(write), "+");
            is("EXPLAIN alone, a comment, the write", QString("explain|-- note\n%1").arg(write), "+");
        }
        // an UPDATE with a blank line behind every assignment: the EXPLAIN stays with it, whatever is cut
        for (int assignments : { 7, 8, 9, 12 })
        {
            QString text = "select 1|explain|update demo set";
            for (int i = 0; i < assignments; ++i)
                text += QString("|c%1 = %1%2").arg(i).arg(i + 1 < assignments ? "," : "");
            const QString said = ends(text, dialect);
            check(qPrintable(QString("%1: EXPLAIN and an UPDATE of %2 assignments, no end behind EXPLAIN or in the UPDATE").arg(name).arg(assignments)),
                  said.mid(1), QString(assignments + 1, '+'));
        }
        is("a quoted alias is no statement word", dialect == MySql ? "select 1|`explain`|delete from t where id = 7"
                                                                   : "select 1|\"explain\"|delete from t where id = 7", "+/");
    }
    check("Oracle: EXPLAIN PLAN FOR and its statement", ends("select 1 from dual|explain plan for|delete from t where id = 7", Oracle), "/+");
    check("Oracle: a name with a dollar sign is no statement word", ends("select 1 from dual|audit$ where 1 = 1", Oracle), "+");
    check("Oracle: MERGE and its clauses", ends("merge into t using s on (s.id = t.id)|when matched then update set t.a = 1|where t.b = 1", Oracle), "++");
    check("Oracle: GRANT and its option", ends("grant select on t to u|with grant option", Oracle), "+");

    // a long worksheet of queries without semicolons
    for (Dialect dialect : all)
    {
        QStringList queries;
        for (int i = 0; i < 500; ++i)
            queries << QString("select %1%2").arg(i).arg(dialect == Oracle ? " from dual" : "");
        QElapsedTimer timer;
        timer.start();
        toStatementEnds::Decision whole;
        const QString said = ends(queries.join("|"), dialect, toStatementEnds::Limits(), &whole);
        check("500 queries, 499 ends", said, QString(499, '/'));
        check("and no time ran out", QString::number(whole.late.size()), "0");
        QTextStream(stdout) << "500 queries: " << timer.elapsed() << " ms, " << whole.parses << " parses\n";
    }

    // no time: nothing is an end, and each line is named as one the time ran out on
    {
        toStatementEnds::Limits none;
        none.milliseconds = -1;
        toStatementEnds::Decision whole;
        check("without time nothing is an end", ends("select 1|select 2|select 3", Postgres, none, &whole), "++");
        check("and both lines are named", QString::number(whole.late.size()), "2");
        toStatementEnds::Limits little;
        little.longest = 10;
        check("a side too long to parse", ends("select 1, 2, 3, 4, 5|select 2", Postgres, little, &whole), "+");
        std::atomic<bool> canceled { true };
        toStatementEnds::Limits given;
        given.canceled = &canceled;
        check("given up from outside", ends("select 1|select 2", Postgres, given), "+");
    }

    // positions with characters of two units before them
    check("characters of two units", ends(QString::fromUtf8("select '\xF0\x9F\x98\x80'|select '\xF0\x9F\x98\x80' as commit|commit"), Postgres), "//");

    QTextStream(stdout) << (Failed ? QString("%1 check(s) failed\n").arg(Failed) : QString("statement ends: ok\n"));
    return Failed ? 1 : 0;
}
