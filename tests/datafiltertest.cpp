// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the conditions the sort and filter dialog of the Data tab writes:
// a value as the type of its column wants it, and what is SQL already left alone.
#include "result/todatafilter.h"

#include <QtCore/QCoreApplication>

#include <iostream>

namespace
{
int failures = 0;

void same(const QString &got, const char *expected)
{
    if (got != QLatin1String(expected))
    {
        std::cout << "FAILED: got " << got.toStdString() << ", expected " << expected << "\n";
        ++failures;
    }
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto c = &toDataFilterDialog::condition;
    same(c("ACCT_ID", "=", "4714448086", "CHAR(10 CHAR)"), "ACCT_ID = '4714448086'");       // digits in a text column are a text
    same(c("VERSION", ">=", "3", "NUMBER(5)"), "VERSION >= 3");
    same(c("VERSION", "=", "abc", "NUMBER(5)"), "VERSION = 'abc'");                           // the database will say what it thinks of it
    same(c("SETUP_DT", "<", "2020-01-31", "DATE"), "SETUP_DT < DATE '2020-01-31'");
    same(c("CRE_DTTM", ">", "2020-01-31 08:30", "TIMESTAMP(6)"), "CRE_DTTM > TIMESTAMP '2020-01-31 08:30:00'");
    same(c("SETUP_DT", ">", "sysdate", "DATE"), "SETUP_DT > sysdate");
    same(c("SETUP_DT", ">", "trunc(sysdate) - 7", "DATE"), "SETUP_DT > 'trunc(sysdate) - 7'"); // an expression is written into the filter by hand
    same(c("SETUP_DT", ">", "to_date('2020', 'YYYY')", "DATE"), "SETUP_DT > to_date('2020', 'YYYY')");
    same(c("DESCR", "LIKE", "Sub%", "VARCHAR2(100)"), "DESCR LIKE 'Sub%'");
    same(c("VERSION", "LIKE", "1%", "NUMBER"), "VERSION LIKE '1%'");
    same(c("DESCR", "=", "O'Brien", "VARCHAR2(100)"), "DESCR = 'O''Brien'");
    same(c("DESCR", "=", "'quoted already'", "VARCHAR2(100)"), "DESCR = 'quoted already'");
    same(c("DESCR", "=", ":b1", "VARCHAR2(100)"), "DESCR = :b1");
    same(c("LANGUAGE_CD", "IN", "ENG, FRA", "CHAR(3)"), "LANGUAGE_CD IN ('ENG', 'FRA')");
    same(c("VERSION", "NOT IN", "1,2", "NUMBER"), "VERSION NOT IN (1, 2)");
    same(c("VERSION", "BETWEEN", "10 and 20", "NUMBER"), "VERSION BETWEEN 10 AND 20");
    same(c("SETUP_DT", "BETWEEN", "2020-01-01, 2020-12-31", "DATE"), "SETUP_DT BETWEEN DATE '2020-01-01' AND DATE '2020-12-31'");
    same(c("DESCRLONG", "IS NULL", "ignored", "VARCHAR2(4000)"), "DESCRLONG IS NULL");
    same(c("Mixed Case", "=", "x", ""), "\"Mixed Case\" = 'x'");
    same(c("AMOUNT", "=", "12.5", ""), "AMOUNT = 12.5");                                       // the type not known: a number looks like one
    same(c("NAME", "=", "KING", ""), "NAME = 'KING'");

    // Filters kept under a name for a table
    QCoreApplication::setOrganizationName("tora-test");
    QCoreApplication::setApplicationName("datafiltertest");
    const QString table = "SCOTT.EMP/test";
    for (const QString &name : toDataFilterDialog::savedNames(table))
        toDataFilterDialog::forget(table, name);
    toDataFilterDialog::keep(table, "Clerks, by pay", "JOB = 'CLERK'", "SAL DESC");
    toDataFilterDialog::keep(table, "dept 10", "DEPTNO = 10", "");
    QString where, orderBy;
    same(toDataFilterDialog::savedNames(table).join("|"), "Clerks, by pay|dept 10");
    same(toDataFilterDialog::saved(table, "Clerks, by pay", where, orderBy) ? where + " / " + orderBy : QString("none"), "JOB = 'CLERK' / SAL DESC");
    same(toDataFilterDialog::saved(table, "nothing", where, orderBy) ? "found" : "none", "none");
    same(toDataFilterDialog::savedNames("SCOTT.DEPT/test").join("|"), "");   // each table has its own
    toDataFilterDialog::forget(table, "Clerks, by pay");
    same(toDataFilterDialog::savedNames(table).join("|"), "dept 10");
    toDataFilterDialog::forget(table, "dept 10");

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "data filter: ok\n";
    return failures ? 1 : 0;
}
