// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the statements of the import of table data, for each database
// and each mode, bound and as literals.
#include "core/toimportsql.h"

#include <QtCore/QCoreApplication>

#include <iostream>

using namespace toImport;

namespace
{
int failures = 0;

void same(const QString &got, const QString &want, const char *what)
{
    if (got != want)
    {
        std::cout << "FAILED: " << what << "\n  got    " << qPrintable(got) << "\n  wanted " << qPrintable(want) << "\n";
        ++failures;
    }
}

Converted v(const QString &text)
{
    Converted c;
    c.null = false;
    c.text = text;
    return c;
}

Mapping files(const Table &t)
{
    Mapping m;
    for (int i = 0; i < t.columns.size(); ++i)
    {
        Source s;
        s.kind = Source::File;
        s.column = i;
        m.sources << s;
        m.transforms << Transform();
        m.keys << t.columns.at(i).key;
    }
    return m;
}

void oracle()
{
    Table t;
    t.dialect = Oracle;
    t.schema = "HR";
    t.name = "EMP";
    t.columns << oracleColumn("ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO")
              << oracleColumn("NAME", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO")
              << oracleColumn("HIRED", "DATE", 7, 0, "", "", "", "Y", false, "", "NO")
              << oracleColumn("SEEN", "TIMESTAMP(3)", 11, 0, "", "", "3", "Y", false, "", "NO")
              << oracleColumn("KIND", "VARCHAR2", 1, 1, "B", "", "", "N", true, "", "NO")
              << oracleColumn("NOTE", "CLOB", 4000, 0, "", "", "", "Y", false, "", "NO");
    t.columns[0].key = true;
    const Mapping m = files(t);
    const QList<Converted> row = { v("7"), v("O'Neil"), v("2024-02-29 00:00:00"), v("2024-02-29 13:05:09.250"), Converted(), Converted() };

    {
        // Oracle: many rows as a query of them. A row that takes a column's default, or a text in pieces, goes by itself.
        const Statements insert(t, m, Insert);
        const QList<Converted> plain = { v("7"), v("O'Neil"), v("2024-02-29 00:00:00"), Converted(), v("B"), Converted() };
        same(insert.batchable(plain) && !insert.batchable(row) ? "yes" : "no", "yes", "Oracle: a row that takes a default is sent alone");
        QList<Converted> lengthy = plain;
        lengthy[5] = v(QString(5000, 'x'));
        same(insert.batchable(lengthy) ? "yes" : "no", "no", "Oracle: a text past one bind is sent alone");
        const Statement many = insert.boundBatch({ plain, { v("8"), Converted(), Converted(), Converted(), v("C"), v("note") } });
        same(many.sql.startsWith("INSERT INTO \"HR\".\"EMP\" (\"ID\", \"NAME\", \"HIRED\", \"SEEN\", \"KIND\", \"NOTE\") SELECT x.c1, x.c2, x.c3, x.c4, x.c5, x.c6 FROM (SELECT TO_NUMBER(:b1<char[4000],in>")
             && many.sql.contains(" AS c6 FROM dual UNION ALL SELECT TO_NUMBER(:b5<char[4000],in>") && many.sql.endsWith("FROM dual) x") && many.values.size() == 7 ? QString("yes") : many.sql,
             "yes", "Oracle insert of two rows");
    }
    Statement s = Statements(t, m, Insert).bound(row);
    same(s.sql, "INSERT INTO \"HR\".\"EMP\" (\"ID\", \"NAME\", \"HIRED\", \"SEEN\", \"KIND\", \"NOTE\") VALUES ("
         "TO_NUMBER(:b1<char[4000],in>, '99999999999999999999D99999999999999999999', 'NLS_NUMERIC_CHARACTERS=''.,'''), :b2<char[4000],in>, "
         "TO_DATE(:b3<char[4000],in>, 'YYYY-MM-DD HH24:MI:SS'), TO_TIMESTAMP(:b4<char[4000],in>, 'YYYY-MM-DD HH24:MI:SS.FF'), DEFAULT, NULL)",
         "Oracle insert, bound");
    same(s.values.join("|"), "7|O'Neil|2024-02-29 00:00:00|2024-02-29 13:05:09.250", "Oracle insert, the values");
    same(Statements(t, m, Insert).literal(row),
         "INSERT INTO \"HR\".\"EMP\" (\"ID\", \"NAME\", \"HIRED\", \"SEEN\", \"KIND\", \"NOTE\") VALUES ("
         "7, 'O''Neil', TO_DATE('2024-02-29 00:00:00', 'YYYY-MM-DD HH24:MI:SS'), TO_TIMESTAMP('2024-02-29 13:05:09.250', 'YYYY-MM-DD HH24:MI:SS.FF'), DEFAULT, NULL)",
         "Oracle insert, literal");

    s = Statements(t, m, Update).bound(row);
    same(s.sql, "UPDATE \"HR\".\"EMP\" SET \"NAME\" = :b1<char[4000],in>, \"HIRED\" = TO_DATE(:b2<char[4000],in>, 'YYYY-MM-DD HH24:MI:SS'), "
         "\"SEEN\" = TO_TIMESTAMP(:b3<char[4000],in>, 'YYYY-MM-DD HH24:MI:SS.FF'), \"KIND\" = DEFAULT, \"NOTE\" = NULL "
         "WHERE \"ID\" = TO_NUMBER(:b4<char[4000],in>, '99999999999999999999D99999999999999999999', 'NLS_NUMERIC_CHARACTERS=''.,''')", "Oracle update");
    same(s.values.join("|"), "O'Neil|2024-02-29 00:00:00|2024-02-29 13:05:09.250|7", "Oracle update, the key last");

    same(Statements(t, m, Delete).literal(row), "DELETE FROM \"HR\".\"EMP\" WHERE \"ID\" = 7", "Oracle delete");

    s = Statements(t, m, Merge).bound({ v("7"), v("King"), Converted(), Converted(), Converted(), Converted() });
    same(s.sql, "MERGE INTO \"HR\".\"EMP\" t USING (SELECT TO_NUMBER(:b1<char[4000],in>, '99999999999999999999D99999999999999999999', 'NLS_NUMERIC_CHARACTERS=''.,''') AS \"ID\", "
         ":b2<char[4000],in> AS \"NAME\", NULL AS \"HIRED\", NULL AS \"SEEN\", NULL AS \"NOTE\" FROM dual) s ON (t.\"ID\" = s.\"ID\") "
         "WHEN MATCHED THEN UPDATE SET t.\"NAME\" = s.\"NAME\", t.\"HIRED\" = s.\"HIRED\", t.\"SEEN\" = s.\"SEEN\", t.\"NOTE\" = s.\"NOTE\" "
         "WHEN NOT MATCHED THEN INSERT (\"ID\", \"NAME\", \"HIRED\", \"SEEN\", \"NOTE\") VALUES (s.\"ID\", s.\"NAME\", s.\"HIRED\", s.\"SEEN\", s.\"NOTE\")",
         "Oracle merge: the default column left out");

    // a long text goes in pieces, none of them cutting a character
    const QString longText = QString(999, 'x') + QString::fromUtf8("\xF0\x9F\x98\x80") + QString(1500, 'y');
    QList<Converted> longRow = row;
    longRow[5] = v(longText);
    s = Statements(t, m, Insert).bound(longRow);
    if (!s.sql.contains("TO_CLOB(:b5<char[4000],in>) || TO_CLOB(:b6<char[4000],in>) || TO_CLOB(:b7<char[4000],in>))") || s.values.size() != 7
            || s.values.at(4).size() != 999 || s.values.mid(4).join("") != longText)
    {
        std::cout << "FAILED: a long text in pieces\n  " << qPrintable(s.sql.right(120)) << "\n";
        ++failures;
    }

    Mapping seq = m;
    seq.sources[0].kind = Source::Sequence;
    seq.sources[0].text = "HR.EMP_SEQ";
    seq.sources[2].kind = seq.sources[3].kind = seq.sources[4].kind = seq.sources[5].kind = Source::Nothing;
    same(Statements(t, seq, Insert).literal(row), "INSERT INTO \"HR\".\"EMP\" (\"ID\", \"NAME\") VALUES (\"HR\".\"EMP_SEQ\".NEXTVAL, 'O''Neil')", "Oracle sequence");

    same(Statements(t, m, Insert).emptyTable(false, false), "DELETE FROM \"HR\".\"EMP\"", "delete all");
    same(Statements(t, m, Insert).emptyTable(true, false), "TRUNCATE TABLE \"HR\".\"EMP\" DROP STORAGE", "truncate");
    same(Statements(t, m, Insert).emptyTable(true, true), "TRUNCATE TABLE \"HR\".\"EMP\" REUSE STORAGE", "truncate, reuse storage");
    same(Statements(t, m, Insert).countRows(), "SELECT COUNT(*) FROM \"HR\".\"EMP\"", "count");
}

void mysql()
{
    Table t;
    t.dialect = MySql;
    t.schema = "shop";
    t.name = "it`em";
    t.columns << mysqlColumn("id", "int", "", "10", "0", "", "NO", false, "", "PRI")
              << mysqlColumn("name", "varchar(40)", "40", "", "", "", "YES", false, "", "")
              << mysqlColumn("at", "datetime", "", "", "", "0", "YES", false, "", "");
    const Mapping m = files(t);
    const QList<Converted> row = { v("7"), v("O'Neil"), v("2024-02-29 13:05:09") };
    Statement s = Statements(t, m, Insert).bound(row);
    same(s.sql, "INSERT INTO `shop`.`it``em` (`id`, `name`, `at`) VALUES (:b1<char[4000]>, :b2<char[4000]>, :b3<char[4000]>)", "MySQL insert, bound");
    same(Statements(t, m, Insert).literal(row), "INSERT INTO `shop`.`it``em` (`id`, `name`, `at`) VALUES (7, 'O''Neil', '2024-02-29 13:05:09')", "MySQL insert, literal");
    {
        // many rows in one statement
        const Statement many = Statements(t, m, Insert).boundBatch({ row, { v("8"), Converted(), v("2024-03-01 00:00:00") } });
        same(many.sql, "INSERT INTO `shop`.`it``em` (`id`, `name`, `at`) VALUES (:b1<char[4000]>, :b2<char[4000]>, :b3<char[4000]>), (:b4<char[4000]>, NULL, :b5<char[4000]>)",
             "MySQL insert of two rows");
        same(many.values.join("|"), "7|O'Neil|2024-02-29 13:05:09|8|2024-03-01 00:00:00", "its values in the order of the binds");
        same(Statements(t, m, Insert).batchable(row) && !Statements(t, m, Update).batchable(row) ? "yes" : "no", "yes", "inserts go many to a statement, the other modes row by row");
    }
    // by the ticked key: the row that has it is updated, then the row is inserted where none has it
    same(Statements(t, m, Merge).literal(row),
         "UPDATE `shop`.`it``em` SET `name` = 'O''Neil', `at` = '2024-02-29 13:05:09' WHERE `id` = 7;\n"
         "INSERT INTO `shop`.`it``em` (`id`, `name`, `at`) SELECT 7, 'O''Neil', '2024-02-29 13:05:09' FROM DUAL"
         " WHERE NOT EXISTS (SELECT 1 FROM `shop`.`it``em` WHERE `id` = 7)",
         "MySQL merge");
    {
        const Statement two = Statements(t, m, Merge).bound(row);
        same(two.sql, "UPDATE `shop`.`it``em` SET `name` = :b1<char[4000]>, `at` = :b2<char[4000]> WHERE `id` = :b3<char[4000]>", "MySQL merge, bound: the update");
        same(two.values.join("|"), "O'Neil|2024-02-29 13:05:09|7", "its values");
        same(two.then, "INSERT INTO `shop`.`it``em` (`id`, `name`, `at`) SELECT :b1<char[4000]>, :b2<char[4000]>, :b3<char[4000]> FROM DUAL"
             " WHERE NOT EXISTS (SELECT 1 FROM `shop`.`it``em` WHERE `id` = :b4<char[4000]>)", "MySQL merge, bound: the insert where the key is in no row");
        same(two.thenValues.join("|"), "7|O'Neil|2024-02-29 13:05:09|7", "its values");
        // the key another column than the table's own
        Mapping byName = m;
        byName.keys = { false, true, false };
        same(Statements(t, byName, Merge).bound(row).sql, "UPDATE `shop`.`it``em` SET `id` = :b1<char[4000]>, `at` = :b2<char[4000]> WHERE `name` = :b3<char[4000]>",
             "MySQL merge by a ticked column that is not the table's key");
        // nothing but the key: only the insert
        Mapping onlyKey = m;
        onlyKey.sources[1].kind = Source::Nothing;
        onlyKey.sources[2].kind = Source::Nothing;
        const Statement alone = Statements(t, onlyKey, Merge).bound(row);
        same(alone.sql, "INSERT INTO `shop`.`it``em` (`id`) SELECT :b1<char[4000]> FROM DUAL WHERE NOT EXISTS (SELECT 1 FROM `shop`.`it``em` WHERE `id` = :b2<char[4000]>)",
             "MySQL merge of the key alone");
        same(alone.then, "", "and no second statement");
    }
    same(Statements(t, m, Update).literal(row), "UPDATE `shop`.`it``em` SET `name` = 'O''Neil', `at` = '2024-02-29 13:05:09' WHERE `id` = 7", "MySQL update");
    {
        // BIT stores a text as its bytes: the bound text is made a number first
        Table bits;
        bits.dialect = MySql;
        bits.name = "b";
        bits.columns << mysqlColumn("id", "int", "", "10", "0", "", "NO", false, "", "PRI") << mysqlColumn("flags", "bit(8)", "", "8", "", "", "YES", false, "", "");
        const Mapping all = files(bits);
        same(Statements(bits, all, Insert).bound({ v("1"), v("5") }).sql, "INSERT INTO `b` (`id`, `flags`) VALUES (:b1<char[4000]>, CAST(:b2<char[4000]> AS UNSIGNED))",
             "MySQL insert into a BIT column, bound");
        same(Statements(bits, all, Insert).literal({ v("1"), v("5") }), "INSERT INTO `b` (`id`, `flags`) VALUES (1, 5)", "MySQL insert into a BIT column, literal");
    }
    {
        // YEAR takes a text: the check has given it four digits
        Table years;
        years.dialect = MySql;
        years.name = "y";
        years.columns << mysqlColumn("y", "year", "", "4", "0", "", "NO", false, "", "PRI") << mysqlColumn("flags", "bit(8)", "", "8", "", "", "YES", false, "", "");
        const Mapping all = files(years);
        same(Statements(years, all, Insert).bound({ v("2000"), v("5") }).sql,
             "INSERT INTO `y` (`y`, `flags`) VALUES (:b1<char[4000]>, CAST(:b2<char[4000]> AS UNSIGNED))", "MySQL insert into a YEAR column, bound");
        same(Statements(years, all, Update).bound({ v("0000"), v("5") }).sql,
             "UPDATE `y` SET `flags` = CAST(:b1<char[4000]> AS UNSIGNED) WHERE `y` = :b2<char[4000]>", "MySQL update by a YEAR key, bound");
        same(Statements(years, all, Delete).literal({ v("0000"), v("5") }), "DELETE FROM `y` WHERE `y` = 0000", "MySQL delete by a YEAR key, literal");
    }
    same(Statements(t, m, Insert).emptyTable(true, false), "TRUNCATE TABLE `shop`.`it``em`", "MySQL truncate");
}

// A bind is a VARCHAR2: against a CHAR or NCHAR key it is made a CHAR, of
// the greatest length, where a row is found by it, and nowhere else
void oracleFixed()
{
    Table t;
    t.dialect = Oracle;
    t.name = "CODES";
    t.columns << oracleColumn("CODE", "CHAR", 5, 5, "B", "", "", "N", false, "", "NO")
              << oracleColumn("NCODE", "NCHAR", 10, 5, "C", "", "", "Y", false, "", "NO")
              << oracleColumn("NAME", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO");
    Mapping m = files(t);
    m.keys[0] = true;
    const QList<Converted> row = { v("ABC"), v("XY"), v("New") };
    same(Statements(t, m, Insert).bound(row).sql, "INSERT INTO \"CODES\" (\"CODE\", \"NCODE\", \"NAME\") VALUES (:b1<char[4000],in>, :b2<char[4000],in>, :b3<char[4000],in>)",
         "Oracle insert into CHAR columns: as it was");
    same(Statements(t, m, Update).bound(row).sql,
         "UPDATE \"CODES\" SET \"NCODE\" = :b1<char[4000],in>, \"NAME\" = :b2<char[4000],in> WHERE \"CODE\" = CAST(:b3<char[4000],in> AS CHAR(2000))",
         "Oracle update by a CHAR key");
    same(Statements(t, m, Delete).bound(row).sql, "DELETE FROM \"CODES\" WHERE \"CODE\" = CAST(:b1<char[4000],in> AS CHAR(2000))", "Oracle delete by a CHAR key");
    same(Statements(t, m, Delete).literal(row), "DELETE FROM \"CODES\" WHERE \"CODE\" = 'ABC'", "Oracle delete by a CHAR key, literal: a literal is a CHAR");
    same(Statements(t, m, Merge).bound(row).sql,
         "MERGE INTO \"CODES\" t USING (SELECT :b1<char[4000],in> AS \"CODE\", :b2<char[4000],in> AS \"NCODE\", :b3<char[4000],in> AS \"NAME\" FROM dual) s "
         "ON (t.\"CODE\" = CAST(s.\"CODE\" AS CHAR(2000))) WHEN MATCHED THEN UPDATE SET t.\"NCODE\" = s.\"NCODE\", t.\"NAME\" = s.\"NAME\" "
         "WHEN NOT MATCHED THEN INSERT (\"CODE\", \"NCODE\", \"NAME\") VALUES (s.\"CODE\", s.\"NCODE\", s.\"NAME\")", "Oracle merge by a CHAR key");
    m.keys[0] = false;
    m.keys[1] = true;
    same(Statements(t, m, Delete).bound(row).sql, "DELETE FROM \"CODES\" WHERE \"NCODE\" = CAST(:b1<char[4000],in> AS NCHAR(1000))", "Oracle delete by an NCHAR key");
    m.keys[1] = false;
    m.keys[2] = true;
    same(Statements(t, m, Delete).bound(row).sql, "DELETE FROM \"CODES\" WHERE \"NAME\" = :b1<char[4000],in>", "Oracle delete by a VARCHAR2 key: as it was");
    // the function itself: a text longer than any CHAR column holds is left a bind, and finds no row
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "CHAR(5 CHAR)", ":b", toSqlLiteral::Find, true, QString(2001, 'x')), ":b", "a text past the longest CHAR");
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "CHAR(5 CHAR)", ":b", toSqlLiteral::Find, true, QString(2000, 'x')), "CAST(:b AS CHAR(2000))", "a text of the longest CHAR");
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "NCHAR(5)", ":b", toSqlLiteral::Find, true, QString(1001, 'x')), ":b", "a text past the longest NCHAR");
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "CHAR(5)", ":b", toSqlLiteral::Store, true, "x"), ":b", "a CHAR to store");
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "CHAR(5)", "'x'", toSqlLiteral::Find, false, "x"), "'x'", "a literal to find a CHAR by");
    same(toSqlLiteral::typed(toSqlLiteral::Oracle, "VARCHAR2(5)", ":b", toSqlLiteral::Find, true, "x"), ":b", "a VARCHAR2");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "bit(8)", "'5'", toSqlLiteral::Store, false), "CAST('5' AS UNSIGNED)", "MySQL BIT");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "year(4)", "'0'", toSqlLiteral::Find, false, "0"), "'0000'", "MySQL YEAR, 0 as the grid shows 0000");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "year", "'00'", toSqlLiteral::Store, false, "00"), "'2000'", "MySQL YEAR, 00");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "year", "NULL", toSqlLiteral::Store, false), "NULL", "MySQL YEAR, no value");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "year", "'x'", toSqlLiteral::Store, false, "x"), "'x'", "MySQL YEAR, no year");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "year", ":b", toSqlLiteral::Store, true, "2000"), ":b", "MySQL YEAR, bound");
    // as both servers store a text in a YEAR column
    const QList<QPair<QString, QString>> years { { "0", "2000" }, { "00", "2000" }, { "000", "2000" }, { "0000", "0000" }, { "00000", "2000" }, { "1", "2001" },
        { "01", "2001" }, { "0001", "2001" }, { "69", "2069" }, { "70", "1970" }, { "98", "1998" }, { "098", "1998" }, { "0098", "1998" }, { " 7 ", "2007" },
        { "100", "100" }, { "1998", "1998" }, { "2155", "2155" }, { "", "" }, { "-1", "-1" }, { "5.00", "5.00" }, { "99999999999", "99999999999" } };
    for (const auto &each : years)
        same(toSqlLiteral::year(each.first), each.second, qPrintable("the year " + each.first));
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "bigint(20) unsigned", "'5'", toSqlLiteral::Store, false), "'5'", "MySQL BIGINT");
    same(toSqlLiteral::typed(toSqlLiteral::MySql, "binary(4)", "'5'", toSqlLiteral::Store, false), "'5'", "MySQL BINARY is no BIT");
    same(toSqlLiteral::typed(toSqlLiteral::PostgreSql, "bit(8)", "'5'", toSqlLiteral::Store, false), "'5'", "PostgreSQL: nothing added");
}

void postgres()
{
    Table t;
    t.dialect = PostgreSql;
    t.schema = "public";
    t.name = "Item";
    t.columns << postgresColumn("id", "integer", "b", true, false, "", "", {})
              << postgresColumn("name", "character varying(40)", "b", false, false, "", "", {})
              << postgresColumn("ok", "boolean", "b", false, false, "", "", {});
    t.columns[0].key = true;
    const Mapping m = files(t);
    const QList<Converted> row = { v("7"), v("O'Neil"), v("true") };
    same(Statements(t, m, Insert).bound(row).sql, "INSERT INTO \"public\".\"Item\" (\"id\", \"name\", \"ok\") VALUES (:b1<char[4000]>, :b2<char[4000]>, :b3<char[4000]>)", "PostgreSQL insert, bound");
    same(Statements(t, m, Merge).literal(row),
         "INSERT INTO \"public\".\"Item\" (\"id\", \"name\", \"ok\") VALUES (7, 'O''Neil', TRUE) ON CONFLICT (\"id\") DO UPDATE SET \"name\" = EXCLUDED.\"name\", \"ok\" = EXCLUDED.\"ok\"",
         "PostgreSQL merge");
    Mapping seq = m;
    seq.sources[0].kind = Source::Sequence;
    seq.sources[0].text = "public.item_id_seq";
    same(Statements(t, seq, Insert).literal(row), "INSERT INTO \"public\".\"Item\" (\"id\", \"name\", \"ok\") VALUES (nextval('\"public\".\"item_id_seq\"'), 'O''Neil', TRUE)", "PostgreSQL sequence");
    same(Statements(t, m, Delete).bound(row).sql, "DELETE FROM \"public\".\"Item\" WHERE \"id\" = :b1<char[4000]>", "PostgreSQL delete");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    oracle();
    oracleFixed();
    mysql();
    postgres();
    if (failures)
        std::cout << failures << " checks failed\n";
    return failures ? 1 : 0;
}
