// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the local index of a database's structure on a file in a temporary
// directory: what is put in is found again in the shape completion and the
// assistant ask for, search finds names and comments, and a refresh of one
// object leaves the rest alone.
#include "core/tometadataindexrows.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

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

toMetadataIndex::Object object(const char *name, const char *type, qint64 rows = -1)
{
    toMetadataIndex::Object o;
    o.name = name;
    o.type = type;
    o.lastDdl = "20261128120000";
    o.status = "VALID";
    o.numRows = rows;
    return o;
}

toMetadataIndex::Column column(const char *name, const char *type, bool nullable = true)
{
    toMetadataIndex::Column c;
    c.name = name;
    c.type = type;
    c.nullable = nullable;
    return c;
}

QStringList names(const QList<toMetadataIndex::Hit> &hits)
{
    QStringList result;
    for (const toMetadataIndex::Hit &hit : hits)
        result << (hit.parent.isEmpty() ? hit.name : hit.parent + "." + hit.name) + ":" + hit.kind;
    return result;
}

void fill(toMetadataIndex &index)
{
    check(index.begin(), "begin");
    index.addObject("SCOTT", object("EMP", "TABLE", 14));
    index.addObject("SCOTT", object("DEPT", "TABLE", 4));
    index.addObject("SCOTT", object("EMP_V", "VIEW"));
    index.addObject("SCOTT", object("PAYROLL", "PACKAGE"));
    index.addObject("SCOTT", object("PAYROLL", "PACKAGE BODY"));
    index.addObject("SCOTT", object("Odd,Name", "TABLE"));
    index.addColumn("SCOTT", "EMP", 1, column("EMPNO", "NUMBER(4)", false));
    index.addColumn("SCOTT", "EMP", 2, column("ENAME", "VARCHAR2(10)"));
    index.addColumn("SCOTT", "EMP", 3, column("DEPTNO", "NUMBER(2)"));
    index.addColumn("SCOTT", "DEPT", 1, column("DEPTNO", "NUMBER(2)", false));
    index.addColumn("SCOTT", "DEPT", 2, column("DNAME", "VARCHAR2(14)"));
    index.addColumn("SCOTT", "Odd,Name", 1, column("a,b", "DATE"));
    index.setComment("SCOTT", "EMP", "People employed by the company");
    index.setColumnComment("SCOTT", "EMP", "ENAME", "Family name");

    toMetadataIndex::Constraint pk;
    pk.name = "PK_EMP";
    pk.type = 'P';
    pk.columns = QStringList { "EMPNO" };
    index.addConstraint("SCOTT", "EMP", pk);
    toMetadataIndex::Constraint fk;
    fk.name = "FK_DEPTNO";
    fk.type = 'R';
    fk.columns = QStringList { "DEPTNO" };
    fk.refSchema = "SCOTT";
    fk.refTable = "DEPT";
    fk.refColumns = QStringList { "DEPTNO" };
    index.addConstraint("SCOTT", "EMP", fk);
    toMetadataIndex::Constraint odd;
    odd.name = "ODD_UK";
    odd.type = 'U';
    odd.columns = QStringList { "a,b", "c\"d" };
    index.addConstraint("SCOTT", "Odd,Name", odd);

    toMetadataIndex::Index ix;
    ix.name = "EMP_ENAME";
    ix.columns = QStringList { "ENAME", "DEPTNO" };
    index.addIndex("SCOTT", "EMP", ix);

    toCompletionSchema::Routine raise;
    raise.name = "RAISE_SALARY";
    toCompletionSchema::Parameter p;
    p.name = "P_EMPNO";
    p.mode = "IN";
    p.type = "NUMBER";
    raise.parameters << p;
    p.name = "P_PERCENT";
    p.hasDefault = true;
    raise.parameters << p;
    index.addRoutine("SCOTT", "PAYROLL", 1, raise);
    toCompletionSchema::Routine total;
    total.name = "TOTAL";
    total.returns = "NUMBER";
    index.addRoutine("SCOTT", "PAYROLL", 2, total);
    index.addRoutine("SCOTT", "PAYROLL", 3, total); // an overload

    toMetadataIndex::Synonym synonym;
    synonym.name = "STAFF";
    synonym.targetSchema = "SCOTT";
    synonym.targetName = "EMP";
    index.addSynonym("SCOTT", synonym);
    check(!index.covers("SCOTT"), "a schema is not indexed until it is finished");
    index.finishSchema("SCOTT");
    check(index.commit(), "commit");
}
}

// A write that fails: nothing of the schema is kept and it is not marked as indexed
void failedWrite(const QString &file)
{
    {
        toMetadataIndex made(file);
        check(made.isOpen(), "failed write: the file opens");
    }
    {
        // the table of columns taken away behind the index's back
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "spoil");
        db.setDatabaseName(file);
        check(db.open() && QSqlQuery(db).exec("drop table col"), "failed write: the table of columns is taken away");
        db.close();
    }
    QSqlDatabase::removeDatabase("spoil");
    toMetadataIndex index(file);
    check(index.begin(), "failed write: begin");
    toMetadataIndex::Object object;
    object.name = "EMP";
    object.type = "TABLE";
    index.addObject("HR", object);
    toMetadataIndex::Column column;
    column.name = "EMPNO";
    column.type = "NUMBER";
    index.addColumn("HR", "EMP", 1, column);
    index.finishSchema("HR");
    check(!index.commit(), "failed write: the commit refuses");
    check(!index.failure().isEmpty(), "failed write: the failure is named");
    check(!index.covers("HR") && index.schemas().isEmpty(), "failed write: the schema is not marked as indexed");
    check(index.objects("HR").isEmpty(), "failed write: nothing of the schema was kept");
}

// A write that fails and ends the transaction with it (as a full disk may):
// what comes after it is not written by itself, and a schema indexed before
// stays as it was
// A begin() that fails (here: one is open already, so SQLite refuses a
// second BEGIN): nothing written after it may be kept by itself, and the
// schema indexed before stays as it was
void failedBegin(const QString &file)
{
    {
        toMetadataIndex index(file);
        check(index.begin(), "failed begin: begin");
        toMetadataIndex::Object object;
        object.name = "OLD";
        object.type = "TABLE";
        index.addObject("HR", object);
        index.finishSchema("HR");
        check(index.commit() && index.covers("HR"), "failed begin: a schema is indexed first");
    }
    toMetadataIndex index(file);
    {
        // A deferred BEGIN of SQLite fails when a transaction is open already
        // (or the file is gone, when nothing is written anyway): made to fail
        // so by beginning twice
        check(index.begin(), "failed begin: the first begin");
        check(!index.begin(), "failed begin: a second begin is refused");
    }
    index.removeSchema("HR");
    toMetadataIndex::Object object;
    object.name = "NEW";
    object.type = "TABLE";
    index.addObject("HR", object);
    index.finishSchema("HR");
    check(!index.commit(), "failed begin: the commit refuses: " + index.failure());
    const auto objects = index.objects("HR");
    check(index.covers("HR") && objects.size() == 1 && objects.at(0).name == "OLD",
          QString("failed begin: the schema is as it was before: %1 objects, the first %2").arg(objects.size()).arg(objects.value(0).name));
}

void failedWriteEndsTransaction(const QString &file)
{
    {
        toMetadataIndex index(file);
        check(index.begin(), "ended transaction: begin");
        toMetadataIndex::Object object;
        object.name = "OLD";
        object.type = "TABLE";
        index.addObject("HR", object);
        index.finishSchema("HR");
        check(index.commit() && index.covers("HR"), "ended transaction: a schema is indexed first");
    }
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "spoil2");
        db.setDatabaseName(file);
        check(db.open() && QSqlQuery(db).exec("create trigger spoil before insert on col begin select raise(rollback, 'no room'); end"),
              "ended transaction: a write to the columns is made to fail and end the transaction");
        db.close();
    }
    QSqlDatabase::removeDatabase("spoil2");
    toMetadataIndex index(file);
    check(index.begin(), "ended transaction: begin again");
    index.removeSchema("HR");
    toMetadataIndex::Object object;
    object.name = "NEW";
    object.type = "TABLE";
    index.addObject("HR", object);
    toMetadataIndex::Column column;
    column.name = "C";
    column.type = "NUMBER";
    index.addColumn("HR", "NEW", 1, column);
    index.addObject("HR", object);          // after the failure: must not be written by itself
    index.finishSchema("HR");
    check(!index.commit() && index.failure().contains("no room"), "ended transaction: the commit refuses and names the failure: " + index.failure());
    const auto objects = index.objects("HR");
    check(index.covers("HR") && objects.size() == 1 && objects.at(0).name == "OLD",
          QString("ended transaction: the schema is as it was before: %1 objects, the first %2").arg(objects.size()).arg(objects.value(0).name));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QString file = dir.filePath("sub/index.sqlite");

    {
        toMetadataIndex index(file);
        check(index.isOpen(), "the file opens, its directory made");
        check(index.schemas().isEmpty() && !index.covers("SCOTT"), "new: nothing indexed");
        fill(index);
        index.setNote("built", "now");
    }

    toMetadataIndex index(file);
    check(index.isOpen() && index.note("built") == "now", "opened again, the note is there");
    check(index.schemas() == QStringList { "SCOTT" } && index.covers("SCOTT") && !index.covers("HR"), "SCOTT is indexed");
    check(index.fileSize() > 0, "the file has a size");

    check(index.objects("SCOTT").size() == 6, QString("six objects, got %1").arg(index.objects("SCOTT").size()));
    check(index.objects("SCOTT", { "TABLE" }).size() == 3, "three tables");
    check(index.objects("SCOTT", { "TABLE", "VIEW" }, "EMP%").size() == 2, "EMP%: a table and a view");
    check(index.objects("SCOTT", {}, QString(), 2).size() == 2, "the limit");
    check(index.object("SCOTT", "PAYROLL").size() == 2, "the package and its body");
    check(index.object("SCOTT", "EMP_V").size() == 1 && index.object("SCOTT", "EMP_").isEmpty(), "a name is not a pattern");
    const QList<toMetadataIndex::Object> emp = index.object("SCOTT", "EMP");
    check(emp.size() == 1 && emp[0].numRows == 14 && emp[0].comment.startsWith("People") && emp[0].lastDdl == "20261128120000", "EMP: rows, comment, change");
    check(index.object("SCOTT", "EMP_V").value(0).numRows == -1, "no row count for a view");

    const QList<toMetadataIndex::Column> columns = index.columns("SCOTT", "EMP");
    check(columns.size() == 3 && columns[0].name == "EMPNO" && columns[0].type == "NUMBER(4)" && !columns[0].nullable
          && columns[1].nullable && columns[1].comment == "Family name", "the columns of EMP in order");

    const QList<toMetadataIndex::Constraint> keys = index.constraints("SCOTT", "EMP");
    check(keys.size() == 2 && keys[0].type == 'P' && keys[0].columns == QStringList { "EMPNO" }
          && keys[1].type == 'R' && keys[1].refTable == "DEPT" && keys[1].refColumns == QStringList { "DEPTNO" }, "the keys of EMP, primary first");
    const QList<toMetadataIndex::Constraint> odd = index.constraints("SCOTT", "Odd,Name");
    check(odd.size() == 1 && (odd[0].columns == QStringList { "a,b", "c\"d" }), "column names with separators in them survive");
    const QList<toMetadataIndex::Constraint> pointing = index.referencedBy("SCOTT", "DEPT");
    check(pointing.size() == 1 && pointing[0].refTable == "EMP" && pointing[0].columns == QStringList { "DEPTNO" }, "DEPT is pointed to by EMP");
    const QList<toMetadataIndex::Index> indexes = index.indexes("SCOTT", "EMP");
    check(indexes.size() == 1 && !indexes[0].unique && indexes[0].columns.size() == 2, "the index of EMP");

    const QList<toCompletionSchema::Routine> routines = index.routines("SCOTT", "PAYROLL");
    check(routines.size() == 3 && routines[0].name == "RAISE_SALARY" && routines[0].parameters.size() == 2
          && routines[0].parameters[1].hasDefault && !routines[0].parameters[0].hasDefault && routines[1].returns == "NUMBER",
          "the routines of the package");
    check(index.routines("SCOTT", "PAYROLL", "TOTAL").size() == 2, "both overloads of a name");
    toMetadataIndex::Synonym synonym;
    check(index.synonym("SCOTT", "STAFF", synonym) && synonym.targetName == "EMP" && !index.synonym("SCOTT", "EMP", synonym), "the synonym");
    check(index.commonColumns("SCOTT").isEmpty(), "no common columns in a schema of three tables");

    // search
    check(names(index.search("emp")).value(0) == "EMP:TABLE", "emp: the table first, got " + names(index.search("emp")).join(" "));
    check(names(index.search("emp")).contains("EMP_V:VIEW") && names(index.search("emp")).contains("EMP.EMPNO:COLUMN"), "emp: the view and a column too");
    check(names(index.search("family")) == QStringList { "EMP.ENAME:COLUMN" }, "a word of a column comment: " + names(index.search("family")).join(" "));
    check(names(index.search("company people")) == QStringList { "EMP:TABLE" }, "two words of a table comment");
    check(names(index.search("raise_sal")) == QStringList { "PAYROLL.RAISE_SALARY:PROCEDURE" }, "a routine by the start of its words: " + names(index.search("raise_sal")).join(" "));
    check(names(index.search("total")) == QStringList { "PAYROLL.TOTAL:FUNCTION" }, "overloads are one hit: " + names(index.search("total")).join(" "));
    check(names(index.search("payroll")).count("PAYROLL:PACKAGE") == 1 && !names(index.search("payroll")).contains("PAYROLL:PACKAGE BODY"), "a package is found once");
    check(index.search("\" OR name:emp NEAR(").size() == index.search("or name emp near").size(), "what is typed is words, never an expression");
    check(index.search("  ").isEmpty() && index.search("zzz").isEmpty(), "nothing to find");
    check(index.search("e", 2).size() == 2, "the limit of a search");

    // one object changes
    index.begin();
    index.removeObject("SCOTT", "EMP");
    index.addObject("SCOTT", object("EMP", "TABLE", 15));
    index.addColumn("SCOTT", "EMP", 1, column("EMPNO", "NUMBER(6)", false));
    index.finishSchema("SCOTT");
    index.commit();
    check(index.columns("SCOTT", "EMP").size() == 1 && index.constraints("SCOTT", "EMP").isEmpty() && index.indexes("SCOTT", "EMP").isEmpty(),
          "EMP is replaced with all that hung on it");
    check(index.columns("SCOTT", "DEPT").size() == 2 && index.routines("SCOTT", "PAYROLL").size() == 3, "the rest is as it was");
    check(names(index.search("family")).isEmpty() && names(index.search("empno")) == QStringList { "EMP.EMPNO:COLUMN" }, "search follows");
    index.begin();
    index.removeObject("SCOTT", "PAYROLL");
    index.finishSchema("SCOTT");
    index.commit();
    check(index.object("SCOTT", "PAYROLL").isEmpty() && index.routines("SCOTT", "PAYROLL").isEmpty() && index.search("raise").isEmpty(), "a package goes with its routines");

    // common columns: ten tables, a column in six of them
    index.begin();
    for (int i = 0; i < 10; ++i)
    {
        const QByteArray name = "T" + QByteArray::number(i);
        index.addObject("BIG", object(name.constData(), "TABLE"));
        index.addColumn("BIG", name, 1, column("ID", "NUMBER", false));
        if (i < 6)
            index.addColumn("BIG", name, 2, column("VERSION", "NUMBER"));
        if (i < 5)
            index.addColumn("BIG", name, 3, column("HALF", "NUMBER"));
    }
    index.finishSchema("BIG");
    index.commit();
    check(index.commonColumns("BIG") == (QStringList { "ID", "VERSION" }), "common columns: " + index.commonColumns("BIG").join(","));
    check(index.schemas() == (QStringList { "BIG", "SCOTT" }), "two schemas");
    index.begin();
    index.removeSchema("BIG");
    index.commit();
    check(index.schemas() == QStringList { "SCOTT" } && index.objects("BIG").isEmpty() && index.search("version").isEmpty(), "a schema is taken out whole");

    // two at once: one writes, the other reads what is committed
    {
        toMetadataIndex writer(file);
        writer.begin();
        writer.addObject("SCOTT", object("BONUS", "TABLE"));
        check(index.object("SCOTT", "BONUS").isEmpty(), "what is not committed is not seen");
        writer.commit();
        check(index.object("SCOTT", "BONUS").size() == 1, "what is committed is");
    }

    // the rows of the dictionary, as the indexer's statements return them
    {
        using namespace toMetadataIndexRows;
        toMetadataIndex hr(dir.filePath("hr.sqlite"));
        const Rows objects
        {
            { "JOBS", "TABLE", "20260101000000", "VALID" }, { "JOBS_PK", "INDEX", "20260101000000", "VALID" },
            { "STAFF", "TABLE", "20260101000000", "VALID" }, { "HIRE", "PACKAGE", "20260101000000", "VALID" },
            { "HIRE", "PACKAGE BODY", "20260101000000", "INVALID" }, { "AGE", "FUNCTION", "20260101000000", "VALID" },
            { "PEOPLE", "SYNONYM", "20260101000000", "VALID" },
        };
        hr.begin();
        apply(hr, Objects, "HR", objects);
        apply(hr, NumRows, "HR", { { "JOBS", "19" }, { "STAFF", "" } });
        apply(hr, TabComments, "HR", { { "JOBS", "Kinds of work" } });
        apply(hr, Columns, "HR", { { "JOBS", "JOB_ID", "VARCHAR2(10)", "N" }, { "JOBS", "TITLE", "VARCHAR2(35)", "Y" },
                                   { "STAFF", "ID", "NUMBER", "N" }, { "STAFF", "JOB_ID", "VARCHAR2(10)", "Y" },
                                   { "STAFF", "DEPT", "NUMBER", "Y" } });
        apply(hr, ColComments, "HR", { { "JOBS", "TITLE", "What the job is called" } });
        apply(hr, Keys, "HR", { { "JOBS", "JOBS_PK", "P", "JOB_ID" }, { "STAFF", "STAFF_JOB", "R", "JOB_ID" },
                                { "STAFF", "STAFF_UK", "U", "ID" }, { "STAFF", "STAFF_UK", "U", "DEPT" } });
        apply(hr, KeyRefs, "HR", { { "STAFF", "STAFF_JOB", "HR", "JOBS", "JOB_ID" } });
        apply(hr, Indexes, "HR", { { "JOBS", "JOBS_PK", "UNIQUE", "JOB_ID" }, { "STAFF", "STAFF_IX", "NONUNIQUE", "DEPT" },
                                   { "STAFF", "STAFF_IX", "NONUNIQUE", "JOB_ID" } });
        apply(hr, Routines, "HR",
        {
            { "AGE", "", "1", "0", "", "OUT", "NUMBER", "N" }, { "AGE", "", "1", "1", "BORN", "IN", "DATE", "N" },
            { "HIRE", "ADD", "1", "1", "NAME", "IN", "VARCHAR2", "N" }, { "HIRE", "ADD", "1", "2", "JOB", "IN/OUT", "VARCHAR2", "Y" },
            { "HIRE", "ADD", "2", "1", "ID", "IN", "NUMBER", "N" },
            { "HIRE", "CLOSE", "3", "", "", "", "", "" },   // no arguments, Oracle 18 and later
            { "HIRE", "OPEN", "4", "1", "", "IN", "", "" }, // no arguments, before
        });
        apply(hr, Synonyms, "HR", { { "PEOPLE", "HR", "STAFF", "" } });
        hr.finishSchema("HR");
        hr.commit();

        check(hr.objects("HR").size() == 7 && hr.object("HR", "JOBS").value(0).numRows == 19 && hr.object("HR", "STAFF").value(0).numRows == -1
              && hr.object("HR", "JOBS").value(0).comment == "Kinds of work", "rows: objects, row counts, comment");
        check(hr.columns("HR", "STAFF").size() == 3 && hr.columns("HR", "JOBS").value(1).comment.startsWith("What")
              && !hr.columns("HR", "JOBS").value(0).nullable, "rows: columns");
        const QList<toMetadataIndex::Constraint> staff = hr.constraints("HR", "STAFF");
        check(staff.size() == 2 && staff[0].type == 'U' && staff[0].columns == (QStringList { "ID", "DEPT" })
              && staff[1].type == 'R' && staff[1].refTable == "JOBS" && staff[1].refColumns == QStringList { "JOB_ID" }
              && staff[1].columns == QStringList { "JOB_ID" }, "rows: keys, the foreign key with what it points to");
        check(hr.indexes("HR", "STAFF").size() == 1 && hr.indexes("HR", "STAFF")[0].columns.size() == 2 && hr.indexes("HR", "JOBS")[0].unique, "rows: indexes");
        const QList<toCompletionSchema::Routine> hire = hr.routines("HR", "HIRE");
        check(hire.size() == 4 && hire[0].name == "ADD" && hire[0].parameters.size() == 2 && hire[0].parameters[1].mode == "IN OUT"
              && hire[0].parameters[1].hasDefault && hire[1].parameters.size() == 1 && hire[2].name == "CLOSE" && hire[2].parameters.isEmpty()
              && hire[3].parameters.isEmpty(), "rows: the routines of a package, overloads apart");
        const QList<toCompletionSchema::Routine> age = hr.routines("HR", "", "AGE");
        check(age.size() == 1 && age[0].returns == "NUMBER" && age[0].parameters.size() == 1, "rows: a function that stands for itself");

        check(compare(hr, "HR", objects).none(), "refresh: nothing has changed");
        Rows now = objects;
        now[2][2] = "20260202000000";                                       // STAFF altered
        now[4][3] = "VALID";                                                // the status alone is no change
        now.removeAt(5);                                                    // AGE dropped
        now << QStringList { "NEW_V", "VIEW", "20260202000000", "VALID" };  // a new view
        const Changes changes = compare(hr, "HR", now);
        check(changes.dropped == QStringList { "AGE" } && changes.changed.keys() == (QStringList { "NEW_V", "STAFF" }) && !changes.indexes,
              "refresh: one dropped, one new, one changed: " + changes.dropped.join(",") + " / " + changes.changed.keys().join(","));
        check(changes.changed["STAFF"].contains(Columns) && changes.changed["STAFF"].contains(Indexes) && !changes.changed["STAFF"].contains(Routines),
              "refresh: a table is read again with what hangs on it");
        now = objects;
        now[1][2] = "20260303000000";
        check(compare(hr, "HR", now).indexes && compare(hr, "HR", now).changed.value("JOBS_PK").isEmpty(), "refresh: a changed index has the indexes read again");
        now = objects;
        now[3][2] = "20260303000000";
        check(compare(hr, "HR", now).changed.value("HIRE") == QList<Step> { Routines }, "refresh: a package has its routines read again");
    }

    const QString name = toMetadataIndex::fileName("123456", "FREEPDB1.example.com", "hr");
    check(name.endsWith("/index/123456-freepdb1.example.com-HR.sqlite"), "the name of the file: " + name);
    check(toMetadataIndex::fileName("1", "a/b:c", "U\\..").endsWith("/1-a_b_c-U_...sqlite"), "nothing in a name that a file system reads: " + toMetadataIndex::fileName("1", "a/b:c", "U\\.."));

    {
        const auto of = [](const QString &schema, const QString &login)
        {
            return toMetadataIndex::fileName("7-shop", "db.example.com:5432/shop", schema, login);
        };
        check(of("public", "anna") != of("public", "ben"), "two logins of one database have two files");
        check(of("public", "Anna") != of("public", "anna") && of("public", "a b") != of("public", "a_b")
              && of("a", "b-c") != of("a-b", "c"), "logins and schemas that read alike in a file's name have two files all the same");
        check(of("public", "anna") == of("public", "anna") && of("public", "anna").contains("-anna-") && of("public", "anna").endsWith(".sqlite"),
              "the name is the same each time and names the login: " + of("public", "anna"));
        {
            // long names that differ at their very end: two files, each of
            // a length a file system takes, opened, written and opened again
            const QString base(60, 'n');
            const QString one = QFileInfo(toMetadataIndex::fileName(base + "1", base + "1", base + "1", base + "1")).fileName();
            const QString two = QFileInfo(toMetadataIndex::fileName(base + "1", base + "1", base + "1", base + "2")).fileName();
            check(one != two && one.toUtf8().size() <= 240 && two.toUtf8().size() <= 240,
                  QString("long names keep apart and fit a file system: %1 bytes").arg(one.toUtf8().size()));
            // in a folder deep enough that the usual name would pass the
            // longest path Windows opens
            const QString deep = dir.path() + "/long/" + QString(100, 'd');
            const QStringList paths = {
                toMetadataIndex::fileNameIn(deep, base + "1", base + "1", base + "1", base + "1"),
                toMetadataIndex::fileNameIn(deep, base + "1", base + "1", base + "1", base + "2"),
                toMetadataIndex::fileNameIn(deep, base + "1", base + "1", base + "1"),
                toMetadataIndex::fileNameIn(deep, base + "1", base + "1", base + "2"),
            };
            bool fits = paths.at(0) != paths.at(1) && paths.at(2) != paths.at(3);
            for (const QString &path : paths)
                fits = fits && path.length() <= 250 && QFileInfo(path).absolutePath() == QDir(deep).absolutePath();
            check(fits, QString("in a deep folder the paths fit and keep apart: %1 characters").arg(paths.at(0).length()));
            check(toMetadataIndex::fileNameIn(dir.path(), "1", "s", "u") == dir.path() + "/1-s-U.sqlite",
                  "a path that fits keeps the name it always had: " + toMetadataIndex::fileNameIn(dir.path(), "1", "s", "u"));
            bool kept = true;
            for (const QString &path : paths)
            {
                const QString name = QFileInfo(path).fileName();
                {
                    toMetadataIndex longNamed(path);
                    kept = kept && longNamed.isOpen() && longNamed.belongsTo(name);
                }
                toMetadataIndex again(path);
                kept = kept && again.isOpen() && again.belongsTo(name) && !again.belongsTo("another");
            }
            check(kept, "a file with a long name is opened, named and opened again");
        }
        {
            // a file that refuses the name is nobody's
            const QString path = dir.path() + "/refusing/index.sqlite";
            bool refused = false;
            {
                toMetadataIndex refusing(path);
                QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "refusing");
                db.setDatabaseName(path);
                if (db.open())
                {
                    QSqlQuery trigger(db);
                    refused = trigger.exec("create trigger no_identity before insert on note when new.key = 'identity' begin select raise(abort, 'refused'); end");
                    db.close();
                }
                check(refused && !refusing.belongsTo("one") && !refusing.belongsTo("other") && refusing.note("identity").isEmpty(),
                      "a file that cannot take the identity belongs to none");
            }
            QSqlDatabase::removeDatabase("refusing");
        }
        check(index.belongsTo("one") && index.note("identity") == "one", "a file that names no identity takes the first");
        check(index.belongsTo("one") && !index.belongsTo("other") && index.note("identity") == "one", "and is no other identity's afterwards");
    }

    check(index.deleteFile() && !QFile::exists(file) && !index.isOpen(), "the file is deleted");

    failedWrite(dir.path() + "/failed/index.sqlite");
    failedWriteEndsTransaction(dir.path() + "/ended/index.sqlite");
    failedBegin(dir.path() + "/begin/index.sqlite");

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "metadata index: ok\n";
    return failures ? 1 : 0;
}
