// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Test assistant tool registration, read-only SQL, Oracle pack restrictions and
// result mapping without a database or model.
#include "parsing/toscriptsplit.h"
#include "assistant/toassistanttools.h"
#include "core/tometadataindex.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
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
        QString currentSchema() const override { return kind == MySql ? "shop" : kind == Postgres ? "public" : "SCOTT"; }
        Dialect kind = Oracle;
        Dialect dialect() const override { return kind; }
        QString editorStatement() const override { return editor; }
        QString lastStatement() const override { return last; }
        Placed proposeSql(const QString &sql, const QString &note) override
        {
            proposed = note + "|" + sql;
            return Placed { haveEditor, QString() };
        }
        int lastTimeout = 0;
        void runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done) override
        {
            lastTimeout = timeoutSeconds;
            queries << sql;
            Rows rows = queryAnswer;
            if (rows.rows.size() > maxRows)
            {
                rows.rows = rows.rows.mid(0, maxRows);
                rows.truncated = true;
            }
            done(rows);
        }
        void runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done) override
        {
            asked << QString::number(kind) + "|" + reason + "|" + sql;
            done(consent);
        }
        Situation situation() const override
        {
            Situation now;
            now.connection = "scott@testdb";
            now.user = "SCOTT";
            now.schema = "SCOTT";
            now.type = connectionType;
            Tab tab;
            tab.title = "Untitled";
            tab.current = true;
            tab.lines = 3;
            now.tabs << tab;
            now.selection = selected;
            now.projectFolder = "/home/u/project";
            return now;
        }
        bool openTab(const QString &text) override { whole = text; ++tabsOpened; return true; }
        Placed writeEditor(const QString &text, WriteMode mode) override
        {
            if (!haveEditor)
                return Placed();
            if (mode == ReplaceAll)
                whole = text;
            else if (mode == InsertAtCursor)
                whole += "<cursor>" + text;
            else
                whole.replace(selected, text);
            return Placed { true, QString() };
        }
        QString saveEditor(const QString &path, QString &saved) override
        {
            if (path.contains(".."))
                return "outside the project folder";
            saved = "/home/u/project/" + path;
            return QString();
        }
        void compile(const QString &sql, const Unit &unit, std::function<void(const Compiled &)> done) override
        {
            compiledSql << sql;
            compiledUnits << unit.type + " " + (unit.owner.isEmpty() ? unit.name : unit.owner + "." + unit.name);
            done(compileAnswers.isEmpty() ? Compiled() : compileAnswers.takeFirst());
        }
        void runScript(const QStringList &statements, const QString &reason, std::function<void(const Script &)> done) override
        {
            scripts << reason + "|" + statements.join("\n====\n");
            done(scriptAnswer);
        }
        int connectionType = Development, tabsOpened = 0;
        QStringList compiledSql, compiledUnits, scripts;
        QList<Compiled> compileAnswers;
        Script scriptAnswer;
        QList<GuiAction> guiActions() override { return gui; }
        void triggerAction(const QString &id, const QStringList &runs, bool ask, std::function<void(const Triggered &)> done) override
        {
            triggeredIds << id;
            lastRuns = runs;
            askedFor << ask;
            done(triggerAnswer);
        }
        QList<bool> askedFor;
        Dialog dialog;
        QStringList pressed;
        Dialog readDialog() override
        {
            return dialog;
        }
        QString pressDialogButton(const QString &button) override
        {
            pressed << button;
            return QString();
        }
        Grid readResults(int maxRows, const QString &) override
        {
            Grid shown = grid;
            if (shown.rows.size() > maxRows)
            {
                shown.rows = shown.rows.mid(0, maxRows);
                shown.more = true;
            }
            return shown;
        }
        QString exportNotes;
        QString exportResults(const QString &format, const QString &path, QString &saved, QString &notes, QString &partial) override
        {
            exported << format + ":" + path;
            saved = "/home/u/project/" + path;
            notes = exportNotes;
            return QString();
        }
        QStringList pictured;
        QString screenshot(const QString &what, const QString &path, QString &saved, int &width, int &height) override
        {
            pictured << what + ":" + path;
            saved = "/home/u/project/" + path;
            width = 1200;
            height = 800;
            return QString();
        }
        QList<GuiAction> gui;
        QStringList triggeredIds, exported, lastRuns;
        Triggered triggerAnswer;
        Grid grid;
        IndexStatus indexStatus() const override { return indexState; }
        void refreshIndex(bool full, std::function<void(const QString &, bool)> done) override
        {
            refreshed << (full ? "full" : "changes");
            done("Local index checked.", true);
        }
        void addIndexSchema(const QString &schema, std::function<void(const QString &, bool)> done) override
        {
            refreshed << "add " + schema;
            done("Local index checked: SCOTT, " + schema + ".", true);
        }
        IndexStatus indexState;
        QStringList refreshed;
        QStringList queries, asked;
        // the statements sent as a plan's are: where nothing can be changed
        QStringList plans;
        void runPlan(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                     int maxRows, std::function<void(const Rows &)> done) override
        {
            plans << QString::fromLatin1(statement.id);
            run(statement, statementText, binds, maxRows, std::move(done));
        }
        Rows queryAnswer;
        Outcome consent;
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
        QString editor, proposed, last;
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
    // a tool may answer a moment later, from the event loop
    QElapsedTimer waited;
    waited.start();
    while (!answered && waited.elapsed() < 2000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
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
        "get_context", "list_objects", "describe_table", "search_schema", "find_columns", "list_actions", "trigger_action", "list_controls", "set_control", "debugger_state", "debugger_breakpoint", "read_panel", "read_dialog", "answer_dialog", "read_results", "export_results", "edit_grid_row", "screenshot", "generate_ddl", "index_status", "refresh_index", "add_schema_to_index", "get_ddl", "describe_routine", "get_source", "find_dependencies", "table_stats",
        "read_editor", "explain_plan", "actual_plan", "top_sql", "sessions_and_locks", "running_statement", "run_query", "execute_statement", "open_tab", "end_session", "open_file", "write_editor", "save_editor_to_file", "compile_object", "run_script", "sample_rows",
        "import_begin", "import_add_file", "import_set_block", "import_profile", "import_test_step", "import_propose", "import_pending", "import_apply", "import_query", "import_set_target", "import_load", "import_loaded_rows", "import_save", "import_save_copy"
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
            check(toAssistantTools::statement(id) || toAssistantTools::statement(id, toAssistantContext::MySql)
                  || toAssistantTools::statement(id, toAssistantContext::Postgres),
                  tool.name + " names a statement that exists: " + id);
            usedStatements << id;
        }
    }
    check(names == expected, "the tools are those expected, in their order: " + names.join(' '));
    for (const toAssistantTool &tool : toAssistantTools::all())
        check(tool.enabledByDefault, tool.name + " is offered: nothing in TOra switches a tool on");
    // MariaDB: its own statement where it differs, MySQL's where it does not
    {
        const toAssistantStatement *indexes = toAssistantTools::statement("indexes", toAssistantContext::MySql, true);
        const toAssistantStatement *columns = toAssistantTools::statement("columns", toAssistantContext::MySql, true);
        check(indexes && QString::fromLatin1(indexes->sql).contains("ignored") && !QString::fromLatin1(indexes->sql).contains("is_visible"),
              "MariaDB: indexes read IGNORED, not IS_VISIBLE");
        check(columns == toAssistantTools::statement("columns", toAssistantContext::MySql), "MariaDB: columns as MySQL reads them");
        check(QString::fromLatin1(toAssistantTools::statement("sessions", toAssistantContext::MySql, true)->sql)
              .contains("information_schema.processlist"), "MariaDB: sessions from information_schema");
    }
    // The tools that take SQL the agent wrote are these and no others: each has its guard, tested below
    // (import_query: SQLite's own authorizer keeps it to reading the work copy; tests importscratch and the smoke test)
    const QStringList takeSql { "run_query", "execute_statement", "compile_object", "run_script", "write_editor", "open_tab", "import_query" };
    for (const toAssistantTool &tool : toAssistantTools::all())
    {
        check(takeSql.contains(tool.name) == (tool.inputSchema.value("properties").toObject().contains("sql")
                                              || tool.inputSchema.value("properties").toObject().contains("script")),
              tool.name + ": takes SQL of the agent's only if it is one of the tools known to");
        check(tool.description.contains("WHEN:") && tool.description.contains("NEXT:"), tool.name + " says when to use it and what comes next");
    }
    // What each tool does to the world, for the agent's own modes of asking
    for (const toAssistantTool &tool : toAssistantTools::all())
    {
        const bool changes = tool.name == "execute_statement" || tool.name == "run_script" || tool.name == "compile_object"
                             || tool.name == "trigger_action" || tool.name == "import_load" || tool.name == "end_session"
                             || tool.name == "edit_grid_row";
        const bool writes = tool.name == "write_editor" || tool.name == "open_tab" || tool.name == "open_file" || tool.name == "save_editor_to_file"
                            || tool.name == "add_schema_to_index" || tool.name == "export_results" || tool.name == "import_save"
                            || tool.name == "import_save_copy";
        check(tool.effect == (changes ? toAssistantTool::Changes : writes ? toAssistantTool::Writes : toAssistantTool::Reads),
              tool.name + " is marked for what it does: reads, writes the editor or a file, or changes the database");
    }
    // The briefing is made from the registry: a tool added shows up in it
    const QString briefing = toAssistantTools::briefing();
    for (const toAssistantTool &tool : toAssistantTools::all())
        check(briefing.contains("- " + tool.name + ": "), "the briefing lists " + tool.name);
    check(briefing.contains("compile_object -> read the errors") && briefing.contains("never commit", Qt::CaseInsensitive)
          && briefing.contains("not into the chat") && briefing.contains("local index"), "the briefing has the loop and the rules");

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
        // (a query may start with a function of its own: "with function ... select")
        const bool query = sql.startsWith("select ", Qt::CaseInsensitive) || sql.startsWith("with ", Qt::CaseInsensitive);
        check(statement.writes != query, id + " is a query unless it is marked as writing");
        check(!statement.writes || id.startsWith("plan_"), id + ": only the statements around EXPLAIN PLAN write");
        check(!QRegularExpression("\\b(insert|update|delete|merge|drop|alter|create|truncate|grant)\\b",
                                  QRegularExpression::CaseInsensitiveOption).match(QString(sql).remove(QRegularExpression("'[^']*'"))).hasMatch(),
              id + " has no statement that changes data or objects (text in quotes aside)");
    }

    // MySQL: statements of its own, one for each id a tool runs; each a
    // query that changes nothing; each used by a tool
    for (const toAssistantStatement &statement : toAssistantTools::statements(toAssistantContext::MySql))
    {
        const QString id = QString::fromLatin1(statement.id), sql = QString::fromLatin1(statement.sql);
        check(usedStatements.contains(id), "a tool uses the MySQL statement " + id);
        check(QRegularExpression("^(select|show|explain)\\b", QRegularExpression::CaseInsensitiveOption).match(sql).hasMatch() && !statement.writes,
              "MySQL: " + id + " only reads");
        check(!QRegularExpression("\\b(insert|update|delete|replace|drop|alter|create|truncate|grant)\\b",
                                  QRegularExpression::CaseInsensitiveOption).match(QString(sql).remove(QRegularExpression("'[^']*'"))).hasMatch()
              || id == "show_create", "MySQL: " + id + " has no statement that changes data or objects");
        check(!sql.contains("<char"), "MySQL: " + id + " has plain positional binds");
    }
    // PostgreSQL: the same; its binds are plain positional ones too, and
    // none has a cast written "::" (the binds are read by a lexer that
    // takes ":name" for one)
    for (const toAssistantStatement &statement : toAssistantTools::statements(toAssistantContext::Postgres))
    {
        const QString id = QString::fromLatin1(statement.id), sql = QString::fromLatin1(statement.sql);
        check(usedStatements.contains(id), "a tool uses the PostgreSQL statement " + id);
        check(QRegularExpression("^(select|explain|with)\\b", QRegularExpression::CaseInsensitiveOption).match(sql).hasMatch() && !statement.writes,
              "PostgreSQL: " + id + " only reads");
        check(!QRegularExpression("\\b(insert|update|delete|drop|alter|truncate|grant)\\b",
                                  QRegularExpression::CaseInsensitiveOption).match(QString(sql).remove(QRegularExpression("'[^']*'"))).hasMatch(),
              "PostgreSQL: " + id + " has no statement that changes data or objects");
        check(!sql.contains("<char") && !sql.contains("::"), "PostgreSQL: " + id + " has plain positional binds and no :: cast");
    }
    for (const char *id : { "objects", "columns", "table_comment", "constraints", "indexes", "arguments_alone", "uses", "used_by",
                            "table_statistics", "column_statistics", "index_statistics", "top_sql_elapsed", "sessions", "locks",
                            "sample_rows", "plan_text", "ddl" })
        check(toAssistantTools::statement(id, toAssistantContext::Postgres), QString("PostgreSQL has the statement ") + id);
    // PostgreSQL: names fold to lower case outside double quotes; DDL and
    // source from the catalog; what is Oracle's alone is refused
    {
        Fake fake;
        fake.kind = toAssistantContext::Postgres;
        fake.answer("columns", { { "id", "integer", "N", "", "", "GENERATED ALWAYS AS IDENTITY" } });
        call("describe_table", { { "table", "Orders" } }, fake);
        check(fake.bound.value(1) == QStringList({ "public", "orders" }), "PostgreSQL: a name is bound in lower case, in the current schema");
        Fake quoted;
        quoted.kind = toAssistantContext::Postgres;
        call("describe_table", { { "table", "\"Order Items\"" }, { "schema", "Shop" } }, quoted);
        check(quoted.bound.value(1) == QStringList({ "shop", "Order Items" }), "PostgreSQL: a name in double quotes keeps its case");
        Fake ddl;
        ddl.kind = toAssistantContext::Postgres;
        ddl.answer("ddl", { { "CREATE OR REPLACE FUNCTION public.f()\n RETURNS integer\nAS $$select 1$$;" } });
        QJsonObject result = call("get_ddl", { { "type", "function" }, { "name", "F" } }, ddl);
        check(ddl.bound.value(0) == QStringList({ "FUNCTION", "public", "f" })
              && result.value("ddl").toArray().at(0).toObject().value("ddl").toString().startsWith("CREATE OR REPLACE FUNCTION"),
              "PostgreSQL: get_ddl binds the kind, schema and name");
        result = call("get_source", { { "type", "FUNCTION" }, { "name", "f" } }, ddl);
        check(result.value("source").toArray().size() == 3, "PostgreSQL: the source is the CREATE statement in lines");
        result = call("get_ddl", { { "type", "materialized_view" }, { "name", "mv" } }, ddl);
        check(ddl.bound.last().value(0) == "MATERIALIZED VIEW", "PostgreSQL: MATERIALIZED_VIEW is MATERIALIZED VIEW");
        result = call("get_ddl", { { "type", "PACKAGE" }, { "name", "p" } }, ddl);
        check(result.value("ddl_error").toString().contains("no packages"), "PostgreSQL: a package is refused");
        Fake refused;
        refused.kind = toAssistantContext::Postgres;
        check(call("compile_object", { { "sql", "create function f() returns int language sql as 'select 1'" } }, refused)
              .value("error").toString().contains("execute_statement"), "PostgreSQL: compile_object is refused, pointing at execute_statement");
        check(call("actual_plan", {}, refused).value("error").toString().contains("EXPLAIN (ANALYZE"), "PostgreSQL: actual_plan points at EXPLAIN ANALYZE");
        check(call("describe_routine", { { "package", "pkg" } }, refused).value("error").toString().contains("no packages"), "PostgreSQL: no packages");
        check(refused.ran.isEmpty(), "PostgreSQL: nothing ran for them");
        call("sessions_and_locks", {}, refused);
        check(refused.ran == QStringList({ "sessions", "locks" }), "PostgreSQL: sessions and locks");
        Fake plan;
        plan.kind = toAssistantContext::Postgres;
        plan.editor = "select * from t where id = 1;";
        plan.answer("plan_text", { { "Seq Scan on t  (cost=0.00..1.02 rows=1 width=4)" }, { "  Filter: (id = 1)" } });
        result = call("explain_plan", {}, plan);
        check(plan.texts.value(0) == "explain (analyze false)\nselect * from t where id = 1"
              && result.value("plan").toString() == "Seq Scan on t  (cost=0.00..1.02 rows=1 width=4)\n  Filter: (id = 1)",
              "PostgreSQL: explain_plan gives EXPLAIN's text and rolls nothing back");
        Fake query;
        query.kind = toAssistantContext::Postgres;
        call("run_query", { { "sql", "show search_path" } }, query);
        call("run_query", { { "sql", "explain (analyze, buffers) select * from t" } }, query);
        call("run_query", { { "sql", "values (1), (2)" } }, query);
        check(query.queries.size() == 3, "PostgreSQL: SHOW, EXPLAIN and VALUES are queries");
        // what no transaction holds back is not sent, and the agent is told where to go with it
        {
            using toAssistantTools::actsOutside;
            check(actsOutside("select pg_terminate_backend(12)") == "pg_terminate_backend"
                  && actsOutside("select PG_Reload_Conf ()") == "pg_reload_conf"
                  && actsOutside("select pg_catalog . \"pg_cancel_backend\" (1)") == "pg_cancel_backend"
                  && actsOutside("with x as (select pg_stat_reset_shared('io')) select * from x") == "pg_stat_reset_shared"
                  && actsOutside("select * from dblink('a', 'delete from t') as t(n int)") == "dblink"
                  && !actsOutside("select U&\"pg\\005fterminate\\005fbackend\"(12)").isEmpty(), "PostgreSQL: functions that act outside the transaction are found");
            check(actsOutside("select ts_rewrite('a'::tsquery, 'select pg_terminate_backend(12)::text::tsquery, ''b''::tsquery')") == "ts_rewrite"
                  && actsOutside("select * from connectby('t', 'id', 'up', '1', 0) as c(id int, up int, level int)") == "connectby"
                  && actsOutside("select * from crosstab2('select 1, 2, 3')") == "crosstab2",
                  "PostgreSQL: a function that runs SQL given as a text is found");
            check(actsOutside("select pg_advisory_lock(7)") == "pg_advisory_lock" && actsOutside("select pg_try_advisory_lock_shared(7)") == "pg_try_advisory_lock_shared"
                  && actsOutside("select pg_advisory_xact_lock(7)").isEmpty() && actsOutside("select pg_advisory_unlock(7)").isEmpty(),
                  "PostgreSQL: a lock of the session is found, one of the transaction is not");
            check(actsOutside("select 'pg_terminate_backend(12)', $$pg_reload_conf()$$ -- pg_cancel_backend(1)").isEmpty()
                  && actsOutside("select pg_terminate_backend from t").isEmpty() && actsOutside("select \"PG_RELOAD_CONF\"()").isEmpty()
                  && actsOutside("select count(*), now(), pg_backend_pid() from pg_stat_activity").isEmpty(), "and their names in texts, comments and columns are not");
            Fake ends;
            ends.kind = toAssistantContext::Postgres;
            const QString said = call("run_query", { { "sql", "select pg_terminate_backend(12)" } }, ends).value("error").toString();
            check(ends.queries.isEmpty() && said.contains("pg_terminate_backend") && said.contains("end_session") && said.contains("open_tab"),
                  "run_query does not send one: " + said);
            Fake stopped;
            stopped.queryAnswer.ok = false;
            stopped.queryAnswer.error = "ORA-00034: cannot COMMIT in current PL/SQL session\nORA-06512: at \"SCOTT.F\", line 3";
            QString why = call("run_query", { { "sql", "select f from dual" } }, stopped).value("error").toString();
            check(why.contains("transaction of its own") && why.contains("open_tab"), "Oracle: a function that commits is told in plain words: " + why);
            stopped.queryAnswer.error += "\nORA-06512: at \"SYS.DBMS_METADATA\", line 9739";
            why = call("run_query", { { "sql", "select dbms_metadata.get_ddl('TABLE', 'EMP') from dual" } }, stopped).value("error").toString();
            check(why.contains("get_ddl"), "and for DBMS_METADATA the tool that does it is named: " + why);
            stopped.queryAnswer.error = "ORA-01466: unable to read data - table definition has changed";
            why = call("run_query", { { "sql", "select * from emp" } }, stopped).value("error").toString();
            check(why.contains("a moment ago"), "and a table too new for a read-only transaction: " + why);
        }
        using namespace toAssistantTools;
        const auto pg = toAssistantContext::Postgres;
        check(classify("begin", pg) == Transaction && classify("start transaction", pg) == Transaction && classify("end", pg) == Transaction
              && classify("abort", pg) == Transaction && classify("do $$ begin perform 1; end $$", pg) == Block
              && classify("call p(1)", pg) == Block && classify("copy t from stdin", pg) == Change
              && classify("table t", pg) == Query, "PostgreSQL: its statements are classified");
        check(classify("explain (analyze, format json) delete from t where 1 = 0", pg) == Change
              && classify("explain analyze update t set a = 1", pg) == Change && classify("explain analyze insert into t values (1)", pg) == Change
              && classify("explain (analyze, buffers) select 1", pg) == Query && classify("explain analyze select 1", pg) == Query
              && classify("explain delete from t", pg) == Query && classify("explain (format json) update t set a = 1", pg) == Query,
              "PostgreSQL: EXPLAIN ANALYZE of a statement that writes is that statement; without ANALYZE, or of a query, it reads");
        {
            const auto my = toAssistantContext::MySql;
            check(classify("analyze format=json select 1", my) == Query && classify("ANALYZE FORMAT = JSON with a as (select 1) select * from a", my) == Query
                  && classify("analyze select 1", my) == Query && classify("analyze format=json delete from t where 1 = 0", my) != Query
                  && classify("analyze format=json update t set a = 1", my) != Query && classify("analyze delete from t", my) != Query
                  && classify("analyze table t", my) != Query, "MariaDB: ANALYZE of a query is a query, of anything else is not");
            check(classify("explain analyze delete from t where 1 = 0", my) == Change
                  && classify("explain analyze format=tree delete from t", my) == Change
                  && classify("explain analyze select 1", my) == Query && classify("explain format=tree delete from t", my) == Query,
                  "MySQL: EXPLAIN ANALYZE of a statement that writes is that statement");
        }
        check(!commitsAtOnce("create table t (a int)", pg) && !commitsAtOnce("set search_path to x", pg) && !commitsAtOnce("lock table t", pg)
              && !commitsAtOnce("comment on table t is 'x'", pg) && !commitsAtOnce("reindex table t", pg) && !commitsAtOnce("truncate t", pg),
              "PostgreSQL: DDL joins the transaction, as a setting or a lock does");
        check(!commitsAtOnce("analyze employees", pg) && !commitsAtOnce("insert into t values (1)", pg)
              && commitsAtOnce("vacuum t", pg) && commitsAtOnce("alter system set work_mem = '8MB'", pg) && commitsAtOnce("create database d", pg)
              && commitsAtOnce("create index concurrently i on t (a)", pg) && commitsAtOnce("reindex table concurrently t", pg),
              "PostgreSQL: what runs only outside a transaction cannot be rolled back");
        check(definitionWaits("create table t (a int)", pg) && definitionWaits("drop table t", pg) && definitionWaits("grant select on t to r", pg)
              && !definitionWaits("vacuum t", pg) && !definitionWaits("create database d", pg) && !definitionWaits("set search_path to x", pg)
              && !definitionWaits("insert into t values (1)", pg) && !definitionWaits("create table t (a int)", toAssistantContext::Oracle)
              && !definitionWaits("create table t (a int)", toAssistantContext::MySql),
              "PostgreSQL alone: DDL waits for the user's commit");
        QStringList statements;
        check(executionRefused("create or replace function f() returns int language sql as 'select 1';", statements, pg).contains("execute_statement"),
              "PostgreSQL: code in the editor points at execute_statement, not compile_object");
        const QStringList cut = splitScript("set search_path to hr;\ncreate function f() returns int language plpgsql as $$\n"
                                            "begin return 1; end; $$;\n\\d f\nselect f();\n", pg);
        check(cut.size() == 3 && cut[0] == "set search_path to hr" && cut[1].endsWith("end; $$") && cut[2] == "select f()",
              "PostgreSQL: a script is cut by psql's rules, SET and the body in dollar quotes included: " + cut.join(" | "));
        check(classify("create function f() returns int language plpgsql as $$ begin return 1; end; $$", pg) == Definition
              && classify("declare c cursor for select 1", pg) == Definition,
              "PostgreSQL: a body in dollar quotes is one statement, DECLARE a cursor");
    }
    // MySQL: names keep their case, backticks are taken off; the MySQL statements run
    {
        Fake fake;
        fake.kind = toAssistantContext::MySql;
        fake.answer("columns", { { "id", "int", "N", "", "", "auto_increment" } });
        const QJsonObject result = call("describe_table", { { "table", "Orders" } }, fake);
        check(fake.bound.value(1) == QStringList({ "shop", "Orders" }), "MySQL: a name is bound as written, in the current schema");
        check(fake.texts.value(1) == QString::fromLatin1(toAssistantTools::statement("columns", toAssistantContext::MySql)->sql),
              "MySQL: describe_table runs the MySQL statement");
        check(result.value("columns").toArray().at(0).toObject().value("extra").toString() == "auto_increment",
              "MySQL: columns carry what MySQL has more");
        Fake quoted;
        quoted.kind = toAssistantContext::MySql;
        call("describe_table", { { "table", "`my ``odd`` table`" }, { "schema", "Shop" } }, quoted);
        check(quoted.bound.value(1) == QStringList({ "Shop", "my `odd` table" }), "MySQL: a name in backticks is bound without them");
    }
    // MySQL: DDL and source from SHOW CREATE, with the names quoted
    {
        Fake fake;
        fake.kind = toAssistantContext::MySql;
        fake.answer("show_create", { { "p", "STRICT_TRANS_TABLES", "CREATE PROCEDURE `p`()\nBEGIN\n  SELECT 1;\nEND", "utf8mb4" } });
        QJsonObject result = call("get_ddl", { { "type", "procedure" }, { "name", "p" } }, fake);
        check(fake.texts.value(0) == "show create PROCEDURE `shop`.`p`", "MySQL: get_ddl runs SHOW CREATE with the names in backticks");
        check(result.value("ddl").toArray().at(0).toObject().value("ddl").toString().startsWith("CREATE PROCEDURE"),
              "MySQL: the DDL of a routine is its third column");
        result = call("get_source", { { "type", "PROCEDURE" }, { "name", "p" } }, fake);
        check(result.value("source").toArray().size() == 4
              && result.value("source").toArray().at(2).toObject().value("text").toString() == "  SELECT 1;", "MySQL: the source is the CREATE statement in lines");
        result = call("get_ddl", { { "type", "PACKAGE" }, { "name", "p" } }, fake);
        check(result.value("ddl_error").toString().contains("TABLE, VIEW"), "MySQL: a kind MySQL does not have is refused with the kinds it has");
        fake.answer("show_create", { { "t", "CREATE TABLE `t` (\n  `id` int\n)" } });
        result = call("generate_ddl", { { "objects", QJsonArray { "TABLE t", "TABLE other.u" } } }, fake);
        check(fake.texts.last() == "show create TABLE `other`.`u`" && result.value("ddl").toArray().size() == 2
              && result.value("ddl").toArray().at(0).toObject().value("ddl").toString().startsWith("CREATE TABLE"), "MySQL: generate_ddl too");
    }
    // MySQL: the plan from EXPLAIN FORMAT=TREE; the traditional table where that is refused
    {
        Fake fake;
        fake.kind = toAssistantContext::MySql;
        fake.editor = "select * from t where id = 1;";
        fake.answer("plan_tree", { { "-> Rows fetched before execution  (cost=0..0 rows=1)" } });
        QJsonObject result = call("explain_plan", {}, fake);
        check(fake.texts.value(0) == "explain format=tree\nselect * from t where id = 1" && result.value("plan").toString().startsWith("->"),
              "MySQL: explain_plan gives EXPLAIN FORMAT=TREE and rolls nothing back");
        Fake older;
        older.kind = toAssistantContext::MySql;
        older.editor = "update t set a = 1";
        older.fail("plan_tree", "This version of MySQL doesn't yet support 'EXPLAIN FORMAT=TREE'");
        toAssistantContext::Rows table;
        table.columns = QStringList { "id", "select_type", "table", "type" };
        table.rows = { { "1", "UPDATE", "t", "ALL" } };
        older.answers["plan_traditional"] = table;
        result = call("explain_plan", {}, older);
        check(older.ran == QStringList({ "plan_tree", "plan_traditional" })
              && result.value("plan").toArray().at(0).toObject().value("type").toString() == "ALL", "MySQL: else the traditional plan");
    }
    // explain_plan: several statements in the selection are refused before anything is sent, and what is sent goes as one
    for (const toAssistantContext::Dialect dialect : { toAssistantContext::Oracle, toAssistantContext::MySql, toAssistantContext::Postgres })
    {
        for (const QString &sql : { QString("select 1; drop table t"), QString("select a from t;\ndelete from t;"), QString("analyze delete from t; commit") })
        {
            Fake fake;
            fake.kind = dialect;
            fake.editor = sql;
            check(call("explain_plan", {}, fake).value("error").toString().contains("several statements") && fake.ran.isEmpty(),
                  "explain_plan refuses several statements: " + sql);
        }
        Fake fake;
        fake.kind = dialect;
        fake.editor = "select ';' from t; -- the end; of it";
        check(!call("explain_plan", {}, fake).value("error").toString().contains("several statements") && !fake.ran.isEmpty(),
              "explain_plan takes one statement with semicolons in a text and a comment");
    }
    for (const toAssistantContext::Dialect dialect : { toAssistantContext::MySql, toAssistantContext::Postgres })
        for (const toAssistantStatement &statement : toAssistantTools::statements(dialect))
            check(!QByteArray(statement.id).startsWith("plan_") || statement.one, QString("%1 is sent as one statement").arg(statement.id));
    // MySQL: what is Oracle's alone is refused with the way to take instead
    {
        Fake fake;
        fake.kind = toAssistantContext::MySql;
        check(call("compile_object", { { "sql", "create procedure p() begin end" } }, fake).value("error").toString().contains("execute_statement"),
              "MySQL: compile_object is refused, pointing at execute_statement");
        check(call("actual_plan", {}, fake).value("error").toString().contains("EXPLAIN ANALYZE"), "MySQL: actual_plan is refused, pointing at EXPLAIN ANALYZE");
        check(call("describe_routine", { { "package", "pkg" } }, fake).value("error").toString().contains("no packages"), "MySQL: there are no packages");
        check(fake.ran.isEmpty(), "MySQL: nothing ran for them");
        call("sessions_and_locks", {}, fake);
        check(fake.ran == QStringList({ "sessions", "locks", "metadata_locks" }), "MySQL: sessions, row locks and metadata locks");
        call("top_sql", { { "order_by", "rows_examined" } }, fake);
        check(fake.ran.last() == "top_sql_rows_examined", "MySQL: top_sql by rows examined");
    }
    // MySQL: what run_query takes
    {
        Fake fake;
        fake.kind = toAssistantContext::MySql;
        call("run_query", { { "sql", "show tables" } }, fake);
        call("run_query", { { "sql", "explain analyze select * from t" } }, fake);
        check(fake.queries.size() == 2, "MySQL: SHOW and EXPLAIN are queries");
        check(call("run_query", { { "sql", "select * from t into outfile '/tmp/x'" } }, fake).value("error").toString().contains("OUTFILE"),
              "MySQL: SELECT ... INTO OUTFILE is refused");
        for (const char *file : { "select * from t into/**/outfile '/tmp/x'", "select 1 into\n-- to a file\n dumpfile '/tmp/x'",
                                  "select 1 INTO /* a */ /* b */ OUTFILE '/tmp/x'", "select 1 /*!50000 into outfile '/tmp/x' */" })
        {
            Fake files;
            files.kind = toAssistantContext::MySql;
            check(call("run_query", { { "sql", file } }, files).value("error").toString().contains("OUTFILE") && files.queries.isEmpty(),
                  QString("MySQL: INTO OUTFILE with a comment in it is refused: %1").arg(QString(file).simplified()));
        }
        {
            Fake reads;
            reads.kind = toAssistantContext::MySql;
            check(!call("run_query", { { "sql", "select 'into outfile' as note, outfile from t -- into outfile" } }, reads).value("error").toString().contains("OUTFILE"),
                  "MySQL: the words in a text, a comment or a column name are not");
        }
        check(call("run_query", { { "sql", "replace into t values (1)" } }, fake).contains("error"), "MySQL: REPLACE is no query");
        Fake oracle;
        check(call("run_query", { { "sql", "show tables" } }, oracle).contains("error"), "Oracle: SHOW is no query");
        using namespace toAssistantTools;
        const auto mysql = toAssistantContext::MySql;
        // run_script refuses what the worksheet refuses: a DELIMITER line below
        // a statement with no end, a routine whose end cannot be read
        check(unendedIn("select 0\n\nDELIMITER //\ncreate procedure p()\nbegin\n select 1;\nend//\nDELIMITER ;\n", mysql, 0).contains("a DELIMITER line")
              && unendedIn("create procedure p()\nif 1 then\n delete from t;\nend while;\nselect 42;\n", mysql, 0).contains("DELIMITER lines")
              && unendedIn("create procedure p()\nif (1, 2) in ((3, 4)) then\n select 1;\n delete from t;\nend if;\nselect 42;\n", mysql, 0).isEmpty()
              && splitScript("create procedure p()\nif (1, 2) in ((3, 4)) then\n select 1;\n delete from t;\nend if;\nselect 42;\n", mysql).size() == 2,
              "MySQL: run_script refuses a DELIMITER line below an unended statement and a routine of unknown end; an IF body is whole");
        check(classify("replace into t values (1)", mysql) == Change && classify("load data infile 'x' into table t", mysql) == Change
              && classify("start transaction", mysql) == Transaction && classify("set autocommit = 1", mysql) == Transaction
              && classify("lock tables t write", mysql) == Transaction && classify("set session transaction read only", mysql) == Transaction
              && classify("call p()", mysql) == Block && classify("desc t", mysql) == Query,
              "MySQL: its statements are classified");
        for (const char *sets : { "set local autocommit = 1", "set session autocommit = 1", "set @@session.autocommit = 1", "set @@autocommit := on",
                                  "set @a = 1, autocommit = 1", "SET\n  @a = 1,\n  @@local.autocommit = 1", "set /*!50000 autocommit = 1, */ @probe = 1" })
            check(classify(sets, mysql) == Transaction, QString("MySQL: a SET that sets autocommit ends a transaction: %1").arg(sets));
        check(classify("set @note = 'autocommit = 1'", mysql) == Definition && classify("set sql_safe_updates = 1", mysql) == Definition
              && classify("set @autocommit_before = 1", mysql) == Definition,
              "MySQL: a SET that does not set autocommit is a setting");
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
        check(call("actual_plan", {}, fake).value("error").toString().contains("no statement has run"),
              "actual_plan without a statement run and without a sql_id says so");
        fake.last = "select * from dual";
        fake.answer("cursor_plan", { { "User has no SELECT privilege on V$SESSION" } });
        check(call("actual_plan", {}, fake).value("error").toString().startsWith("not permitted to read"),
              "actual_plan reads DISPLAY_CURSOR's own message as not permitted");
        // the SQL ID Oracle gives this text, as V$SQL shows it
        check(fake.bound.last() == QStringList({ "a5ks9fhw2v9s1", "a5ks9fhw2v9s1" }),
              "actual_plan without a sql_id hashes the worksheet's last statement as Oracle does");
        Fake withId;
        withId.answer("cursor_plan", { { "SQL_ID abc" }, { "Plan hash value: 1" } });
        const QJsonObject plan = call("actual_plan", { { "sql_id", "abc" } }, withId);
        check(withId.bound.value(0) == QStringList({ "abc", "abc" }) && plan.value("plan").toString() == "SQL_ID abc\nPlan hash value: 1"
              && plan.value("sql_id").toString() == "abc",
              "actual_plan binds the SQL ID and joins the lines");
        withId.answer("cursor_plan_child", { { "SQL_ID abc, child number 2" } });
        call("actual_plan", { { "sql_id", "abc" }, { "child_number", 2 } }, withId);
        check(withId.ran.last() == "cursor_plan_child" && withId.bound.last() == QStringList({ "abc", "2" }), "actual_plan of a child cursor chosen");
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
    // where a tool may write a file: inside the project folder, and no file an agent takes its settings from
    {
        QTemporaryDir folder, elsewhere;
        const QString project = QDir(folder.path()).canonicalPath();
        QDir(project).mkpath("sub");
        QFile::link(elsewhere.path(), project + "/linked");
        QFile::link(elsewhere.path() + "/not-there-yet.json", project + "/dangling.json");
        QFile::link(project + "/sub", project + "/same");
        QDir(project).mkpath(".hidden");
        QFile::link(project + "/.hidden", project + "/plain");
        // (where the system makes no links for this user, the cases through a link are left out)
        const bool links = QFileInfo(project + "/linked").isSymLink() && QFileInfo(project + "/same").isSymLink();
        QString target;
        QStringList wrong;
        for (const char *path : { ".claude/settings.json", ".claude/settings.local.json", "sub/.mcp.json", ".mcp.json", "sub/../.claude/x", ".git/hooks/pre-commit",
                                  "CLAUDE.md", "sub/claude.MD", "AGENTS.md", "GEMINI.md", ".Claude/commands/x.md", "linked/settings.json", "linked/new/a.sql",
                                  "dangling.json", "plain/settings.json", "../out.sql", "/tmp/out.sql", "~/out.sql", "" })
        {
            const QString name = QString::fromLatin1(path);
            if (!links && (name.startsWith("linked/") || name.startsWith("plain/") || name == "dangling.json"))
                continue;
            target.clear();
            if (toAssistantTools::writeTarget(project, path, target).isEmpty() || !target.isEmpty())
                wrong << QString("allowed: ") + path;
        }
        for (const char *path : { "out.sql", "sub/a.sql", "new/deeper/a.csv", "same/b.sql", "claude.sql", "notes.md", "sub/settings.json" })
        {
            if (!links && QString::fromLatin1(path).startsWith("same/"))
                continue;
            target.clear();
            const QString refused = toAssistantTools::writeTarget(project, path, target);
            if (!refused.isEmpty() || target != project + "/" + path)
                wrong << QString("refused: ") + path + " (" + refused + ")";
        }
        check(wrong.isEmpty(), "a tool writes inside the project folder, and no file an agent takes its settings from: " + wrong.join("; "));
    }
    // the server may run a function of the statement while it plans: what asks
    // for the plan goes where nothing can be changed, on every database
    {
        Fake oracle;
        oracle.editor = "select * from table(f())";
        oracle.answer("plan_display", { { "Plan hash value: 1" } });
        call("explain_plan", {}, oracle);
        Fake postgres;
        postgres.kind = toAssistantContext::Postgres;
        postgres.editor = "select f()";
        postgres.answer("plan_text", { { "Result" } });
        call("explain_plan", {}, postgres);
        Fake mysql;
        mysql.kind = toAssistantContext::MySql;
        mysql.editor = "select * from (select f()) x";
        mysql.fail("plan_tree", "not here");
        mysql.answer("plan_traditional", { { "1" } });
        call("explain_plan", {}, mysql);
        check(oracle.plans == QStringList({ "plan_explain" }) && postgres.plans == QStringList({ "plan_text" })
              && mysql.plans == QStringList({ "plan_tree", "plan_traditional" }),
              "explain_plan sends what asks for the plan where nothing can be changed: " + oracle.plans.join(' ') + " | " + postgres.plans.join(' ')
              + " | " + mysql.plans.join(' '));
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
    // write_editor and read_editor do not touch the database
    {
        Fake fake;
        fake.editor = "select 1 from dual";
        check(call("read_editor", {}, fake).value("sql").toString() == "select 1 from dual", "read_editor gives the editor's statement");
        call("write_editor", { { "sql", "delete from emp" }, { "note", "empties EMP" } }, fake);
        check(fake.proposed == "empties EMP|delete from emp" && fake.ran.isEmpty(), "write_editor hands the SQL to the editor and runs nothing");
    }
    // sample_rows: only if allowed, and only for a name that is one
    {
        Fake fake;
        check(call("sample_rows", { { "table", "emp" } }, fake).contains("error") && fake.queries.isEmpty(), "sample_rows refuses unless rows are allowed");
        fake.sampleRows = true;
        fake.queryAnswer.rows = { { "1", "SMITH" } };
        const QJsonObject result = call("sample_rows", { { "table", "emp" } }, fake);
        check(fake.queries.value(0) == "select * from \"SCOTT\".\"EMP\" where rownum <= 20", "sample_rows reads from the quoted name: " + fake.queries.value(0));
        check(fake.ran.isEmpty(), "sample_rows reads as run_query does: a view may call functions");
        check(result.value("rows").toArray().size() == 1, "and gives the rows");
        Fake bad;
        bad.sampleRows = true;
        check(call("sample_rows", { { "table", "\"emp\" where 1=1 union select \"x" } }, bad).contains("error") && bad.ran.isEmpty() && bad.queries.isEmpty(),
              "a name with a double quote inside is refused and nothing is run");
    }
    check(toAssistantTools::isIdentifier("ACCOUNTS") && toAssistantTools::isIdentifier("\"Mixed Case\"")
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
        check(!seen.contains("error") && seen.value("text").toString().isEmpty() && seen.value("note").toString().contains("empty")
              && seen.value("connection").toString() == "scott@testdb", "read_editor on an empty editor in front gives an empty text and says so, and names the connection");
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
        check(call("write_editor", { { "sql", "select 1 from dual" } }, looking).contains("error"), "write_editor without an editor says so");

        QStringList values;
        const QString bound = toAssistantTools::positionalBinds("select ':1', \":2\" from t where a = :2 and b = :1 and c = :2 and d = to_char(x, 'HH24:MI')",
                                                                { "one", "two" }, values);
        check(bound == "select ':1', \":2\" from t where a = :b1<char[4000]> and b = :b2<char[4000]> and c = :b3<char[4000]> and d = to_char(x, 'HH24:MI')"
              && values == (QStringList { "two", "one", "two" }), "binds are named apart, in the order of their places; quotes are left alone: " + bound);
    }

    // What the agent may run: queries as they are, anything else only through the user
    {
        using namespace toAssistantTools;
        check(classify("select 1 from dual") == Query && classify("  -- why\n/* x */ SELECT 1 FROM dual;") == Query
              && classify("with t as (select 1 from dual) select * from t") == Query && classify("(select 1 from dual)") == Query,
              "queries are known, with comments in front");
        check(classify("with function f return number is begin return 1; end; select f from dual") == Block, "a query with PL/SQL in it is not a plain query");
        check(classify("insert into t values (1)") == Change && classify("update t set a = 'x; delete from t'") == Change
              && classify("delete t") == Change && classify("merge into t using s on (1=1) when matched then update set a = 1") == Change, "changes of data");
        check(classify("drop table t") == Definition && classify("truncate table t") == Definition && classify("grant dba to scott") == Definition
              && classify("alter session set nls_date_format = 'x'") == Definition
              && classify("create or replace procedure p is begin null; end;") == Definition, "DDL and all else");
        check(classify("begin delete from t; end;") == Block && classify("declare x number; begin null; end;") == Block && classify("call p()") == Block, "PL/SQL");
        check(classify("commit") == Transaction && classify("ROLLBACK;") == Transaction && classify("set transaction read write") == Transaction
              && classify("savepoint a") == Transaction, "commit and rollback are the user's");
        check(classify("select 1 from dual; drop table t") == Several && classify("update t set a = 1; commit") == Several
              && classify("select ';' from dual") == Query && classify("select 1 from dual -- ; drop table t") == Query, "more than one statement is seen, a semicolon in a text or comment is not one");
        check(classify("") == Empty && classify(" -- nothing\n") == Empty, "nothing");

        Fake fake;
        fake.queryAnswer.columns = QStringList { "ENAME", "SAL" };
        fake.queryAnswer.rows = { { "KING", "5000" }, { "SCOTT", "" }, { QString(3000, 'x'), "1" } };
        QJsonObject result = call("run_query", { { "sql", "select ename, sal from emp" }, { "max_rows", 2 } }, fake);
        check(fake.queries == QStringList { "select ename, sal from emp" } && result.value("row_count").toInt() == 2
              && result.value("more_rows_exist").toBool() && result.value("columns").toArray().size() == 2
              && result.value("rows").toArray().at(0).toArray().at(0).toString() == "KING", "run_query returns columns and rows up to the limit");
        check(call("run_query", { { "sql", "select 1 from dual" } }, fake).value("long_values_cut").toBool(), "a very long value is cut and said to be");
        fake.queries.clear();
        for (const char *refused : { "delete from emp", "drop table emp", "begin null; end;", "commit", "select 1 from dual; delete from emp",
                                     "with function f return number is begin return 1; end; select f from dual" })
            check(call("run_query", { { "sql", refused } }, fake).contains("error"), QString("run_query refuses: %1").arg(refused));
        check(fake.queries.isEmpty() && fake.asked.isEmpty(), "and none of them reached the database or the user");

        check(fake.lastTimeout == 30, "a query has thirty seconds unless told otherwise");
        call("run_query", { { "sql", "select 1 from dual" }, { "timeout_seconds", 9999 } }, fake);
        check(fake.lastTimeout == 120, "and never more than two minutes");
        fake.queries.clear();
        check(call("run_query", { { "sql", "select * from emp for update" } }, fake).value("error").toString().contains("FOR UPDATE")
              && call("run_query", { { "sql", "select * from emp\nFOR  UPDATE of sal nowait" } }, fake).contains("error") && fake.queries.isEmpty(),
              "a query that locks rows is refused");
        check(!locksRows("select 'for update' from dual") && !locksRows("select 1 from dual -- for update"), "FOR UPDATE in a text or comment is none");

        check(mayCommit("begin update t set a = 1; commit; end;").contains("COMMIT")
              && mayCommit("begin execute immediate 'truncate table t'; end;").contains("EXECUTE IMMEDIATE")
              && mayCommit("insert into t@remote select * from s").contains("a database link")
              && mayCommit("begin pkg.do_it(1); end;").contains("a call of PKG.DO_IT")
              && mayCommit("call cleanup()").contains("a call of CLEANUP")
              && mayCommit("declare pragma autonomous_transaction; begin null; end;").contains("an autonomous transaction"),
              "what may commit on its own is flagged");
        check(mayCommit(QString::fromUtf8("begin pr\u00fcfen(1); end;")).contains(QString::fromUtf8("a call of PR\u00dcFEN"))
              && mayCommit(QString::fromUtf8("call \u00e9t\u00e9()")).contains(QString::fromUtf8("a call of \u00c9T\u00c9"))
              && mayCommit(QString::fromUtf8("begin end\u00e9(1); end;")).contains(QString::fromUtf8("a call of END\u00c9"))
              && mayCommit(QString::fromUtf8("insert into t@\u00e9cole select * from s")).contains("a database link"),
              "... also when the name has a letter outside A to Z: " + mayCommit(QString::fromUtf8("begin pr\u00fcfen(1); end;")).join(","));
        {
            using toAssistantTools::madeCode;
            const QList<QPair<QString, QString>> wanted =
            {
                { "create procedure p() select 1", "PROCEDURE p" },
                { "CREATE OR REPLACE function shop.price(x int) returns int return 1", "FUNCTION shop.price" },
                { QString::fromUtf8("create procedure pr\u00fcfen() select 1"), QString::fromUtf8("PROCEDURE pr\u00fcfen") },
                { QString::fromUtf8("create procedure \u00e9t\u00e9() select 1"), QString::fromUtf8("PROCEDURE \u00e9t\u00e9") },
                { QString::fromUtf8("create function \u8a08\u7b97(x int) returns int return 1"), QString::fromUtf8("FUNCTION \u8a08\u7b97") },
                { "create procedure `my proc`() select 1", "PROCEDURE `my proc`" },
                { "create or replace procedure \"Other\".\"my proc\" as begin null; end;", "PROCEDURE \"Other\".\"my proc\"" },
                { "create procedure a /* x */ . b() select 1", "PROCEDURE a.b" },
                { "create procedure a -- x\n . `b c`() select 1", "PROCEDURE a.`b c`" },
                { "/* new */ create view if not exists v as select 1", "VIEW v" },
                { "create or replace package body pkg as end;", "PACKAGE BODY pkg" },
                // a bracket, a quote or a comment among the options before the kind
                { "create definer=current_user() procedure p() select 1", "PROCEDURE p" },
                { "create definer = current_user ( ) sql security invoker view shop.v as select 1", "VIEW shop.v" },
                { "create definer=`a(b`@`%` function f() returns int return 1", "FUNCTION f" },
                { "create definer='x;y'@'%' trigger t before insert on a for each row set new.b = 1", "TRIGGER t" },
                { "create /* ( */ or replace procedure p() select 1", "PROCEDURE p" },
                { "create -- (\n procedure p() select 1", "PROCEDURE p" },
                { "create # (\n procedure p() select 1", "PROCEDURE p" },
                { "create /* procedure x */ view v as select 1", "VIEW v" },
                { "create definer=`procedure x`@`%` view v as select 1", "VIEW v" },
                { "create table t (id int) comment 'procedure x'", "" },
                { "create table t (id int comment 'view v') engine = innodb", "" },
                { "create index i on t ((lower(name))) comment 'view v'", "" },
                { "create /* a */ table t (/* b */ id int) comment 'procedure x'", "" },
                { "create table t (id int)", "" },
                { "select 'create procedure p'", "" }
            };
            QStringList wrong;
            for (const auto &[sql, object] : wanted)
                if (madeCode(sql) != object)
                    wrong << QString("%1 -> [%2]").arg(sql, madeCode(sql));
            check(wrong.isEmpty(), "the code a CREATE makes is named whole: " + wrong.join(" | "));
        }
        {
            const auto my = toAssistantContext::MySql;
            check(classify("begin", my) == Transaction && classify("BEGIN WORK;", my) == Transaction
                  && classify("begin not atomic select 1; end", my) == Block && classify("begin null; end;") == Block,
                  "BEGIN on MySQL starts a transaction; a block only as MariaDB's BEGIN NOT ATOMIC");
            check(commitsAtOnce("create table t (a int)", my) && commitsAtOnce("grant select on t to u", my)
                  && commitsAtOnce("analyze table t", my) && commitsAtOnce("flush tables", my) && commitsAtOnce("set password = 'x'", my)
                  && commitsAtOnce("create table t (a number)") && commitsAtOnce("truncate table t"),
                  "DDL and MySQL's statements that commit implicitly commit at once");
            check(!commitsAtOnce("set @a = 1", my) && !commitsAtOnce("set names utf8mb4", my) && !commitsAtOnce("use shop", my)
                  && !commitsAtOnce("do sleep(1)", my) && !commitsAtOnce("insert into t values (1)", my)
                  && !commitsAtOnce("alter session set nls_date_format = 'YYYY'") && !commitsAtOnce("set role all"),
                  "and session settings and DML do not");
        }
        check(mayCommit("update emp set ename = 'commit; rollback' where mail = 'a@b.c'").isEmpty()
              && mayCommit("begin null; end;").isEmpty() && mayCommit("delete from emp where sal > 10").isEmpty(), "and what cannot is not");

        fake.consent.ran = true;
        fake.consent.message = "3 rows processed";
        result = call("execute_statement", { { "sql", "update emp set sal = sal * 2" }, { "reason", "double the pay" } }, fake);
        check(fake.asked.size() == 1 && fake.asked[0].endsWith("|double the pay|update emp set sal = sal * 2") && result.value("ran").toBool()
              && !result.value("committed").toBool() && result.value("note").toString().contains("Not committed"), "a change goes to the user, and is said to be uncommitted");
        result = call("execute_statement", { { "sql", "drop table emp" }, { "reason", "clean up" } }, fake);
        check(result.value("committed").toBool(), "DDL is said to be committed");
        result = call("execute_statement", { { "sql", "alter session set current_schema = SCOTT" }, { "reason", "x" } }, fake);
        check(result.value("ran").toBool() && !result.value("committed").toBool(), "ALTER SESSION is not said to commit: it does not");
        fake.consent = toAssistantContext::Outcome();
        fake.consent.declined = true;
        result = call("execute_statement", { { "sql", "delete from emp" }, { "reason", "x" } }, fake);
        check(!result.value("ran").toBool() && result.value("declined_by_user").toBool() && !result.contains("error"), "a no of the user is passed on as that");
        fake.consent = toAssistantContext::Outcome();
        fake.consent.message = "ORA-00942: table or view does not exist";
        check(call("execute_statement", { { "sql", "delete from nope" }, { "reason", "x" } }, fake).value("error").toString().contains("ORA-00942"), "an error of the database is passed on");
        const qsizetype before = fake.asked.size();
        for (const char *refused : { "commit", "rollback", "select 1 from dual", "delete from a; delete from b", "" })
            check(call("execute_statement", { { "sql", refused }, { "reason", "x" } }, fake).contains("error"), QString("execute_statement refuses: '%1'").arg(refused));
        check(fake.asked.size() == before, "and the user is not bothered with them");

        // COMMIT and ROLLBACK as code in a block are refused; in a string or a comment they are words
        for (const char *refused : { "begin commit; end;", "begin\n  rollback;\nend;", "declare x number; begin update emp set sal = 1; commit work; end;" })
            check(call("execute_statement", { { "sql", refused }, { "reason", "x" } }, fake).value("error").toString().contains("committing and rolling back", Qt::CaseInsensitive),
                  QString("execute_statement refuses the block: '%1'").arg(refused));
        check(fake.asked.size() == before, "and those blocks never reach the user or the database");
        // MySQL: a quote behind a backslash does not end the text
        check(toAssistantTools::transactionInBlock("CALL report_status('it\\'s COMMIT time')", toAssistantContext::MySql).isEmpty()
              && !toAssistantTools::mayCommit("CALL report_status('it\\'s COMMIT time')", toAssistantContext::MySql).contains("COMMIT")
              && toAssistantTools::mayCommit("CALL report_status('it\\'s COMMIT time')", toAssistantContext::MySql).contains("a call of REPORT_STATUS")
              && toAssistantTools::mayCommit("begin not atomic update t set a = 'it\\'s'; commit; end", toAssistantContext::MySql).contains("COMMIT"),
              "MySQL: COMMIT in a text with an escaped quote is no code, and the call is still named");
        check(toAssistantTools::transactionInBlock("begin dbms_output.put_line('commit'); end;").isEmpty()
              && toAssistantTools::transactionInBlock("begin null; -- no rollback here\nend;").isEmpty()
              && toAssistantTools::transactionInBlock("update emp set ename = 'commit'").isEmpty(),
              "COMMIT in a string, a comment or outside a block is not taken for one");
        // the same run as dynamic SQL, whatever stands between EXECUTE IMMEDIATE and its text
        {
            using toAssistantTools::transactionInBlock;
            const auto my = toAssistantContext::MySql;
            const QList<QPair<QString, QString>> ends =
            {
                { "begin execute immediate 'commit'; end;", "COMMIT" },
                { "begin execute immediate /* x */ 'commit'; end;", "COMMIT" },
                { "begin execute immediate\n-- why\n  'Rollback'; end;", "ROLLBACK" },
                { "begin execute immediate ('commit'); end;", "COMMIT" },
                { "begin execute immediate 'com' || 'mit'; end;", "COMMIT" },
                { "begin execute immediate q'[commit work]'; end;", "COMMIT" },
                { "begin execute immediate ' /* y */ commit'; end;", "COMMIT" },
                { "begin execute immediate 'begin execute immediate ''commit''; end;'; end;", "COMMIT" },
                { "begin execute immediate 'select ''commit'' from dual' into v; end;", "" },
                { "begin execute immediate 'update t set a = ''commit'''; end;", "" },
                { "begin execute immediate 'comment on table t is ''x'''; end;", "" },
                { "begin execute immediate v_commit; end;", "" }
            };
            QStringList wrong;
            for (const auto &[sql, found] : ends)
                if (transactionInBlock(sql) != found)
                    wrong << QString("%1 -> [%2]").arg(sql, transactionInBlock(sql));
            const QList<QPair<QString, QString>> mine =
            {
                { "execute immediate 'set autocommit = 1'", "SET autocommit" },
                { "EXECUTE IMMEDIATE /* x */ 'set @@session.autocommit = on'", "SET autocommit" },
                { "execute immediate 'commit'", "COMMIT" },
                { "execute immediate 'start transaction'", "START" },
                { "prepare s from 'set autocommit = 1'", "SET autocommit" },
                { "prepare s from 'rollback'", "ROLLBACK" },
                { "begin not atomic execute immediate 'commit'; end", "COMMIT" },
                { "prepare s from 'select 1'", "" },
                { "execute immediate 'delete from t'", "" },
                { "execute immediate 'set @a = 1'", "" },
                { "execute s", "" }
            };
            for (const auto &[sql, found] : mine)
                if (transactionInBlock(sql, my) != found)
                    wrong << QString("MySQL: %1 -> [%2]").arg(sql, transactionInBlock(sql, my));
            check(wrong.isEmpty(), "what ends a transaction is found in dynamic SQL that is written out: " + wrong.join(" | "));
        }
        QStringList cut;
        check(toAssistantTools::executionRefused("begin rollback; end;", cut).contains("committing and rolling back"),
              "trigger_action does not execute an editor whose block rolls back");
        // MySQL: a statement is judged as the session's sql_mode reads it
        {
            const toAssistantContext::Dialect mysql = toAssistantContext::MySql;
            const int nbe = toScriptSplit::NoBackslashEscapes, unknown = toScriptSplit::ModesUnknown;
            const QString hidden = "select 'C:\\'; commit; select '\\';";
            check(toAssistantTools::executionRefused(hidden, cut, mysql, 0).isEmpty() && cut.size() == 1,
                  "MySQL: by default the backslash keeps the text open, one statement");
            check(toAssistantTools::executionRefused(hidden, cut, mysql, nbe).contains("committing and rolling back") && cut.size() == 3,
                  "MySQL, NO_BACKSLASH_ESCAPES: the COMMIT after the text is seen");
            check(toAssistantTools::executionRefused(hidden, cut, mysql, unknown).contains("committing and rolling back"),
                  "MySQL, sql_mode not known: refused when one reading refuses");
            check(toAssistantTools::executionRefused("select 'C:\\\\'; commit;", cut, mysql, unknown).contains("committing and rolling back")
                  && toAssistantTools::executionRefused("select 1 as \"a\\\"; commit; select \"\\\";", cut, mysql, unknown).contains("committing and rolling back"),
                  "MySQL, sql_mode not known: the default reading and ANSI_QUOTES refuse too");
            check(toAssistantTools::executionRefused("set sql_mode = 'NO_BACKSLASH_ESCAPES';\n" + hidden, cut, mysql, 0).contains("committing and rolling back"),
                  "MySQL: a SET of sql_mode in the editor changes the reading of what follows");
            check(toAssistantTools::executionRefused("set sql_mode = '';\n" + hidden, cut, mysql, nbe).isEmpty(),
                  "MySQL: a SET that takes the mode away does too");
            check(toAssistantTools::executionRefused("set sql_mode = @m;\nselect 'C:\\'; select 2;", cut, mysql, 0).contains("cannot be read before it has run")
                  && toAssistantTools::executionRefused("set sql_mode = @m;\nselect 1;", cut, mysql, 0).isEmpty()
                  && toAssistantTools::executionRefused("set sql_mode = @m;", cut, mysql, 0).isEmpty(),
                  "MySQL: after a SET of sql_mode to no plain text only what reads one way is run");
            toSubstitution::State tab;
            check(toAssistantTools::executionRefused(hidden, cut, mysql, tab, nbe).contains("committing and rolling back")
                  && toAssistantTools::executionRefused(hidden, cut, mysql, tab, unknown).contains("committing and rolling back")
                  && toAssistantTools::executionRefused(hidden, cut, mysql, tab, 0).isEmpty(),
                  "MySQL: the same with the tab's substitutions");
            {
                const toAssistantTools::TextModes reading(nbe);
                check(toAssistantTools::classify("select 'C:\\' /* ' */ for update", mysql) == toAssistantTools::Query
                      && toAssistantTools::locksRows("select 'C:\\' for update", mysql), "MySQL, NO_BACKSLASH_ESCAPES: FOR UPDATE after such a text is seen");
            }
            const int every = toScriptSplit::ModesUnknown;
            bool locks = false;
            check(toAssistantTools::classifyEveryWay("select 'C:\\'; delete from t; select '\\'", mysql, every) == toAssistantTools::Unsure
                  && toAssistantTools::classifyEveryWay("select 1 as \"a\\\"; delete from t; select \"\\\"", mysql, every) == toAssistantTools::Unsure,
                  "MySQL: a statement that is one or several by the mode is told apart");
            check(toAssistantTools::classifyEveryWay("select 'it''s', \"a\", 'C:\\\\'", mysql, every, &locks) == toAssistantTools::Query && !locks,
                  "MySQL: a query that reads the same in every mode is a query");
            check(toAssistantTools::classifyEveryWay("select 'C:\\' for update", mysql, every, &locks) == toAssistantTools::Query && locks,
                  "MySQL: FOR UPDATE in one reading counts");
            check(toAssistantTools::classifyEveryWay("select 'C:\\'; delete from t; select '\\'", mysql, nbe) == toAssistantTools::Several
                  && toAssistantTools::classifyEveryWay("select 'C:\\'; delete from t; select '\\'", mysql, 0) == toAssistantTools::Query,
                  "MySQL: with the mode known, the one reading decides");
            check(!toAssistantTools::locksRows("select 'C:\\' for update", mysql) && toAssistantTools::locksRows("select 'a\\'' for update", mysql),
                  "MySQL: the reading goes back when the tool is done");
        }
        // substitution variables: a statement is judged as it would be sent
        {
            const toAssistantContext::Dialect oracle = toAssistantContext::Oracle;
            toSubstitution::State tab;
            check(!toAssistantTools::executionRefused("define x = commit\n&x;", cut, oracle, tab).isEmpty(),
                  "a statement that is nothing but a variable is refused, whatever its value");
            check(toAssistantTools::executionRefused("define x = 'update for'\nselect 1 from dual for &x;", cut, oracle, tab).isEmpty() == false
                  && toAssistantTools::executionRefused("define x = 'for update'\nselect 1 from dual &x;", cut, oracle, tab).contains("FOR UPDATE"),
                  "a FOR UPDATE brought in by a DEFINE of the text is refused");
            check(toAssistantTools::executionRefused("define x = 'rollback;'\nbegin &x end;\n/", cut, oracle, tab).contains("committing and rolling back"),
                  "as is a ROLLBACK put into a block that way");
            check(toAssistantTools::executionRefused("define t = 'drop table'\n&t emp;", cut, oracle, tab).contains("execute_statement"),
                  "and DDL put together from a DEFINE");
            toSubstitution::State held;
            held.Defined.insert("X", "for update");
            check(toAssistantTools::executionRefused("select 1 from dual &x;", cut, oracle, held).contains("FOR UPDATE"),
                  "a value the tab already holds is judged too");
            check(toAssistantTools::executionRefused("define x = ''\nselect 1 from dual &x;", cut, oracle, held).contains("FOR UPDATE"),
                  "also when a line of the text would give the name another value: Execute may run the statement alone");
            check(toAssistantTools::executionRefused("set define ^\ndefine x = 'rollback;'\nbegin ^x end;\n/", cut, oracle, tab).contains("committing and rolling back"),
                  "another prefix character is followed");
            check(toAssistantTools::executionRefused("define dept = 10\nselect &dept, '&who' from dual;", cut, oracle, tab).isEmpty() && cut.size() == 1,
                  "a harmless value passes, and a name the user is asked for");
            check(toAssistantTools::executionRefused("define dept = 10", cut, oracle, tab).isEmpty() && cut.isEmpty(),
                  "a line that only gives a value may be executed");
            // a tab with substitution switched off
            toSubstitution::State tabOff;
            tabOff.On = false;
            tabOff.Defined.insert("X", "for update");
            check(toAssistantTools::executionRefused("set define on", cut, oracle, tabOff).isEmpty() && cut.isEmpty()
                  && toAssistantTools::executionRefused("set define off", cut, oracle, tab).isEmpty() && cut.isEmpty()
                  && toAssistantTools::executionRefused("set define off", cut, oracle, tabOff).isEmpty(),
                  "SET DEFINE ON and OFF may be executed, in a tab with substitution on or off");
            check(toAssistantTools::executionRefused("select 'a &x b' from dual;", cut, oracle, tabOff).isEmpty() && cut.size() == 1
                  && toAssistantTools::executionRefused("select 1 from dual for update;", cut, oracle, tabOff).contains("FOR UPDATE"),
                  "with substitution off a statement is judged as it is written");
            check(toAssistantTools::executionRefused("set define on\nselect 1 from dual &x;", cut, oracle, tabOff).contains("FOR UPDATE"),
                  "and what follows a SET DEFINE ON of the text as it would then be sent");
            check(toAssistantTools::executionRefused("", cut, oracle, tabOff).contains("nothing to execute"),
                  "an empty editor is still nothing to execute");
            check(toAssistantTools::executionRefused("set serveroutput on", cut, oracle, tab) == "the editor has nothing to execute",
                  "another SQL*Plus command alone is still nothing to execute");
            toSubstitution::State off;
            off.On = false;
            check(toAssistantTools::executionRefused("define x = 'for update'\nselect 1 from dual &x;", cut, oracle, off).isEmpty(),
                  "with the variables off the text is judged as written (the database gets &x)");
        }

        // a commit that was not seen before (dynamic SQL) is reported as what it was
        fake.consent = toAssistantContext::Outcome();
        fake.consent.ran = true;
        fake.consent.message = "1 row processed";
        fake.consent.transactionEnded = true;
        result = call("execute_statement", { { "sql", "begin execute immediate v_text; end;" }, { "reason", "x" } }, fake);
        check(result.value("ran").toBool() && result.value("committed").toString().startsWith("unknown") && result.value("warning").toString().contains("committed or rolled back")
              && !result.contains("note"), "a transaction that ended under the statement is told, not denied");
        fake.consent = toAssistantContext::Outcome();
    }

    // The loop: write, compile, read the errors, fix, compile again
    {
        using namespace toAssistantTools;
        toAssistantContext::Unit unit;
        int keywordLine = -1;
        check(compileTarget("create or replace package body hr.emp_api as\nend;", unit, &keywordLine) && unit.type == "PACKAGE BODY"
              && unit.owner == "HR" && unit.name == "EMP_API" && keywordLine == 0, "a package body with its schema: " + unit.type + " " + unit.owner + "." + unit.name);
        check(compileTarget("-- header\n\nCREATE OR REPLACE\n  EDITIONABLE PROCEDURE \"Mixed\" is begin null; end;", unit, &keywordLine)
              && unit.type == "PROCEDURE" && unit.owner.isEmpty() && unit.name == "Mixed" && keywordLine == 3,
              "a quoted name; the keyword three lines below the first line of the text");
        check(compileTarget("create or replace force view v as select 1 x from dual", unit) && unit.type == "VIEW"
              && compileTarget("create trigger t before insert on e begin null; end;", unit) && unit.type == "TRIGGER"
              && compileTarget("create or replace type body tb as end;", unit) && unit.type == "TYPE BODY"
              && compileTarget("create function f return number is begin return 1; end;", unit) && unit.type == "FUNCTION", "views, triggers, types, functions");
        check(!compileTarget("create table t (a number)", unit) && !compileTarget("drop package p", unit) && !compileTarget("select 1 from dual", unit)
              && !compileTarget("create index i on t (a)", unit), "what does not compile is not taken for it");
        // a name is read to its end: the letters of any alphabet are letters to Oracle
        const auto named = [&unit](const QString &sql) { return compileTarget(sql, unit) ? unit.owner + "." + unit.name : QString("no target"); };
        const QString ae = QString::fromUtf8("\xc3\xa4"), AE = QString::fromUtf8("\xc3\x84"), ue = QString::fromUtf8("\xc3\xbc"), UE = QString::fromUtf8("\xc3\x9c");
        check(named("create or replace procedure tora_adv_p" + ae + " is begin null; end;") == ".TORA_ADV_P" + AE, "a name that ends in a letter outside A to Z is not cut: "
              + named("create or replace procedure tora_adv_p" + ae + " is begin null; end;"));
        check(named("create or replace procedure tora_adv_pr" + ue + "fen is begin null; end;") == ".TORA_ADV_PR" + UE + "FEN", "nor one with such a letter in it: "
              + named("create or replace procedure tora_adv_pr" + ue + "fen is begin null; end;"));
        check(named("create function hr." + ae + "rger(x number) return number is begin return 1; end;") == "HR." + AE + "RGER", "a name that begins with one, behind its schema: "
              + named("create function hr." + ae + "rger(x number) return number is begin return 1; end;"));
        check(named("create procedure p$1#(x number) is begin null; end;") == ".P$1#", "the signs a name may hold: " + named("create procedure p$1#(x number) is begin null; end;"));
        // a comment beside the point does not make the schema the object
        check(named("create or replace procedure hr /* x */ . emp_api is begin null; end;") == "HR.EMP_API", "a comment between schema and name: "
              + named("create or replace procedure hr /* x */ . emp_api is begin null; end;"));
        check(named("create or replace procedure hr.\n-- which one\n emp_api is begin null; end;") == "HR.EMP_API", "a line comment behind the point: "
              + named("create or replace procedure hr.\n-- which one\n emp_api is begin null; end;"));
        check(named("create or replace procedure /* c */ p is begin null; end;") == ".P", "a comment before the name: " + named("create or replace procedure /* c */ p is begin null; end;"));
        check(named("create or replace procedure \"hr\" . \"Emp\" is begin null; end;") == "hr.Emp", "quoted names as they are");
        check(named("create procedure p /* a */ is begin null; /* b */ . x := 1; end;") == ".P", "a comment further down is not part of the name: "
              + named("create procedure p /* a */ is begin null; /* b */ . x := 1; end;"));
        // the saved source of a trigger: its CREATE, and the ALTER TRIGGER behind it as a statement of its own
        {
            const QString body = "\n  CREATE OR REPLACE EDITIONABLE TRIGGER \"HR\".\"T1\" \nbefore insert on emp\nbegin\n  null;\nend;";
            QStringList parts = triggerStatements(body + "\nALTER TRIGGER \"HR\".\"T1\" ENABLE\n");
            check(parts.size() == 2 && parts.at(0) == body.trimmed() && parts.at(1) == "ALTER TRIGGER \"HR\".\"T1\" ENABLE",
                  "a trigger and the statement that enables it are two statements: " + parts.join(" | "));
            parts = triggerStatements(body + "\n/\n\nalter trigger hr.t1 disable;\n/\n");
            check(parts.size() == 2 && parts.at(0) == body.trimmed() && parts.at(1) == "alter trigger hr.t1 disable", "a disabled one, as a script writes it: " + parts.join(" | "));
            parts = triggerStatements(body + "\n/");
            check(parts.size() == 1 && parts.at(0) == body.trimmed(), "a trigger alone stays one statement");
            parts = triggerStatements("create trigger t before insert on e begin execute immediate 'ALTER TRIGGER x ENABLE'; end;");
            check(parts.size() == 1, "the words inside its body are left there");
        }
        // what Undo last compile says: "back as it was" only of an object Oracle lists as valid
        {
            const QString what = "TRIGGER HR.T1";
            check(undoSaid(what, "VALID", QString()) == "TRIGGER HR.T1 is back as it was before the last compile.", "valid: back as it was");
            check(undoSaid(what, "INVALID", QString()).contains("does not compile") && !undoSaid(what, "INVALID", QString()).contains("back as it was"),
                  "invalid: the source does not compile");
            const QString failed = undoSaid(what, QString(), "ORA-03113: end-of-file on communication channel");
            check(!failed.contains("back as it was") && failed.contains("could not be checked") && failed.contains("ORA-03113") && failed.startsWith(what),
                  "the status query failed: the state could not be checked, and why: " + failed);
            const QString none = undoSaid(what, QString(), QString());
            check(!none.contains("back as it was") && none.contains("could not be checked") && none.contains("lists no such object"),
                  "no status given: the state could not be checked: " + none);
            const QString odd = undoSaid(what, "N/A", QString());
            check(!odd.contains("back as it was") && odd.contains("could not be checked") && odd.contains("N/A"), "a status that is neither: " + odd);
        }

        QList<int> firstLines;
        const QString both = "\ncreate or replace package p as\n  procedure a;\nend;\n/\n\ncreate or replace package body p as\n  procedure a is begin null end;\nend;\n/\n";
        const QStringList units = splitUnits(both, firstLines);
        check(units.size() == 2 && firstLines == (QList<int> { 2, 7 }) && units[1].startsWith("create or replace package body"),
              QString("two units, at lines %1 and %2").arg(firstLines.value(0)).arg(firstLines.value(1)));

        Fake fake;
        fake.whole = both;
        toAssistantContext::Compiled spec;
        spec.ran = true;
        spec.status = "VALID";
        toAssistantContext::Compiled body;
        body.ran = true;
        body.status = "INVALID";
        toAssistantContext::CompileError problem;
        problem.line = 2;
        problem.position = 29;
        problem.text = "PLS-00103: Encountered the symbol \"END\" when expecting one of the following: ;";
        body.errors << problem;
        body.previousSavedAs = "/tmp/history/p.sql";
        fake.compileAnswers << spec << body;
        QJsonObject result = call("compile_object", {}, fake);
        const QJsonArray compiled = result.value("compiled").toArray();
        const QJsonObject bodyError = compiled.at(1).toObject().value("errors").toArray().at(0).toObject();
        check(fake.compiledUnits == (QStringList { "PACKAGE P", "PACKAGE BODY P" }) && !result.value("all_valid").toBool()
              && compiled.at(0).toObject().value("status").toString() == "VALID" && compiled.at(1).toObject().value("status").toString() == "INVALID"
              && bodyError.value("line").toInt() == 2 && bodyError.value("position").toInt() == 29 && bodyError.value("text").toString().startsWith("PLS-00103")
              && bodyError.value("editor_line").toInt() == 8 && compiled.at(1).toObject().value("previous_source_saved").toBool()
              && result.value("next").toString().contains("write_editor"),
              "compile_object compiles the editor's units in order and maps the error to the editor's line: "
              + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(500));
        check(!fake.compiledSql.value(0).contains("\n/") && fake.compiledSql.value(1).trimmed().endsWith("end;"), "the / is not part of what is compiled");

        // fixed, and compiled again from the editor
        check(call("write_editor", { { "sql", QString(both).replace("null end;", "null; end;") }, { "mode", "replace" } }, fake).value("placed_in_editor").toBool()
              && fake.whole.contains("null; end;"), "write_editor in mode replace puts the fix in place of the text");
        toAssistantContext::Compiled fixed = spec;
        fake.compileAnswers << spec << fixed;
        result = call("compile_object", {}, fake);
        check(result.value("all_valid").toBool() && result.value("next").toString().contains("Test it"), "compiled again, all valid, and told to test");

        // what is not a unit is not compiled, and nothing before it either
        fake.compiledUnits.clear();
        check(call("compile_object", { { "sql", "create or replace view v as select 1 x from dual\n/\ndrop table emp" } }, fake).contains("error")
              && fake.compiledUnits.isEmpty(), "a text with something that is no unit is refused whole");
        // a view Oracle refuses outright: where, in the errors' shape
        {
            toAssistantContext::Compiled refused;
            refused.message = "ORA-00904: \"NOPE\": invalid identifier\nerror at SQL position 133 [2.15]:";
            fake.compileAnswers.clear();
            fake.compileAnswers << refused;
            const QJsonObject view = call("compile_object", { { "sql", "create or replace view v as\nselect nope from dual" } }, fake);
            const QJsonObject first = view.value("compiled").toArray().at(0).toObject().value("errors").toArray().at(0).toObject();
            check(first.value("line").toInt() == 2 && first.value("position").toInt() == 15
                  && first.value("text").toString().startsWith("ORA-00904"), "a view refused gives its error as line, position and text");
            fake.compiledUnits.clear();
            fake.compiledSql.clear();
        }
        // no copy of the old source: refused, or compiled at the user's word
        {
            toAssistantContext::Compiled refused;
            refused.noCopy = "disk full";
            refused.message = "not compiled: no copy (disk full)";
            fake.compileAnswers << refused;
            const QJsonObject no = call("compile_object", {}, fake);
            check(fake.compiledUnits.size() == 1 && !no.value("all_valid").toBool() && no.value("next").toString().contains("Do not try it another way")
                  && no.value("compiled").toArray().at(0).toObject().value("error").toString().contains("disk full"),
                  "without a copy of the old source TOra's refusal ends it, and the agent is told not to go around it");
            toAssistantContext::Compiled anyway = spec;
            anyway.noCopy = "disk full";
            anyway.askedUser = true;
            fake.compileAnswers << anyway << body;
            const QJsonObject entry = call("compile_object", {}, fake).value("compiled").toArray().at(0).toObject();
            check(entry.value("status").toString() == "VALID" && entry.contains("previous_source_saved") && !entry.value("previous_source_saved").toBool()
                  && entry.value("no_copy_because").toString() == "disk full", "compiled without a copy: the agent is told that it cannot be undone");
            const QJsonObject around = call("execute_statement", { { "sql", "create or replace view v as select 1 x from dual" }, { "reason", "x" } }, fake);
            check(around.value("error").toString().contains("compile_object"), "Oracle: code does not go through execute_statement");
            check(toAssistantTools::withoutReplace("-- new\nCreate or\n replace force view v as select 'or replace' x from dual")
                  == "-- new\nCreate   \n         force view v as select 'or replace' x from dual"
                  && toAssistantTools::withoutReplace("create view v as select 1 x from dual") == "create view v as select 1 x from dual",
                  "OR REPLACE left out, everything else at its place");
            fake.compiledUnits.clear();
            fake.compiledSql.clear();
        }
        // the user says no to the spec: the body is not tried
        toAssistantContext::Compiled no;
        no.declined = true;
        fake.compileAnswers.clear();
        fake.compileAnswers << no;
        result = call("compile_object", {}, fake);
        check(fake.compiledUnits.size() == 1 && result.value("compiled").toArray().at(0).toObject().value("declined_by_user").toBool()
              && !result.value("all_valid").toBool(), "a no to the first unit ends it");
        fake.whole.clear();
        check(call("compile_object", {}, fake).contains("error"), "nothing in the editor, nothing to compile");

        // the other editor tools
        check(call("open_tab", { { "sql", "select 1 from dual" } }, fake).value("opened").toBool() && fake.tabsOpened == 1 && fake.whole == "select 1 from dual", "open_tab");
        call("write_editor", { { "sql", "-- more" }, { "mode", "insert" } }, fake);
        check(fake.whole.endsWith("<cursor>-- more"), "write_editor at the cursor");
        fake.selected = "1";
        call("write_editor", { { "sql", "2" }, { "mode", "replace_selection" } }, fake);
        check(fake.whole.startsWith("select 2 from dual"), "write_editor in place of the selection");
        check(call("write_editor", { { "sql", "x" }, { "mode", "sideways" } }, fake).contains("error"), "an unknown mode is refused");
        check(call("save_editor_to_file", { { "path", "pkg/p.pks" } }, fake).value("saved_as").toString() == "/home/u/project/pkg/p.pks"
              && call("save_editor_to_file", { { "path", "../x" } }, fake).contains("error"), "save_editor_to_file, inside the project folder only");

        result = call("get_context", {}, fake);
        check(result.value("connection_type").toString() == "Development" && result.value("ceiling").toString().contains("only before what could lose data or code for good")
              && result.value("editor_tabs").toArray().size() == 1 && result.value("project_folder").toString() == "/home/u/project", "get_context: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(300));
        fake.connectionType = toAssistantContext::Production;
        check(call("get_context", {}, fake).value("ceiling").toString().contains("every change"), "get_context on production names the ceiling");

        // run_script: the splitter
        const QString package = "create or replace package p as\n  procedure a;\n  x constant varchar2(10) := 'a;b';\nend p;\n/\n"
                                "create or replace package body p as\n  procedure a is\n  begin\n    if 1 = 1 then\n      null;\n    end if;\n  end;\nend p;\n/\n";
        QStringList cutUp = splitScript(package);
        check(cutUp.size() == 2 && cutUp[0].startsWith("create or replace package p") && cutUp[0].endsWith("end p;")
              && cutUp[1].startsWith("create or replace package body p") && cutUp[1].endsWith("end p;") && cutUp[1].contains("end if;"),
              QString("a package and its body are two statements, whole: %1 pieces").arg(cutUp.size()));
        const QString nested = "declare\n  n number := 0;\nbegin\n  for i in 1 .. 3 loop\n    begin\n      if i > 1 then\n        n := n + i;\n      end if;\n"
                               "    exception when others then null;\n    end;\n  end loop;\n  dbms_output.put_line(n);\nend;\n/";
        cutUp = splitScript(nested);
        check(cutUp.size() == 1 && cutUp[0].startsWith("declare") && cutUp[0].endsWith("end;") && cutUp[0].count(';') == 8,
              QString("a block with nested BEGIN, IF and END IF is one statement: %1 pieces").arg(cutUp.size()));
        const QString trigger = "create or replace trigger emp_biu\nbefore insert or update on emp\nfor each row\nbegin\n"
                                "  :new.ename := upper(:new.ename);\n  if :old.sal > :new.sal then\n    raise_application_error(-20001, 'no; never');\n  end if;\nend;\n/\n"
                                "select count(*) from emp;";
        cutUp = splitScript(trigger);
        check(cutUp.size() == 2 && cutUp[0].contains(":new.ename := upper(:new.ename);") && cutUp[0].endsWith("end;") && cutUp[1] == "select count(*) from emp",
              QString("a trigger with :new and :old is one statement, the query after it another: %1 pieces").arg(cutUp.size()));
        cutUp = splitScript("-- set up\ninsert into t values (1, 'a;b', q'[it's; here]');\nupdate t set a = 2 /* not; yet */ where b = \"odd;name\";\n\n"
                            "begin\n  null;\nend;\n/\ndelete from t\n/\nselect 1 from dual; select 2 from dual\n-- the end\n");
        check(cutUp.size() == 6 && cutUp[0].endsWith("q'[it's; here]')") && cutUp[1].startsWith("update t") && cutUp[1].endsWith("\"odd;name\"")
              && cutUp[2] == "begin\n  null;\nend;" && cutUp[3] == "delete from t" && cutUp[4] == "select 1 from dual" && cutUp[5].startsWith("select 2 from dual"),
              QString("statements end at their semicolon or a slash line; a semicolon in a text, a comment or a quoted name ends nothing: %1 pieces: %2")
              .arg(cutUp.size()).arg(cutUp.join(" | ")));
        check(splitScript("").isEmpty() && splitScript("-- nothing\n/* at all */\n").isEmpty() && splitScript("select 10/2 from dual").size() == 1,
              "nothing, comments alone, and a slash that divides");

        // run_script: only what is passed, never the editor; no DDL
        fake.whole = "drop table everything";
        toAssistantContext::ScriptStatement first, second;
        first.sql = "insert into t values (1)";
        first.ok = true;
        first.message = "1 row(s) processed";
        second.sql = "begin dbms_output.put_line('hi'); end;";
        second.ok = true;
        second.output = "hi\n";
        fake.scriptAnswer.statements << first << second;
        result = call("run_script", { { "script", "insert into t values (1);\nbegin dbms_output.put_line('hi'); end;\n/" }, { "reason", "try it" } }, fake);
        check(fake.scripts.size() == 1 && fake.scripts[0] == "try it|insert into t values (1)\n====\nbegin dbms_output.put_line('hi'); end;"
              && result.value("all_ok").toBool() && result.value("statements").toArray().size() == 2
              && result.value("statements").toArray().at(1).toObject().value("dbms_output").toString() == "hi\n"
              && !result.value("statements").toArray().at(0).toObject().contains("dbms_output")
              && result.value("note").toString().contains("Nothing was committed"), "run_script: each statement as passed, its status and its own output");
        call("run_script", { { "sql", "delete from t;" }, { "reason", "the other name" } }, fake);
        check(fake.scripts.size() == 2 && fake.scripts[1] == "the other name|delete from t", "the script is taken under the name sql too");
        const qsizetype ranBefore = fake.scripts.size();
        check(call("run_script", { { "reason", "x" } }, fake).value("error").toString().contains("no script given") && fake.scripts.size() == ranBefore,
              "without a script nothing is run: the editor's text is not taken in its place");
        for (const char *refused : { "create or replace package p as end;\n/", "insert into t values (1);\ncreate table x (a number);",
                                     "drop table t;", "update t set a = 1;\ncommit;", "truncate table t", "create or replace view v as select 1 x from dual;" })
            check(call("run_script", { { "script", refused }, { "reason", "x" } }, fake).contains("error"), QString("run_script refuses: %1").arg(QString(refused).simplified()));
        check(fake.scripts.size() == ranBefore, "and none of those reached the database");
        check(!call("run_script", { { "script", "alter session set nls_date_format = 'YYYY-MM-DD';\nselect sysdate from dual;" }, { "reason", "x" } }, fake).contains("error"),
              "ALTER SESSION is no DDL and may be in a script");
        fake.scriptAnswer = toAssistantContext::Script();
        fake.scriptAnswer.refused = "there is no worksheet";
        check(call("run_script", { { "script", "delete from t;" }, { "reason", "x" } }, fake).value("error").toString().contains("no worksheet"), "a refusal of TOra's says why");
    }

    // Everything a user can click: listed, triggered, and what is never triggered
    {
        Fake fake;
        const auto action = [](const char *id, const char *path, const char *text, bool enabled = true)
        {
            toAssistantContext::GuiAction a;
            a.id = id;
            a.path = path;
            a.text = text;
            a.enabled = enabled;
            return a;
        };
        fake.gui << action("file.commit_connection", "File", "Commit Connection") << action("file.rollback_connection", "File", "Rollback Connection")
                 << action("file.close_connection", "File", "Close Connection") << action("file.new_connection", "File", "New Connection")
                 << action("file.quit", "File", "Quit") << action("tool.browser.drop_table", "Tool in front (Schema Browser)", "Drop table")
                 << action("tool.session.kill_session", "Tool in front (Sessions)", "Kill session")
                 << action("tools.schema_browser", "Tools", "Schema Browser") << action("tool.sql_editor.explain_plan", "Tool in front (SQL Editor)", "Explain plan")
                 << action("edit.undo", "Edit", "Undo", false) << action("edit.preferences", "Edit", "Preferences");
        fake.gui[7].shortcut = "F3";
        QJsonObject result = call("list_actions", {}, fake);
        check(result.value("actions").toArray().size() == 11, "list_actions lists them all");
        const QJsonObject browser = result.value("actions").toArray().at(7).toObject();
        check(browser.value("id").toString() == "tools.schema_browser" && browser.value("where").toString() == "Tools" && browser.value("key").toString() == "F3"
              && !browser.contains("not_for_you") && result.value("actions").toArray().at(0).toObject().value("not_for_you").toBool()
              && result.value("actions").toArray().at(9).toObject().value("enabled").toBool(true) == false,
              "list_actions: id, where, key; what is disabled and what is not for the agent is marked");
        check(call("list_actions", { { "words", "explain plan" } }, fake).value("actions").toArray().size() == 1
              && call("list_actions", { { "words", "zebra" } }, fake).value("actions").toArray().isEmpty(), "list_actions narrowed by words");

        fake.triggerAnswer.done = true;
        result = call("trigger_action", { { "id", "tools.schema_browser" } }, fake);
        check(result.value("done").toBool() && fake.triggeredIds == QStringList { "tools.schema_browser" } && !result.contains("dialog_open"), "trigger_action does it");
        fake.triggerAnswer.dialog = "Preferences";
        result = call("trigger_action", { { "id", "edit.preferences" } }, fake);
        check(result.value("dialog_open").toString() == "Preferences" && result.value("note").toString().contains("read_dialog"), "a dialog that opened is told, not waited for, and read_dialog named");
        const qsizetype before = fake.triggeredIds.size();
        for (const char *refused : { "file.commit_connection", "file.rollback_connection", "file.close_connection", "file.new_connection", "file.quit",
                                     "tool.browser.drop_table", "tool.session.kill_session" })
            check(call("trigger_action", { { "id", refused } }, fake).value("error").toString().startsWith("not done"), QString("trigger_action refuses %1").arg(refused));
        check(call("trigger_action", { { "id", "no.such" } }, fake).value("error").toString().contains("list_actions")
              && fake.triggeredIds.size() == before, "nor what is not there; none of these reached TOra");
        // whether an action applies is judged where it is carried out, when its state has caught up with the editor
        fake.triggerAnswer = toAssistantContext::Triggered();
        fake.triggerAnswer.message = "\"Edit > Undo\" is disabled just now: nothing to undo";
        check(call("trigger_action", { { "id", "edit.undo" } }, fake).value("error").toString().contains("disabled")
              && fake.triggeredIds.size() == before + 1, "a disabled action is refused with its reason by TOra itself");
        fake.triggerAnswer = toAssistantContext::Triggered();
        fake.triggerAnswer.done = true;
        fake.triggerAnswer.said = "There is no PL/SQL block at the cursor to debug";
        result = call("trigger_action", { { "id", "tools.schema_browser" } }, fake);
        check(result.value("status_line").toString().contains("no PL/SQL block"), "what the status line said comes back with the answer");
        // nothing of the user's at work: said so, and no statement is sent
        {
            const qsizetype before = fake.ran.size();
            const QJsonObject idle = call("running_statement", {}, fake);
            check(idle.contains("running") && !idle.value("running").toBool() && fake.ran.size() == before,
                  "running_statement says that nothing runs, and asks the database nothing");
        }
        using toAssistantTools::actionRefused;
        check(actionRefused(action("x", "Tools", "Schema Browser")).isEmpty() && actionRefused(action("x", "Edit", "Search Replace")).isEmpty()
              && actionRefused(action("x", "File", "Stop Sampling")).isEmpty() && !actionRefused(action("x", "Tool", "Truncate table")).isEmpty()
              // a statement that runs is the user's to stop
              && !actionRefused(action("x", "File", "Stop All Queries")).isEmpty() && !actionRefused(action("x", "SQL Editor", "Stop execution")).isEmpty()
              && !actionRefused(action("file.change_connection", "File", "Change")).isEmpty(), "the rules refuse by what an action says or is called, and not more");
        check(!actionRefused(action("tool.worksheet.run_current_saved_sql", "SQL Editor", "Run current saved SQL")).isEmpty()
              && !actionRefused(action("tool.worksheet.run_current_saved_sql.counts", "SQL Editor > Run current saved SQL", "Counts")).isEmpty()
              && actionRefused(action("tool.worksheet.run_current_saved_sqlx", "SQL Editor", "Other")).isEmpty(),
              "the saved SQL menu and its entries are not for the assistant");
        check(!actionRefused(action("fileImportConnections", "File", "Import Connections...")).isEmpty()
              && !actionRefused(action("fileExportConnections", "File", "Export Connections...")).isEmpty(),
              "the saved connections are not read in or written out for the assistant");
        check(!actionRefused(action("security.lock_the_role_may_not_log_in_nologin", "Tool in front (Security Manager)",
                                    "Lock: the role may not log in (NOLOGIN)")).isEmpty()
              && !actionRefused(action("security.unlock_the_role_may_log_in_login", "Tool in front (Security Manager)",
                                       "Unlock: the role may log in (LOGIN)")).isEmpty()
              && !actionRefused(action("security.when_the_password_expires_valid_until", "Tool in front (Security Manager)",
                                       "When the password expires (VALID UNTIL)...")).isEmpty()
              && actionRefused(action("security.set_the_password", "Tool in front (Security Manager)", "Set the password...")).isEmpty(),
              "PostgreSQL's Security Manager: lock, unlock and expiry are the user's");

        // An action that executes what is in the editor is held to the rules of execute_statement and run_script
        using toAssistantTools::actionExecutes;
        check(actionExecutes(action("tool.sql_editor.execute_current_statement", "Tool in front (SQL Editor)", "Execute current statement"))
              && actionExecutes(action("tool.sql_editor.execute_all_statements", "Tool in front (SQL Editor)", "Execute all statements"))
              && actionExecutes(action("tool.sql_editor.run_script", "Tool in front (SQL Editor)", "Run script"))
              && actionExecutes(action("tool.sql_editor.refresh", "Tool in front (SQL Editor)", "Refresh"))
              && actionExecutes(action("tool.plsql_editor.compile", "Tool in front (PL/SQL Editor)", "Compile"))
              && actionExecutes(action("tool.sql_editor.actual_plan", "Tool in front (SQL Editor)", "Actual plan"))
              && !actionExecutes(action("tool.sql_editor.explain_plan", "Tool in front (SQL Editor)", "Explain plan"))
              && !actionExecutes(action("tool.sql_editor.describe", "Tool in front (SQL Editor)", "Describe under cursor"))
              && !actionExecutes(action("tools.schema_browser", "Tools", "Schema Browser")) && !actionExecutes(action("edit.search_replace", "Edit", "Search Replace")),
              "which actions execute the editor's text");
        check(!toAssistantTools::actionRefused(action("editor.run_current_saved_sql.delete_from_emp", "Editor > Run current saved SQL", "delete from emp;")).isEmpty()
              && toAssistantTools::actionRefused(action("editor.insert_current_saved_sql.delete_from_emp", "Editor > Insert current saved SQL", "delete from emp;")).isEmpty(),
              "an entry of Run current saved SQL is not for the agent (it runs unchecked); Insert saved is");
        for (const char *text : { "Take tablespace offline", "Set tablespace to read only", "Allow read write access to tablespace",
                                  "Set tablespace default to no logging", "Modify tablespace", "Modify file", "Create new tablespace",
                                  "Add datafile to tablespace", "Move datafile" })
            check(!toAssistantTools::actionRefused(action("tool.storage.x", "Tool in front (Storage Manager)", text)).isEmpty(),
                  QString("the Storage Manager's \"%1\" is not for the agent").arg(text));
        check(toAssistantTools::actionRefused(action("tool.storage.update", "Tool in front (Storage Manager)", "Update")).isEmpty()
              && toAssistantTools::actionRefused(action("tool.storage.t", "Tool in front (Storage Manager)", "Show tablespaces or just datafiles.")).isEmpty(),
              "and what only shows the storage is");
        {
            toAssistantContext::GuiAction load = action("browserLoadCode", "Tool in front (Schema Browser)", "Load in PL/SQL Editor");
            load.tooltip = "Open the code chosen in the PL/SQL Editor, to change and compile it there (also by a double click)";
            check(!actionExecutes(load) && toAssistantTools::actionRefused(load).isEmpty()
                  && !toAssistantTools::actionRefused(action("browserCompileCode", "Tool in front (Schema Browser)", "Compile")).isEmpty(),
                  "what a tooltip says the user may do next does not count; the browser's Compile points to compile_object");
        }
        check(!actionExecutes(action("tool.sql_editor.clear_execution_log", "Tool in front (SQL Editor)", "Clear execution log"))
              && !actionExecutes(action("tool.sql_editor.gather", "Tool in front (SQL Editor)", "Gather session statistic of execution"))
              && !actionExecutes(action("tool.browser.refresh", "Tool in front (Schema Browser)", "Refresh"))
              && actionExecutes(action("toolbar.run_current_saved_sql", "Toolbar", "Run current saved SQL"))
              && actionExecutes(action("tool.sql_editor.run_current_saved_sql", "Tool in front (SQL Editor)", "Run current saved SQL"))
              && actionExecutes(action("tool.sql_editor.reexecute", "Tool in front (SQL Editor)", "Re-execute Last Statement")),
              "not what only speaks of executing, and the same wherever the action is listed");
        check(!actionRefused(action("session.end_all_connections", "Session", "End All Connections")).isEmpty()
              && !actionRefused(action("x", "Session > Database sessions of this connection > Session 2786", "Close this database session")).isEmpty()
              && !actionRefused(action("x", "Session > Database sessions of this connection > Session 2786", "Cancel the statement of this database session")).isEmpty(),
              "ending connections and database sessions is refused too");
        check(!actionRefused(action("security.save_changes", "Toolbar", "Save changes")).isEmpty()
              && !actionRefused(action("x", "Toolbar", "Apply changes to system")).isEmpty()
              && !actionExecutes(action("pl_sql_editor.refresh", "Toolbar", "Refresh"))
              && !actionExecutes(action("tool.plsqleditor.refresh", "Tool in front (PL/SQL Editor)", "Refresh list"))
              && actionExecutes(action("tool.sql_editor.refresh", "Tool in front (SQL Editor)", "Refresh")),
              "saving changes in a tool is refused; Refresh executes in the SQL Editor only, not in the PL/SQL Editor");
        using toAssistantTools::actionBulk;
        check(actionBulk(action("x", "Toolbar", "Recompile all invalid")) && actionBulk(action("x", "Toolbar", "Start analyzing"))
              && actionBulk(action("x", "Toolbar", "Start reversing")) && actionBulk(action("x", "Toolbar", "Perform defined extraction"))
              && !actionBulk(action("x", "Toolbar", "Refresh list")) && !actionBulk(action("x", "Database", "Invalid Objects"))
              && !actionBulk(action("x", "Tool in front (SQL Editor)", "Execute current statement")),
              "what works on many objects at once is known by what it says");
        fake.gui << action("tool.invalid.recompile_all_invalid", "Tool in front (Invalid Objects)", "Recompile all invalid");
        fake.askedFor.clear();
        check(call("trigger_action", { { "id", "tool.invalid.recompile_all_invalid" } }, fake).value("done").toBool() && fake.askedFor == QList<bool> { true }
              && call("list_actions", { { "words", "recompile" } }, fake).value("actions").toArray().at(0).toObject().contains("asks_user"),
              "for such an action TOra is told to ask the user first, on any connection, and list_actions says so");
        fake.gui << action("tool.sql_editor.execute_current_statement", "Tool in front (SQL Editor)", "Execute current statement");
        check(call("list_actions", { { "words", "execute current" } }, fake).value("actions").toArray().at(0).toObject().value("destructive").toBool()
              && !call("list_actions", { { "words", "explain plan" } }, fake).value("actions").toArray().at(0).toObject().contains("destructive"),
              "list_actions marks them destructive, and Explain plan not");
        const qsizetype ranBefore = fake.triggeredIds.size();
        for (const char *text : { "drop table emp", "create or replace package p as end;\n/", "update emp set sal = 1;\ncommit;", "select * from emp for update",
                                  "insert into t values (1);\ntruncate table t;", "" })
        {
            fake.whole = text;
            check(call("trigger_action", { { "id", "tool.sql_editor.execute_current_statement" } }, fake).value("error").toString().contains("not run this way"),
                  QString("Execute is refused with this in the editor: '%1'").arg(QString(text).simplified()));
        }
        check(fake.triggeredIds.size() == ranBefore, "and none of that was executed");
        fake.whole = "update emp set sal = sal * 2 where empno = 1;\nselect count(*) from emp;";
        check(call("trigger_action", { { "id", "tool.sql_editor.execute_current_statement" } }, fake).value("done").toBool()
              && fake.lastRuns == (QStringList { "update emp set sal = sal * 2 where empno = 1", "select count(*) from emp" }),
              "DML and queries may be executed; what will run is handed on, for the dialog on a production connection");
        fake.whole = "drop table emp;\nselect 1 from dual;";
        fake.selected = "select 1 from dual";
        check(call("trigger_action", { { "id", "tool.sql_editor.execute_current_statement" } }, fake).value("done").toBool() && fake.lastRuns == QStringList { "select 1 from dual" },
              "with a selection it is the selection that is judged, as it is the selection that runs");
        fake.selected.clear();
        fake.whole = "drop table emp";
        check(call("trigger_action", { { "id", "tool.sql_editor.explain_plan" } }, fake).value("done").toBool() && fake.lastRuns.isEmpty(),
              "an action that executes nothing is not held to the editor's text");

        // the grid that shows
        check(call("read_results", {}, fake).contains("error"), "read_results without a grid says so");

        result = call("screenshot", { { "what", "tool" }, { "path", "shots/browser" } }, fake);
        check(result.value("saved_as").toString() == "/home/u/project/shots/browser.png" && result.value("width").toInt() == 1200
              && fake.pictured == QStringList { "tool:shots/browser.png" }, "screenshot writes a PNG of what was asked for into the project folder");
        check(call("screenshot", {}, fake).value("saved_as").toString().contains("/screenshots/tora-") && fake.pictured.last().startsWith("window:")
              && call("screenshot", { { "what", "desktop" } }, fake).contains("error"), "by default the window under a name with the time; nothing but TOra");

        // The debugger and the Test tab: driven on Development and Test, the user's alone on Production; their Commit never
        {
            const auto dbg = [&](const char *id, const char *text) { return action(id, "Tool in front (PL/SQL Debugger)", text); };
            using toAssistantTools::actionRefused;
            check(actionRefused(dbg("debuggerResume", "Resume"), toAssistantContext::Development).isEmpty()
                  && actionRefused(dbg("debuggerStepInto", "Step Into"), toAssistantContext::Test).isEmpty()
                  && !actionRefused(dbg("debuggerResume", "Resume"), toAssistantContext::Production).isEmpty()
                  && !actionRefused(dbg("debuggerResume", "Resume")).isEmpty()
                  && !actionRefused(dbg("routineTestRun", "Run"), toAssistantContext::Production).isEmpty()
                  && actionRefused(dbg("routineTestRun", "Run"), toAssistantContext::Development).isEmpty()
                  && !actionRefused(dbg("debuggerCommit", "Commit"), toAssistantContext::Development).isEmpty()
                  && !actionRefused(dbg("routineTestRollback", "Rollback"), toAssistantContext::Development).isEmpty(),
                  "the debugger is driven on Development and Test, never on Production or without a type; its Commit and Rollback never");
            check(toAssistantTools::actionStartsRun(dbg("worksheetDebug", "Debug")) && toAssistantTools::actionStartsRun(dbg("debuggerRun", "Run..."))
                  && !toAssistantTools::actionStartsRun(dbg("debuggerStepOver", "Step Over")) && !toAssistantTools::actionStartsRun(dbg("debuggerRunToCursor", "Run to Cursor")),
                  "what starts a run is told from what steps one");
            check(!toAssistantTools::actionExecutes(dbg("debuggerStop", "Stop")) && !toAssistantTools::actionExecutes(dbg("browserTestCode", "Test"))
                  && !toAssistantTools::actionExecutes(dbg("debuggerRun", "Run...")) && toAssistantTools::actionExecutes(dbg("worksheetDebug", "Debug")),
                  "the debugger's own actions and Test are not judged by the editor's text; Debug in the SQL Editor is");
        }

        // Dialogs: read, and backed out of, never agreed to
        using toAssistantTools::dialogAnswerRefused;
        // a script's error question: Continue runs more statements, so only Stop backs out
        check(dialogAnswerRefused({ "Create", "Don't Create" }, "Don't Create").isEmpty()
              && dialogAnswerRefused({ "Create", QString::fromUtf8("Don\u2019t Create") }, QString::fromUtf8("Don\u2019t Create")).isEmpty()
              && dialogAnswerRefused({ "Build Now", "Not now" }, "Not now").isEmpty()
              && !dialogAnswerRefused({ "Create", "Don't Create" }, "Create").isEmpty()
              && !dialogAnswerRefused({ "Save", "Don't Save", "Cancel" }, "Don't Save").isEmpty(),
              "a refusal that names what it refuses is a way out, unless a Cancel is there");
        check(dialogAnswerRefused({ "Stop", "Continue" }, "Stop").isEmpty() && !dialogAnswerRefused({ "Stop", "Continue" }, "Continue").isEmpty(),
              "of Stop and Continue only Stop may be pressed");
        check(dialogAnswerRefused({ "Yes", "No" }, "No").isEmpty() && !dialogAnswerRefused({ "Yes", "No" }, "Yes").isEmpty()
              && dialogAnswerRefused({ "OK" }, "ok").isEmpty() && !dialogAnswerRefused({ "OK", "Cancel" }, "OK").isEmpty()
              && dialogAnswerRefused({ "OK", "Cancel" }, "Cancel").isEmpty()
              && !dialogAnswerRefused({ "Save", "Discard", "Cancel" }, "Discard").isEmpty() && !dialogAnswerRefused({ "Save", "Discard", "Cancel" }, "Save").isEmpty()
              && dialogAnswerRefused({ "Save", "Discard", "Cancel" }, "Cancel").isEmpty()
              // the question to save a tab the agent opened and nobody else wrote in: Discard is its own, Save never
              && dialogAnswerRefused({ "Save", "Discard", "Cancel" }, "Discard", true).isEmpty()
              && !dialogAnswerRefused({ "Save", "Discard", "Cancel" }, "Save", true).isEmpty()
              && !dialogAnswerRefused({ "Yes", "No", "Cancel" }, "No").isEmpty() && dialogAnswerRefused({ "Yes", "No", "Cancel" }, "Cancel").isEmpty()
              && dialogAnswerRefused({ "Reset", "Close" }, "Close").isEmpty() && !dialogAnswerRefused({ "Reset", "Close" }, "Reset").isEmpty()
              && !dialogAnswerRefused({ "Do it", "Don't" }, "Do it").isEmpty() && dialogAnswerRefused({ "Do it", "Don't" }, "Don't").isEmpty()
              && !dialogAnswerRefused({ "Yes", "No" }, "Maybe").isEmpty(),
              "an agent may press the button that backs out of a dialog, and no other");
        check(!call("read_dialog", {}, fake).value("open").toBool() && call("answer_dialog", { { "button", "No" } }, fake).contains("error"),
              "without a dialog there is nothing to read or answer");
        fake.dialog.open = true;
        fake.dialog.title = "Plan table doesn't exist";
        fake.dialog.text = "Should TOra try to create it?";
        fake.dialog.buttons = QStringList { "Yes", "No" };
        result = call("read_dialog", {}, fake);
        check(result.value("open").toBool() && result.value("text").toString().contains("create") && result.value("buttons").toArray().size() == 2
              && result.value("yours_to_answer").toArray() == QJsonArray { "No" }, "read_dialog gives the question, the buttons and which one is the agent's");
        check(call("answer_dialog", { { "button", "Yes" } }, fake).value("error").toString().startsWith("not done") && fake.pressed.isEmpty(),
              "answer_dialog does not agree to create something");
        check(call("answer_dialog", { { "button", "No" } }, fake).value("done").toBool() && fake.pressed == QStringList { "No" }, "it backs out");
        fake.dialog.gate = true;
        fake.pressed.clear();
        check(call("read_dialog", {}, fake).value("yours_to_answer").toString().startsWith("none")
              && call("answer_dialog", { { "button", "No" } }, fake).value("error").toString().startsWith("not done") && fake.pressed.isEmpty(),
              "TOra's own question about the agent is not the agent's to answer, not even with No");
        fake.dialog = toAssistantContext::Dialog();
        fake.grid.ok = true;
        fake.grid.columns = QStringList { "ACCOUNT_ID", "OPENED" };
        fake.grid.rows = { { "1000000001", "2017-01-01" }, { "1000000002", "" }, { "1000000003", "2017-05-22" } };
        fake.grid.loaded = 3;
        result = call("read_results", { { "max_rows", 2 } }, fake);
        check(result.value("columns").toArray().size() == 2 && result.value("row_count").toInt() == 2 && result.value("more_rows_exist").toBool()
              && result.value("rows").toArray().at(1).toArray().at(1).toString().isEmpty(), "read_results: columns, rows up to the limit, null as no text");
        check(call("export_results", { { "path", "out/accounts.csv" } }, fake).value("format").toString() == "CSV" && fake.exported.last() == "csv:out/accounts.csv"
              && call("export_results", { { "path", "a.xml" } }, fake).value("format").toString() == "XML spreadsheet"
              && call("export_results", { { "path", "a.dat" }, { "format", "xlsx" } }, fake).contains("saved_as") && fake.exported.last() == "xlsx:a.dat"
              && call("export_results", { { "path", "a.dat" } }, fake).contains("error"), "export_results: the format by name or by the ending of the path");
        fake.exportNotes = "One cell held control characters.";
        {
            const QJsonObject written = call("export_results", { { "path", "b.xlsx" } }, fake);
            check(written.contains("saved_as") && !written.contains("error") && written.value("changed_to_fit").toString() == fake.exportNotes,
                  "export_results: what was changed to fit a sheet goes with a written file, not as an error");
        }
        fake.exportNotes.clear();

        // DDL of several objects
        fake.answer("ddl", { { "CREATE TABLE X (A NUMBER)" } });
        result = call("generate_ddl", { { "objects", QJsonArray { "table emp", "PACKAGE_BODY hr.pay", "nonsense" } } }, fake);
        const QJsonArray ddl = result.value("ddl").toArray();
        check(ddl.size() == 3 && ddl.at(0).toObject().value("ddl").toString().startsWith("CREATE TABLE") && ddl.at(2).toObject().contains("error")
              && fake.bound.value(0) == (QStringList { "TABLE", "EMP", "SCOTT" }) && fake.bound.value(1) == (QStringList { "PACKAGE_BODY", "PAY", "HR" }),
              "generate_ddl: each object by type, name and schema, in order");
        check(call("generate_ddl", { { "objects", QJsonArray() } }, fake).contains("error"), "generate_ddl wants at least one object");
    }

    // The index itself: its state, a refresh, another schema
    {
        Fake fake;
        fake.indexState.ownSchema = "SCOTT";
        QJsonObject result = call("index_status", {}, fake);
        check(!result.value("exists").toBool() && result.value("note").toString().contains("refresh_index"), "index_status without an index says how to get one");
        fake.indexState.exists = true;
        fake.indexState.schemas = QStringList { "SCOTT" };
        fake.indexState.built = "2026-11-28T05:45:13";
        fake.indexState.bytes = 8552448;
        result = call("index_status", {}, fake);
        check(result.value("schemas_indexed").toArray().size() == 1 && result.value("last_checked").toString() == "2026-11-28T05:45:13"
              && result.value("size_megabytes").toString() == "8.2" && result.value("always_indexed").toString() == "SCOTT",
              "index_status: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)));
        check(call("refresh_index", {}, fake).value("done").toBool() && call("refresh_index", { { "full", true } }, fake).value("done").toBool()
              && fake.refreshed == (QStringList { "changes", "full" }), "refresh_index: what has changed, or everything");
        check(call("add_schema_to_index", { { "schema", "hr" } }, fake).value("result").toString().contains("HR") && fake.refreshed.last() == "add HR",
              "add_schema_to_index takes the name as the database stores it");
        const qsizetype before = fake.refreshed.size();
        check(call("add_schema_to_index", { { "schema", "scott" } }, fake).value("result").toString().contains("already") && fake.refreshed.size() == before,
              "a schema that is indexed is not added again");
        check(call("add_schema_to_index", { { "schema", "" } }, fake).contains("error"), "no schema, no adding");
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

        // which tables have a column: one call
        result = call("find_columns", { { "name", "empno" } }, indexed);
        QJsonObject column = result.value("columns").toArray().at(0).toObject();
        check(indexed.ran.isEmpty() && result.value("columns").toArray().size() == 1 && column.value("table").toString() == "EMP"
              && column.value("type").toString() == "NUMBER(4)" && !column.value("nullable").toBool()
              && column.value("primary_key_position").toString() == "1 of 1" && column.value("indexes").toArray().at(0).toString() == "EMP_PK unique (EMPNO)"
              && !column.contains("foreign_keys") && result.value("summary").toString().contains("1 in a primary key"),
              "find_columns: type, key position and indexes of a column: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(400));
        column = call("find_columns", { { "name", "MGR" } }, indexed).value("columns").toArray().at(0).toObject();
        check(column.value("foreign_keys").toArray().at(0).toObject().value("references").toString() == "SCOTT.EMP (EMPNO)" && !column.contains("primary_key_position"),
              "find_columns: a foreign key with what it points to");
        check(call("find_columns", { { "name", "%" } }, indexed).value("columns").toArray().size() == 2
              && call("find_columns", { { "name", "%" }, { "limit", 1 } }, indexed).value("more_exist").toBool()
              && call("find_columns", { { "name", "nope" } }, indexed).value("columns").toArray().isEmpty(), "find_columns: a pattern, the limit, nothing found");
        check(call("find_columns", { { "name", "M_R" } }, indexed).value("columns").toArray().isEmpty()
              && call("find_columns", { { "name", "M_R%" } }, indexed).value("columns").toArray().size() == 1,
              "find_columns: a plain name is taken as written, a pattern as a pattern");
        check(call("find_columns", { { "name", "empno" }, { "schema", "hr" } }, indexed).value("error").toString().contains("not in the local index")
              && indexed.ran.isEmpty(), "find_columns says when a schema is not indexed");

        // what the index does not hold is asked of the database
        call("describe_table", { { "table", "dual" } }, indexed);
        check(indexed.ran.contains("columns"), "a table the index does not have is asked of the database");
        indexed.ran.clear();
        call("list_objects", { { "schema", "hr" } }, indexed);
        check(indexed.ran == QStringList({ "objects" }), "a schema that is not indexed is asked of the database");

        Fake none;
        check(call("find_columns", { { "name", "empno" } }, none).value("error").toString().contains("no local index"), "find_columns without an index says so");
        check(call("search_schema", { { "words", "emp" } }, none).value("error").toString().contains("no local index"),
              "search_schema without an index says so");
    }

    std::cout << (failures ? "" : "all checks passed\n");
    return failures ? 1 : 0;
}
