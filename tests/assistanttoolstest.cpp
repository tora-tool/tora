
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

// Checks the tools of the AI assistant without a database and without a
// model: that they are the tools meant to be there, that their statements
// keep to what needs no extra Oracle license and change nothing, and that
// each tool turns what a database would answer into the result it promises.
#include "assistant/toassistanttools.h"
#include "core/tometadataindex.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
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

/** Stands in for the database and the editor: answers each statement with rows set up for it, and notes what was run */
class Fake : public toAssistantContext
{
    public:
        void run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                 int maxRows, std::function<void(const Rows &)> done) override
        {
            ran << QString::fromLatin1(statement.id);
            texts << statementText;
            bound << binds;
            Rows rows = answers.value(QString::fromLatin1(statement.id));
            if (rows.rows.size() > maxRows && maxRows > 0)
            {
                rows.rows = rows.rows.mid(0, maxRows);
                rows.truncated = true;
            }
            done(rows);
        }
        QString currentSchema() const override { return "SCOTT"; }
        QString editorStatement() const override { return editor; }
        bool proposeSql(const QString &sql, const QString &note) override
        {
            proposed = note + "|" + sql;
            return haveEditor;
        }
        QString editorText() const override { return whole; }
        QString editorSelection() const override { return selected; }
        QString connectionLabel() const override { return "scott@testdb"; }
        bool sampleRowsAllowed() const override { return sampleRows; }
        bool hasTransaction() const override { return transaction; }
        const toMetadataIndex *index() const override { return theIndex; }

        void answer(const char *id, const QList<QStringList> &rows)
        {
            Rows r;
            r.rows = rows;
            answers[id] = r;
        }
        void fail(const char *id, const QString &error)
        {
            Rows r;
            r.ok = false;
            r.error = error;
            answers[id] = r;
        }

        QMap<QString, Rows> answers;
        QStringList ran, texts;
        QList<QStringList> bound;
        QString editor, proposed;
        bool sampleRows = false, transaction = false, haveEditor = true;
        QString whole, selected;
        const toMetadataIndex *theIndex = nullptr;
};

QJsonObject call(const char *tool, const QJsonObject &input, Fake &fake)
{
    QJsonObject result;
    bool answered = false;
    const toAssistantTool *found = toAssistantTools::find(tool);
    if (!found)
    {
        check(false, QString("there is a tool %1").arg(tool));
        return result;
    }
    found->run(input, fake, [&](const QJsonObject &r) { result = r; answered = true; });
    check(answered, QString("%1 answers").arg(tool));
    return result;
}
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);

    // The tools are those of the design, no more and no fewer. A tool added
    // has to be added here too, on purpose.
    const QStringList expected = {
        "list_objects", "describe_table", "search_schema", "get_ddl", "describe_routine", "get_source", "find_dependencies", "table_stats",
        "read_editor", "explain_plan", "actual_plan", "top_sql", "sessions_and_locks", "propose_sql", "sample_rows"
    };
    QStringList names, usedStatements;
    for (const toAssistantTool &tool : toAssistantTools::all())
    {
        names << tool.name;
        check(!tool.description.isEmpty(), tool.name + " has a description");
        check(tool.inputSchema.value("type").toString() == "object", tool.name + " has an input schema of type object");
        check(bool(tool.run), tool.name + " can be run");
        for (const QString &id : tool.statements)
        {
            check(toAssistantTools::statement(id) != nullptr, tool.name + " names a statement that exists: " + id);
            usedStatements << id;
        }
    }
    check(names == expected, "the tools are those expected, in their order: " + names.join(' '));
    check(toAssistantTools::find("sample_rows") && !toAssistantTools::find("sample_rows")->enabledByDefault, "sample_rows is off by default");
    check(toAssistantTools::find("run_query") == nullptr, "there is no tool that runs a statement of the model's");

    // The statements: each belongs to a tool; none touches what needs the
    // Diagnostics or Tuning Pack; only those around EXPLAIN PLAN write, and
    // every other one is a query.
    const QRegularExpression licensed("DBA_HIST|AWR|V\\$ACTIVE_SESSION_HISTORY|ASH_|DBMS_WORKLOAD|DBMS_SQLTUNE|DBMS_ADVISOR|"
                                      "DBMS_ADDM|V\\$SQL_MONITOR|DBMS_SQL_MONITOR|DBA_ADVISOR|DBA_SQLSET|DBMS_SPM",
                                      QRegularExpression::CaseInsensitiveOption);
    for (const toAssistantStatement &statement : toAssistantTools::statements())
    {
        const QString id = QString::fromLatin1(statement.id), sql = QString::fromLatin1(statement.sql);
        check(usedStatements.contains(id), "a tool uses the statement " + id);
        check(!licensed.match(sql).hasMatch(), id + " reads nothing that needs the Diagnostics or Tuning Pack");
        const bool query = sql.startsWith("select ", Qt::CaseInsensitive);
        check(statement.writes != query, id + " is a query unless it is marked as writing");
        check(!statement.writes || id.startsWith("plan_"), id + ": only the statements around EXPLAIN PLAN write");
        check(!QRegularExpression("\\b(insert|update|delete|merge|drop|alter|create|truncate|grant)\\b",
                                  QRegularExpression::CaseInsensitiveOption).match(sql).hasMatch(),
              id + " has no statement that changes data or objects");
    }

    // list_objects: names are bound, in upper case, with the current schema and "all" as defaults
    {
        Fake fake;
        fake.answer("objects", { { "EMP", "TABLE", "VALID", "2026-01-02 03:04:05" }, { "V_EMP", "VIEW", "INVALID", "" } });
        const QJsonObject result = call("list_objects", { { "name_like", "%emp" } }, fake);
        check(fake.bound.value(0) == QStringList({ "SCOTT", "%EMP", "%" }), "list_objects binds schema, pattern and type");
        check(fake.texts.value(0) == QString::fromLatin1(toAssistantTools::statement("objects")->sql), "list_objects runs its statement unchanged");
        const QJsonArray objects = result.value("objects").toArray();
        check(objects.size() == 2 && objects[0].toObject().value("name").toString() == "EMP"
              && objects[0].toObject().value("type").toString() == "TABLE", "list_objects names the columns of its rows");
        check(!objects[1].toObject().contains("last_ddl"), "a value that is null is left out");
        check(result.contains("as_of"), "a result says when it was read");
    }
    // describe_table: four parts; a quoted name is taken as written
    {
        Fake fake;
        fake.answer("columns", { { "EMPNO", "NUMBER(4)", "N", "the key" } });
        fake.answer("constraints", { { "EMP_PK", "P", "ENABLED", "EMPNO", "", "", "" } });
        const QJsonObject result = call("describe_table", { { "table", "\"Mixed Case\"" }, { "schema", "hr" } }, fake);
        check(fake.ran == QStringList({ "table_comment", "columns", "constraints", "indexes" }), "describe_table runs its four statements");
        check(fake.bound.value(1) == QStringList({ "HR", "Mixed Case" }), "a name in double quotes is bound as written, another in upper case");
        check(result.value("columns").toArray().size() == 1 && result.contains("keys") && result.contains("indexes"), "describe_table has its parts");
    }
    // a part that fails does not take the others with it
    {
        Fake fake;
        fake.fail("column_statistics", "ORA-00600: internal error");
        fake.answer("table_statistics", { { "14", "5", "40", "2026-01-01 00:00:00", "NO" } });
        const QJsonObject result = call("table_stats", { { "table", "emp" } }, fake);
        check(result.value("table").toArray().size() == 1, "table_stats gives the part that could be read");
        check(result.value("columns_error").toString().contains("ORA-00600"), "and the error of the part that could not");
    }
    // not being allowed to read a V$ view is said plainly
    {
        Fake fake;
        fake.fail("top_sql_elapsed", "ORA-00942: table or view does not exist");
        const QJsonObject result = call("top_sql", {}, fake);
        check(result.value("statements_error").toString().startsWith("not permitted to read V$SQL"), "top_sql says that V$SQL may not be read");
        check(fake.bound.value(0) == QStringList({ "20" }), "top_sql asks for 20 statements by default");
        Fake other;
        call("top_sql", { { "order_by", "buffer_gets" }, { "limit", 500 } }, other);
        check(other.ran == QStringList({ "top_sql_buffer_gets" }) && other.bound.value(0) == QStringList({ "50" }),
              "top_sql picks the statement for the order and caps the limit at 50");
        Fake injected;
        call("top_sql", { { "order_by", "1; drop table emp" } }, injected);
        check(injected.ran == QStringList({ "top_sql_elapsed" }), "an order that is none of the three falls back to elapsed time");
    }
    {
        Fake fake;
        fake.fail("sessions", "ORA-01031: insufficient privileges");
        fake.answer("locks", { { "12", "TX", "6", "0", "1", "65537", "100", "30" } });
        const QJsonObject result = call("sessions_and_locks", {}, fake);
        check(result.value("sessions_error").toString().startsWith("not permitted to read V$SESSION"), "sessions_and_locks says that V$SESSION may not be read");
        check(result.value("locks").toArray().size() == 1, "and still gives the locks");
    }
    {
        Fake fake;
        fake.answer("cursor_plan_last", { { "User has no SELECT privilege on V$SESSION" } });
        check(call("actual_plan", {}, fake).value("error").toString().startsWith("not permitted to read"),
              "actual_plan reads DISPLAY_CURSOR's own message as not permitted");
        Fake withId;
        withId.answer("cursor_plan", { { "SQL_ID abc" }, { "Plan hash value: 1" } });
        const QJsonObject plan = call("actual_plan", { { "sql_id", "abc" } }, withId);
        check(withId.bound.value(0) == QStringList({ "abc" }) && plan.value("plan").toString() == "SQL_ID abc\nPlan hash value: 1",
              "actual_plan binds the SQL ID and joins the lines");
    }
    // explain_plan: the editor's statement, never the model's; its rows are rolled back
    {
        Fake fake;
        fake.editor = "select * from emp;";
        fake.answer("plan_display", { { "Plan hash value: 1" }, { "| TABLE ACCESS FULL | EMP |" } });
        const QJsonObject result = call("explain_plan", { { "sql", "drop table emp" } }, fake);
        check(fake.ran == QStringList({ "plan_explain", "plan_display", "plan_rollback" }),
              "without changes of the user's, explain_plan explains, shows and rolls back: " + fake.ran.join(' '));
        check(fake.texts.value(0).endsWith("for\nselect * from emp") && !fake.texts.join(' ').contains("drop"),
              "it explains the editor's statement without its semicolon, and nothing the model sent");
        check(fake.bound.value(1).size() == 1 && fake.texts.value(0).contains(fake.bound.value(1).value(0)),
              "the plan is read by the statement ID it was written with");
        check(result.value("plan").toString().contains("TABLE ACCESS FULL"), "explain_plan gives the plan");
    }
    {
        Fake fake;
        fake.editor = "select * from emp";
        fake.transaction = true;
        fake.fail("plan_explain", "ORA-00942: table or view does not exist");
        const QJsonObject result = call("explain_plan", {}, fake);
        check(fake.ran == QStringList({ "plan_savepoint", "plan_explain", "plan_rollback_to_savepoint" }),
              "with changes of the user's it rolls back to a savepoint only, also after an error: " + fake.ran.join(' '));
        check(result.value("error").toString().contains("ORA-00942"), "and gives the error");
        Fake empty;
        check(call("explain_plan", {}, empty).contains("error") && empty.ran.isEmpty(), "with nothing in the editor it runs nothing");
    }
    // propose_sql and read_editor do not touch the database
    {
        Fake fake;
        fake.editor = "select 1 from dual";
        check(call("read_editor", {}, fake).value("sql").toString() == "select 1 from dual", "read_editor gives the editor's statement");
        call("propose_sql", { { "sql", "delete from emp" }, { "note", "empties EMP" } }, fake);
        check(fake.proposed == "empties EMP|delete from emp" && fake.ran.isEmpty(), "propose_sql hands the SQL to the editor and runs nothing");
    }
    // sample_rows: only if allowed, and only for a name that is one
    {
        Fake fake;
        check(call("sample_rows", { { "table", "emp" } }, fake).contains("error") && fake.ran.isEmpty(), "sample_rows refuses unless rows are allowed");
        fake.sampleRows = true;
        fake.answer("sample_rows", { { "1", "SMITH" } });
        const QJsonObject result = call("sample_rows", { { "table", "emp" } }, fake);
        check(fake.texts.value(0) == "select * from \"SCOTT\".\"EMP\" where rownum <= 20", "sample_rows reads from the quoted name: " + fake.texts.value(0));
        check(result.value("rows").toArray().size() == 1, "and gives the rows");
        Fake bad;
        bad.sampleRows = true;
        check(call("sample_rows", { { "table", "\"emp\" where 1=1 union select \"x" } }, bad).contains("error") && bad.ran.isEmpty(),
              "a name with a double quote inside is refused and nothing is run");
    }
    check(toAssistantTools::isIdentifier("CI_ACCT") && toAssistantTools::isIdentifier("\"Mixed Case\"")
          && !toAssistantTools::isIdentifier("a b") && !toAssistantTools::isIdentifier("a;b")
          && !toAssistantTools::isIdentifier("\"a\"b\"") && !toAssistantTools::isIdentifier("") && !toAssistantTools::isIdentifier("1a"),
          "isIdentifier tells names from other text");
    // describe_routine needs something to describe
    {
        Fake fake;
        check(call("describe_routine", {}, fake).contains("error"), "describe_routine without package and name is an error");
        call("describe_routine", { { "package", "acct_api" } }, fake);
        check(fake.ran == QStringList({ "arguments" }) && fake.bound.value(0) == QStringList({ "SCOTT", "ACCT_API", "%" }),
              "for a package it asks for all its routines");
        Fake alone;
        call("describe_routine", { { "name", "log_it" } }, alone);
        check(alone.ran == QStringList({ "arguments_alone" }), "for a name alone it asks for the routine that is not in a package");
    }

    // What the user is looking at
    {
        Fake looking;
        QJsonObject seen = call("read_editor", {}, looking);
        check(seen.contains("error") && seen.value("connection").toString() == "scott@testdb", "read_editor without an editor says so, and still names the connection");
        looking.editor = "select * from emp";
        looking.whole = "select 1 from dual;\nselect * from emp;";
        looking.selected = "from emp";
        seen = call("read_editor", {}, looking);
        check(seen.value("sql").toString() == "select * from emp" && seen.value("selection").toString() == "from emp"
              && seen.value("text").toString().startsWith("select 1") && seen.value("current_schema").toString() == "SCOTT" && !seen.contains("error"),
              "read_editor gives statement, selection, text, connection and schema");
        looking.whole = QString(70000, 'x');
        check(call("read_editor", {}, looking).value("text_truncated").toBool(), "a very long text is cut and said to be");
        looking.haveEditor = false;
        check(call("propose_sql", { { "sql", "select 1 from dual" } }, looking).contains("error"), "propose_sql without an editor says so");

        QStringList values;
        const QString bound = toAssistantTools::positionalBinds("select ':1', \":2\" from t where a = :2 and b = :1 and c = :2 and d = to_char(x, 'HH24:MI')",
                                                                { "one", "two" }, values);
        check(bound == "select ':1', \":2\" from t where a = :b1<char[4000],in> and b = :b2<char[4000],in> and c = :b3<char[4000],in> and d = to_char(x, 'HH24:MI')"
              && values == (QStringList { "two", "one", "two" }), "binds are named apart, in the order of their places; quotes are left alone: " + bound);
    }

    // With a local index the catalog tools read from it and ask the database nothing
    {
        QTemporaryDir dir;
        toMetadataIndex index(dir.filePath("index.sqlite"));
        index.begin();
        toMetadataIndex::Object emp;
        emp.name = "EMP";
        emp.type = "TABLE";
        emp.lastDdl = "20261128093000";
        emp.status = "VALID";
        emp.numRows = 14;
        emp.comment = "People employed";
        index.addObject("SCOTT", emp);
        toMetadataIndex::Object pay;
        pay.name = "PAY";
        pay.type = "PACKAGE";
        pay.status = "VALID";
        index.addObject("SCOTT", pay);
        toMetadataIndex::Column empno;
        empno.name = "EMPNO";
        empno.type = "NUMBER(4)";
        empno.nullable = false;
        index.addColumn("SCOTT", "EMP", 1, empno);
        toMetadataIndex::Column boss;
        boss.name = "MGR";
        boss.type = "NUMBER(4)";
        boss.comment = "The manager";
        index.addColumn("SCOTT", "EMP", 2, boss);
        toMetadataIndex::Constraint pk;
        pk.name = "EMP_PK";
        pk.type = 'P';
        pk.columns = QStringList { "EMPNO" };
        index.addConstraint("SCOTT", "EMP", pk);
        toMetadataIndex::Constraint fk;
        fk.name = "EMP_MGR";
        fk.type = 'R';
        fk.columns = QStringList { "MGR" };
        fk.refSchema = "SCOTT";
        fk.refTable = "EMP";
        fk.refColumns = QStringList { "EMPNO" };
        index.addConstraint("SCOTT", "EMP", fk);
        toMetadataIndex::Index ix;
        ix.name = "EMP_PK";
        ix.unique = true;
        ix.columns = QStringList { "EMPNO" };
        index.addIndex("SCOTT", "EMP", ix);
        toCompletionSchema::Routine raise;
        raise.name = "RAISE";
        toCompletionSchema::Parameter amount;
        amount.name = "AMOUNT";
        amount.mode = "IN";
        amount.type = "NUMBER";
        amount.hasDefault = true;
        raise.parameters << amount;
        index.addRoutine("SCOTT", "PAY", 1, raise);
        toCompletionSchema::Routine total;
        total.name = "TOTAL";
        total.returns = "NUMBER";
        index.addRoutine("SCOTT", "PAY", 2, total);
        index.finishSchema("SCOTT");
        index.commit();
        index.setNote("built", "2026-11-28T09:30:00");

        Fake indexed;
        indexed.theIndex = &index;
        QJsonObject result = call("list_objects", { { "name_like", "e%" } }, indexed);
        check(indexed.ran.isEmpty(), "list_objects with an index asks the database nothing");
        check(result.value("source").toString() == "local index" && result.value("as_of").toString() == "2026-11-28T09:30:00",
              "and says where its answer is from and how old it is");
        QJsonObject first = result.value("objects").toArray().at(0).toObject();
        check(result.value("objects").toArray().size() == 1 && first.value("name").toString() == "EMP"
              && first.value("last_ddl").toString() == "2026-11-28 09:30:00" && first.value("comment").toString() == "People employed",
              "list_objects from the index: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)));
        check(call("list_objects", { { "type", "package" } }, indexed).value("objects").toArray().size() == 1, "list_objects from the index by type");

        result = call("describe_table", { { "table", "emp" } }, indexed);
        check(indexed.ran.isEmpty(), "describe_table with an index asks the database nothing");
        check(result.value("table").toArray().at(0).toObject().value("rows_in_statistics").toInt() == 14
              && result.value("columns").toArray().size() == 2
              && result.value("columns").toArray().at(0).toObject().value("nullable").toString() == "N"
              && result.value("columns").toArray().at(1).toObject().value("comment").toString() == "The manager"
              && result.value("keys").toArray().size() == 2
              && result.value("keys").toArray().at(1).toObject().value("references_table").toString() == "EMP"
              && result.value("referenced_by").toArray().size() == 1
              && result.value("indexes").toArray().at(0).toObject().value("uniqueness").toString() == "UNIQUE",
              "describe_table from the index: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)));

        result = call("describe_routine", { { "package", "pay" } }, indexed);
        check(indexed.ran.isEmpty() && result.value("arguments").toArray().size() == 2
              && result.value("arguments").toArray().at(0).toObject().value("has_default").toString() == "Y"
              && result.value("arguments").toArray().at(1).toObject().value("position").toString() == "0",
              "describe_routine from the index: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)));

        result = call("search_schema", { { "words", "manager" } }, indexed);
        check(result.value("matches").toArray().size() == 1
              && result.value("matches").toArray().at(0).toObject().value("table").toString() == "EMP"
              && result.value("matches").toArray().at(0).toObject().value("name").toString() == "MGR", "search_schema finds a column by its comment");
        check(call("search_schema", { { "words", "raise" } }, indexed).value("matches").toArray().at(0).toObject().value("package").toString() == "PAY",
              "search_schema finds a procedure of a package");

        // what the index does not hold is asked of the database
        call("describe_table", { { "table", "dual" } }, indexed);
        check(indexed.ran.contains("columns"), "a table the index does not have is asked of the database");
        indexed.ran.clear();
        call("list_objects", { { "schema", "hr" } }, indexed);
        check(indexed.ran == QStringList({ "objects" }), "a schema that is not indexed is asked of the database");

        Fake none;
        check(call("search_schema", { { "words", "emp" } }, none).value("error").toString().contains("no local index"),
              "search_schema without an index says so");
    }

    std::cout << (failures ? "" : "all checks passed\n");
    return failures ? 1 : 0;
}
