// Checks the local index of a database's structure on a file in a temporary
// directory: what is put in is found again in the shape completion and the
// assistant ask for, search finds names and comments, and a refresh of one
// object leaves the rest alone.
#include "core/tometadataindex.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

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

    const QString name = toMetadataIndex::fileName("123456", "C2MPDB.example.com", "cisadm");
    check(name.endsWith("/index/123456-c2mpdb.example.com-CISADM.sqlite"), "the name of the file: " + name);
    check(toMetadataIndex::fileName("1", "a/b:c", "U\\..").endsWith("/1-a_b_c-U_...sqlite"), "nothing in a name that a file system reads: " + toMetadataIndex::fileName("1", "a/b:c", "U\\.."));

    check(index.deleteFile() && !QFile::exists(file) && !index.isOpen(), "the file is deleted");

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "metadata index: ok\n";
    return failures ? 1 : 0;
}
