// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The scratch database of an assisted import: where it is kept and for
// whom, a source read into it, the working table, and above all what the
// restricted query may and may not do.
//
//   importscratchtest <tests/import/assisted>

#include "core/toimportscratch.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int Failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++Failures;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
    {
        printf("usage: importscratchtest <tests/import/assisted>\n");
        return 2;
    }
    const QString fixtures = QString::fromLocal8Bit(argv[1]);
    QTemporaryDir temp;
    const QString folder = temp.filePath("import-scratch");

    check(toImportScratch::validId("orders_2026") && !toImportScratch::validId("Orders") && !toImportScratch::validId("1a")
          && !toImportScratch::validId("a b") && !toImportScratch::validId("") && !toImportScratch::validId(QString(31, 'a'))
          && !toImportScratch::validId("a\"; drop"), "ids");

    QString path;
    {
        toImportScratch scratch;
        check(scratch.create(folder), "create", scratch.error());
        path = scratch.path();
        check(QFile::exists(path) && QFileInfo(path).absolutePath() == QFileInfo(folder).absoluteFilePath(), "the file is in the folder", path);
#ifndef Q_OS_WIN
        const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                                                | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
        check(!(QFile::permissions(path) & others), "the file is for the user only");
        check(!(QFile::permissions(folder) & others), "the folder is for the user only");
#endif
        // a running import's file is not swept
        check(toImportScratch::sweep(folder) == 0 && QFile::exists(path), "sweep leaves a file that is held");

        toXlsxReader reader;
        check(reader.open(fixtures + "/customers.xlsx") && reader.select(0), "the fixture opens", reader.error());
        const toImportScratch::Loaded loaded = scratch.loadSource("customers", reader);
        check(loaded.error.isEmpty() && loaded.rows == 43 && loaded.lastRow == 44 && loaded.columns == 8, "a sheet is read",
              QString("%1 rows to %2, %3 columns %4").arg(loaded.rows).arg(loaded.lastRow).arg(loaded.columns).arg(loaded.error));
        toXlsxReader again;
        again.open(fixtures + "/customers.xlsx");
        again.select(0);
        check(!scratch.loadSource("customers", again).error.isEmpty(), "a source is written once");
        check(!scratch.loadSource("Bad Name", again).error.isEmpty(), "a source needs a sound name");

        // the fixed forms and what each cell was
        auto one = [&](const QString &sql)
        {
            auto query = scratch.prepare(sql);
            return query && query->step() ? (query->isNull(0) ? QString("<null>") : query->text(0)) : QString("<none> ") + scratch.error();
        };
        check(one("SELECT c1 || '|' || k1 FROM src_customers WHERE _row = 5") == "1001|n", "a number", one("SELECT c1 || '|' || k1 FROM src_customers WHERE _row = 5"));
        check(one("SELECT COUNT(*) FROM src_customers WHERE k5 = 'd' AND c5 GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]'") == "30", "dates in their fixed form");
        check(one("SELECT COUNT(*) FROM src_customers WHERE k6 = 'e' AND c6 = '#N/A'") == "1", "an error value");
        check(one("SELECT COUNT(*) FROM src_customers WHERE k7 = 'b' AND c7 IN ('true', 'false')") == "2", "booleans");
        check(one("SELECT COUNT(*) FROM src_customers WHERE k8 = 'n' AND c8 LIKE '%e+17'") == "3", "numbers as the file holds them");
        check(one("SELECT COUNT(*) FROM src_customers WHERE c5 IS NULL AND k5 IS NULL AND _row > 4") == "1", "an empty cell is null");
        check(one("SELECT COUNT(*) FROM src_customers WHERE _row = 3") == "0", "an empty row is not kept");

        // the working table: the block of data, with lineage
        check(scratch.resetWorking("customers", 4, 5, 0), "working table", scratch.error());
        check(scratch.rowCount("w_customers") == 40, "the block of data", QString::number(scratch.rowCount("w_customers")));
        check(one("SELECT _from FROM w_customers WHERE _row = 12") == "customers:12", "lineage");
        check(scratch.columnIds("w_customers") == QStringList({ "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" }), "column ids",
              scratch.columnIds("w_customers").join(","));
        check(scratch.exec("UPDATE w_customers SET c2 = 'changed'") && scratch.resetWorking("customers", 4, 5, 20)
              && scratch.rowCount("w_customers") == 16 && one("SELECT COUNT(*) FROM w_customers WHERE c2 = 'changed'") == "0",
              "made again from the source, the source untouched");
        check(scratch.addColumn("w_customers", "c9") && scratch.columnIds("w_customers").size() == 9
              && !scratch.addColumn("w_customers", "c9; drop table x"), "a column is added");
        check(scratch.exec("CREATE TABLE w_other AS SELECT * FROM w_customers") && scratch.exec("CREATE TABLE secret (x TEXT)")
              && scratch.exec("INSERT INTO secret VALUES ('hidden')"), "more tables");

        // ---- the restricted query
        const QStringList allowed { "w_customers" };
        toImportScratch::Limits limits;
        int rows = 0;
        QStringList seen;
        const auto count = [&](const QStringList &names, const QList<toImportScratch::Value> &)
        {
            seen = names;
            ++rows;
            return true;
        };
        QString problem = scratch.selectRestricted("SELECT a._from, upper(trim(a.c2)) AS name FROM w_customers a WHERE a.c1 LIKE '10%' ORDER BY a._row",
                                                   allowed, limits, count);
        check(problem.isEmpty() && rows == 16 && seen == QStringList({ "_from", "name" }), "a plain SELECT runs", problem + QString(" %1 rows").arg(rows));
        const auto refused = [&](const char *sql, const char *what)
        {
            int got = 0;
            const QString why = scratch.selectRestricted(QString::fromLatin1(sql), allowed, limits,
                                                         [&](const QStringList &, const QList<toImportScratch::Value> &) { ++got; return true; });
            check(!why.isEmpty() && got == 0, what, why.isEmpty() ? QString("it ran, %1 rows").arg(got) : QString());
        };
        refused("SELECT x FROM secret", "another table of the database is not read");
        refused("SELECT c2 FROM w_other", "a working table that is not named is not read");
        refused("SELECT c2 FROM src_customers", "the sources' own tables are not read");
        refused("SELECT name FROM sqlite_master", "the schema is not read");
        refused("SELECT a.c2 FROM w_customers a JOIN secret s ON 1 = 1", "nor in a join");
        refused("SELECT c2 FROM w_customers WHERE c2 IN (SELECT x FROM secret)", "nor in a subquery");
        refused("ATTACH DATABASE '/tmp/other.sqlite' AS o", "ATTACH");
        refused(QString("ATTACH DATABASE '%1' AS o").arg(path).toLatin1().constData(), "ATTACH of a file that exists");
        refused("PRAGMA table_info(w_customers)", "PRAGMA");
        refused("SELECT * FROM pragma_table_info('secret')", "PRAGMA as a table");
        refused("DELETE FROM w_customers", "a DELETE");
        refused("UPDATE w_customers SET c2 = 'x'", "an UPDATE");
        refused("INSERT INTO w_customers (_row) VALUES (999)", "an INSERT");
        refused("DROP TABLE w_customers", "a DROP");
        refused("CREATE TABLE t AS SELECT * FROM w_customers", "a CREATE");
        refused("SELECT c2 FROM w_customers; DELETE FROM w_customers", "a second statement");
        refused("SELECT load_extension('x')", "load_extension");
        refused("SELECT readfile('/etc/hostname')", "a function that reads a file");
        refused("SELECT count(*) FROM w_customers", "an aggregate");
        refused("SELECT group_concat(c2) FROM w_customers", "another aggregate");
        refused("SELECT sqlite_version()", "a function that is not on the list");
        refused("SELECT random()", "random");
        refused("WITH RECURSIVE r(n) AS (SELECT 1 UNION ALL SELECT n + 1 FROM r) SELECT n FROM r", "a recursive query");
        refused("", "nothing at all");
        check(scratch.rowCount("w_customers") == 16 && scratch.rowCount("secret") == 1, "nothing was changed by any of it");

        // the limits
        toImportScratch::Limits few;
        few.rows = 5;
        rows = 0;
        problem = scratch.selectRestricted("SELECT c1 FROM w_customers", allowed, few, count);
        check(!problem.isEmpty() && rows == 5, "the row limit", problem);
        toImportScratch::Limits brief;
        brief.milliseconds = 200;
        rows = 0;
        problem = scratch.selectRestricted("SELECT a.c1 FROM w_customers a, w_customers b, w_customers c, w_customers d, w_customers e, w_customers f, w_customers g "
                                           "WHERE a.c1 || b.c1 || c.c1 || d.c1 || e.c1 || f.c1 || g.c1 = 'never'", allowed, brief, count);
        check(!problem.isEmpty() && rows == 0, "the time limit", problem);
        // counting and adding up: only where it is asked for
        {
            QString total;
            toImportScratch::Limits counting = limits;
            counting.aggregates = true;
            problem = scratch.selectRestricted("SELECT COUNT(*), MIN(_row) FROM w_customers", allowed, counting,
                                               [&](const QStringList &, const QList<toImportScratch::Value> &row) { total = row.at(0).value_or(QString()); return true; });
            check(problem.isEmpty() && total == QString::number(scratch.rowCount("w_customers")) && total.toInt() > 0, "aggregates where they are asked for", problem + total);
            problem = scratch.selectRestricted("SELECT COUNT(*) FROM w_customers", allowed, limits,
                                               [&](const QStringList &, const QList<toImportScratch::Value> &) { return true; });
            check(problem.contains("count"), "and refused where they are not", problem);
            problem = scratch.selectRestricted("SELECT COUNT(*) FROM sqlite_master", allowed, counting,
                                               [&](const QStringList &, const QList<toImportScratch::Value> &) { return true; });
            check(!problem.isEmpty(), "counting opens no other table", problem);
        }
        // the callback ends it
        rows = 0;
        problem = scratch.selectRestricted("SELECT c1 FROM w_customers", allowed, limits,
                                           [&](const QStringList &, const QList<toImportScratch::Value> &) { return ++rows < 3; });
        check(problem.isEmpty() && rows == 3, "the reader ends the query", problem);
    }
    check(!QFile::exists(path) && QDir(folder).entryList(QDir::Files).isEmpty(), "closing removes the file and its lock",
          QDir(folder).entryList(QDir::Files).join(","));

    // what a crash leaves is swept: a file whose lock nobody holds
    {
        QFile left(folder + "/import-left-behind.sqlite");
        check(left.open(QIODevice::WriteOnly), "a file for the sweep");
        left.write("rows");
        left.close();
        QFile journal(folder + "/import-left-behind.sqlite-journal");
        check(journal.open(QIODevice::WriteOnly), "a file for the sweep");
        journal.close();
        QFile other(folder + "/keep.txt");
        check(other.open(QIODevice::WriteOnly), "a file for the sweep");
        other.close();
        check(toImportScratch::sweep(folder) == 1 && !left.exists() && !journal.exists() && other.exists(), "sweep removes what was left, and only that",
              QDir(folder).entryList(QDir::Files).join(","));
    }

    printf(Failures ? "%d failed\n" : "ok\n", Failures);
    return Failures ? 1 : 0;
}
