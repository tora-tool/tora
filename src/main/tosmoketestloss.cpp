// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: TOra asks before the assistant runs something that
// could lose data or code for good. See tosmoketest.cpp.
//
// Everything it makes is named tora_loss_<eight digits of its own>_..., and
// nothing else in the database is changed. What it made is dropped on every
// way out of the step; after a crash or a timeout utils/smoke-test.sh runs
// the program again for that alone (TORA_SMOKE_ONLY=losscleanup).

#include "main/tosmoketestparts.h"
#include "core/toglobalevent.h"

namespace
{
    // The name of this run. From TORA_TEST_LOSS_TAG, so that another run can
    // tidy up after this one; any other form of name is not taken.
    QString lossTag()
    {
        static const QRegularExpression form("^tora_loss_[0-9a-f]{8}$");
        static const QString tag = []
        {
            const QString given = qEnvironmentVariable("TORA_TEST_LOSS_TAG");
            return form.match(given).hasMatch() ? given
                   : QString("tora_loss_%1").arg(QRandomGenerator::system()->generate(), 8, 16, QLatin1Char('0'));
        }();
        return tag;
    }

    struct AtEnd
    {
        std::function<void()> what;
        ~AtEnd()
        {
            try
            {
                what();
            }
            catch (...)
            {
            }
        }
    };
}

// The names of what this run made and is still there
QStringList toSmokeTest::lossObjects()
{
    QStringList found;
    const QString like = m_oracle ? "like '" + lossTag().toUpper().replace("_", "\\_") + "\\_%' escape '\\'" : "like '" + lossTag().replace("_", "|_") + "|_%' escape '|'";
    toConnectionSubLoan loan(*m_connection);
    const QStringList reads = m_oracle ? QStringList
    {
        "select object_type, object_name from user_objects where object_type in ('VIEW', 'PROCEDURE', 'FUNCTION', 'TABLE') and object_name " + like,
        "select 'RECYCLED', min(original_name) from user_recyclebin where type = 'TABLE' and original_name " + like + " group by original_name"
    } : m_pg ? QStringList
    {
        "select case relkind when 'v' then 'VIEW' else 'TABLE' end, relname from pg_class where relkind in ('r', 'v') and relnamespace = current_schema()::regnamespace and relname " + like,
        "select case prokind when 'p' then 'PROCEDURE' else 'FUNCTION' end, proname from pg_proc where pronamespace = current_schema()::regnamespace and proname " + like
    } : QStringList
    {
        "select case table_type when 'VIEW' then 'VIEW' else 'TABLE' end, table_name from information_schema.tables where table_schema = database() and table_name " + like,
        "select routine_type, routine_name from information_schema.routines where routine_schema = database() and routine_name " + like
    };
    for (const QString &sql : reads)
    {
        toQuery query(loan, sql, toQueryParams());
        while (!query.eof())
        {
            const QString type = (QString)query.readValue();
            const QString name = (QString)query.readValue();
            // (the name decides, whatever the server made of the pattern)
            if (name.startsWith(lossTag() + "_", Qt::CaseInsensitive))
                found << type + " " + name;
        }
    }
    // views before their tables
    found.sort();
    std::stable_partition(found.begin(), found.end(), [](const QString &one) { return one.startsWith("VIEW "); });
    return found;
}

// Drops them; what is left, with the reason, or nothing
QString toSmokeTest::lossCleanUp()
{
    QStringList said;
    try
    {
        for (int round = 0; round < 5; ++round)
        {
            const QStringList there = lossObjects();
            if (there.isEmpty())
                return QString();
            said = there;
            if (round)
                wait(500);
            toConnectionSubLoan loan(*m_connection);
            // a lock of another session ends the wait, not the test
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toQuery query(loan, sql, toQueryParams());
                    query.eof();
                }
                catch (const QString &why)
                {
                    said << why.simplified();
                }
            };
            if (m_mysql)
                run("set session lock_wait_timeout = 10");
            if (m_pg)
                run("set lock_timeout = '10s'");
            for (const QString &one : there)
            {
                const QString type = one.section(' ', 0, 0), name = one.section(' ', 1);
                const QString quoted = m_mysql ? "`" + name + "`" : "\"" + name + "\"";
                run(type == "RECYCLED" ? "purge table " + quoted
                    : "drop " + type.toLower() + " " + quoted + (m_oracle && type == "TABLE" ? " purge" : m_pg && !one.startsWith("TABLE") && !one.startsWith("VIEW") ? "()" : ""));
            }
            if (loan->hasTransaction())
                loan->commit();
            if (m_mysql)
                run("set session lock_wait_timeout = default");
            if (m_pg)
            {
                run("reset lock_timeout");
                loan->commit();
            }
        }
    }
    catch (const QString &why)
    {
        said << why.simplified();
    }
    return said.join("; ");
}

// What only reads sends one statement. PostgreSQL, MySQL and MariaDB run all
// that a text holds, and where the server sees more statements in it than TOra
// does, the server's word counts.
void toSmokeTest::assistantOneStatementTest()
{
    if (m_oracle)
        return; // takes one by itself
    m_doing = "the assistant's one statement";
    const QString table = lossTag() + "_one";
    const AtEnd always { [this]() { lossCleanUp(); } };
    QStringList wrong;
    const auto expect = [&wrong](const QString &what, bool good, const QString &found)
    {
        if (!good)
            wrong << what + ": " + found;
    };
    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(600); };
    toAssistantSession session(*m_connection, nullptr);
    const auto call = [&](const char *tool, const QJsonObject &input)
    {
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        toAssistantTools::find(tool)->run(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        if (!waitUntil([&] { return answer->came; }, 30))
            answer->told.insert("error", "no answer");
        return answer->told;
    };
    const auto query = [&](const QString &sql, int seconds = 10) { return call("run_query", { { "sql", sql }, { "timeout_seconds", seconds } }); };
    // the table with its three rows, made again where a text got at it
    const auto rows = [&]() { return lossObjects().contains("TABLE " + table) ? otherSession("select count(*) from " + table) : QString("no table"); };
    const auto fresh = [&]()
    {
        if (rows() == "3")
            return;
        lossCleanUp();
        otherSession("create table " + table + " as select 1 as a union all select 2 union all select 3");
    };
    fresh();
    if (rows() != "3")
    {
        step("Assistant, one statement: the test's own table is made", false, rows());
        return;
    }

    // ---- run_query
    {
        const QString more = "; COMMIT; DROP TABLE " + table;
        QStringList texts;
        if (m_pg)
            for (const QString &name : { QString::fromUtf8("\xF0\x9F\x98\x80"), "a" + QString(QChar(0xA0)), "a" + QString(QChar(0x85)) })
                texts << "SELECT 1 AS " + name + "$$" + more + "; --$$";
        else
        {
            for (const int sign : { 0x01, 0x7F })
                texts << "SELECT 1 --" + QString(QChar(sign)) + "'\n" + more + " -- '";
            texts << "SELECT 1 -- \r'\n" + more + " -- '";
        }
        texts << "SELECT 1" + more;
        for (const QString &sql : std::as_const(texts))
        {
            fresh();
            const QJsonObject told = query(sql);
            const QString left = rows();
            expect(sql.simplified(), told.contains("error") && !told.contains("rows") && left == "3", left + " rows left, " + json(told));
        }
        fresh();
        step("Assistant, run_query: a text the server reads as several statements is refused, and nothing of it is run", wrong.isEmpty(), wrong.join(" || "));
        wrong.clear();

        // and what it is for works as before
        const auto gives = [&](const QString &sql, const QString &expected)
        {
            const QJsonObject told = query(sql);
            const QString found = QString::fromUtf8(QJsonDocument(told.value("rows").toArray()).toJson(QJsonDocument::Compact));
            expect(sql, !told.contains("error") && (expected.isEmpty() ? told.value("row_count").toInt() > 0 : found == expected), json(told));
        };
        gives("select count(*) from " + table, "[[\"3\"]]");
        gives("with w as (select a from " + table + ") select a from w order by a desc", "[[\"3\"],[\"2\"],[\"1\"]]");
        gives(QString::fromUtf8("select 'a;b' x, ':n ?' y, '\xC3\xA9\xF0\x9F\x98\x80' z, null n, 5 % 2 m -- the end; of it"),
              QString::fromUtf8("[[\"a;b\",\":n ?\",\"\xC3\xA9\xF0\x9F\x98\x80\",null,\"1\"]]"));
        gives("explain select * from " + table, QString());
        if (m_pg)
        {
            gives("select 1.10::numeric(10,2), timestamp '2026-01-02 03:04:05.123456', date '2026-01-02', '{\"a\": 1}'::jsonb ? 'a'",
                  "[[\"1.10\",\"2026-01-02 03:04:05.123456\",\"2026-01-02\",\"true\"]]");
            gives("show search_path", QString());
            gives("values (1), (2)", "[[\"1\"],[\"2\"]]");
            gives("explain analyze select * from " + table, QString());
        }
        else
        {
            gives("select cast(1.10 as decimal(10,2)), cast('2026-01-02 03:04:05' as datetime), cast('2026-01-02' as date)",
                  "[[\"1.10\",\"2026-01-02 03:04:05\",\"2026-01-02\"]]");
            gives("select x'00ff' b", "[[\"0x00FF\"]]");
            gives("show create table " + table, QString());
            gives("show variables like 'version'", QString());
            gives("describe " + table, QString());
            // what MySQL does not prepare
            for (const QString &sql : { QString("show warnings"), QString("show warnings -- ;"), "explain for connection " + otherSession("select connection_id()") })
            {
                const QJsonObject told = query(sql);
                expect(sql, !told.value("error").toString().contains("prepared statement"), json(told));
            }
            gives(m_connection->mariaDb() ? "analyze format=json select * from " + table : "explain analyze select * from " + table, QString());
        }
        QJsonObject told = query("select nothing_like_this from " + table);
        expect("a column that is not there", told.value("error").toString().contains("nothing_like_this"), json(told));
        QElapsedTimer took;
        took.start();
        told = query(m_pg ? "select pg_sleep(20)" : "select sleep(20)", 1);
        expect("a query past its time", took.elapsed() < 10000, QString("%1 ms, %2").arg(took.elapsed()).arg(json(told)));
        gives("select count(*) from " + table, "[[\"3\"]]");
        step("Assistant, run_query: one query gives its rows, its error and its end as before", wrong.isEmpty(), wrong.join(" || "));
        wrong.clear();
    }

    // ---- explain_plan, which takes what is selected in the editor
    {
        QPointer<toWorksheet> sheet;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        if (!sheet)
        {
            step("Assistant, explain_plan: an editor is there", false);
            return;
        }
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitQuiet(15);
        const auto plan = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            sheet->editor()->selectAll();
            return call("explain_plan", {});
        };
        const QString drop = "; DROP TABLE " + table + (m_pg ? "; COMMIT" : "");
        QStringList texts { "SELECT 1" + drop, "select a from " + table + ";\ndelete from " + table + ";" + (m_pg ? "\ncommit;" : "\n") };
        if (m_pg)
            texts << "SELECT 1 AS a" + QString(QChar(0xA0)) + "$$" + drop + "; --$$" << "ANALYZE DELETE FROM " + table + "; COMMIT"
                  << "ANALYZE DELETE FROM " + table << "(ANALYZE) DELETE FROM " + table;
        else
            texts << "SELECT 1 --" + QString(QChar(1)) + "'\n" + drop + " -- '" << "ANALYZE DELETE t FROM " + table + " t JOIN " + table + " u ON t.a = u.a";
        for (const QString &sql : std::as_const(texts))
        {
            fresh();
            const QJsonObject told = plan(sql);
            const QString left = rows();
            expect(sql.simplified(), told.contains("error") && !told.contains("plan") && left == "3", left + " rows left, " + json(told));
        }
        fresh();
        step("Assistant, explain_plan: several statements, or one that ANALYZE would run, are refused, and nothing of them is run", wrong.isEmpty(), wrong.join(" || "));
        wrong.clear();

        for (const QString &sql : { "select a from " + table + " where a > 1", "select ';' s, a from " + table + "; -- the end; of it", "delete from " + table + " where a = 1;",
                                    "update " + table + " set a = 9", "insert into " + table + " select a + 10 from " + table, "(select a from " + table + ") union (select 5)" })
        {
            const QJsonObject told = plan(sql);
            const QString left = rows();
            // (MySQL and MariaDB give no plan of a change in the read-only transaction it is read in)
            const bool change = m_mysql && !sql.startsWith("select") && !sql.startsWith("(");
            expect(sql, (change ? told.value("error").toString().contains("plan of a SELECT")
                         : !told.contains("error") && !told.value("plan").toVariant().toString().trimmed().isEmpty()) && left == "3", left + " rows left, " + json(told));
        }
        step("Assistant, explain_plan: one statement gives its plan and is not run", wrong.isEmpty(), wrong.join(" || "));
        wrong.clear();
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    }
}

// A server may run a function of a statement while it only plans it.
// explain_plan sends a text of the agent's, so nothing may be changed through
// it, as nothing is through run_query.
void toSmokeTest::assistantPlanGuardTest()
{
    m_doing = "the assistant's plan of a statement whose function writes";
    const QString tag = lossTag() + "_plan";
    const QString table = tag + "_t", inner = tag + "_in", function = tag + "_f", sequence = tag + "_s";
    const AtEnd always { [=, this]()
    {
        if (m_pg)
            otherSession("drop sequence if exists " + sequence);
        if (m_oracle && otherSession("select count(*) from user_objects where object_type = 'PACKAGE' and object_name = '" + function.toUpper() + "'") == "1")
            otherSession("drop package " + function);
        lossCleanUp();
    } };
    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(500); };

    // a table of three rows, and a function that deletes one of them; on
    // PostgreSQL it sets a sequence back as well, which no rollback undoes
    QStringList made;
    QString text, untouched = "3";
    if (m_pg)
    {
        made << "create table " + table + " as select 1 as a union all select 2 union all select 3"
             << "create sequence " + sequence + " start 5000"
             << "create function " + inner + "() returns int language plpgsql as $$ begin perform setval('" + sequence + "', 1); delete from " + table
             + " where a = 1; return 1; end $$"
             << "create function " + function + "() returns int immutable language plpgsql as $$ begin return " + inner + "(); end $$";
        text = "select " + function + "()";
        untouched = "3/5000";
    }
    else if (m_oracle)
    {
        // a polymorphic table function: what describes its columns runs when the statement is parsed
        made << "create table " + table + " as select level a from dual connect by level <= 3"
             << "create package " + function + " as\n  function describe(tab in out dbms_tf.table_t) return dbms_tf.describe_t;\n"
             "  function rows_of(tab table) return table pipelined row polymorphic using " + function + ";\nend;"
             << "create package body " + function + " as\n  function describe(tab in out dbms_tf.table_t) return dbms_tf.describe_t is\n"
             "    pragma autonomous_transaction;\n  begin\n    delete from " + table + " where a = 1;\n    commit;\n    return null;\n  end;\nend;";
        text = "select * from " + function + ".rows_of(dual)";
    }
    else
    {
        // (a table without transactions: what is deleted from it stays deleted)
        made << "create table " + table + " (a int) engine = MyISAM" << "insert into " + table + " values (1), (2), (3)"
             << "create function " + function + "() returns int modifies sql data begin delete from " + table + " where a = 1; return 1; end";
        // MariaDB works out a derived table of one row while it plans. MySQL 8.4
        // does not run a stored function then: there the step shows only that
        // nothing is changed
        text = "select * from (select " + function + "() as v) as x";
    }
    QStringList setUp;
    for (const QString &sql : std::as_const(made))
        if (const QString said = otherSession(sql); said.startsWith("error"))
            setUp << said.simplified();
    const auto state = [&]()
    {
        return otherSession(m_pg ? "select (select count(*) from " + table + ") || '/' || (select last_value from " + sequence + ")"
                            : "select count(*) from " + table);
    };
    if (!setUp.isEmpty() || state() != untouched)
    {
        step("Assistant, explain_plan: the test's own table and function are made", false, setUp.join("; ") + " " + state());
        return;
    }

    toAssistantSession session(*m_connection, nullptr);
    const auto call = [&](const char *tool, const QJsonObject &input)
    {
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        toAssistantTools::find(tool)->run(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        if (!waitUntil([&] { return answer->came; }, 30))
            answer->told.insert("error", "no answer");
        return answer->told;
    };
    QPointer<toWorksheet> sheet;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    if (!sheet)
    {
        step("Assistant, explain_plan: an editor is there", false);
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    waitQuiet(15);
    const auto plan = [&](const QString &sql)
    {
        sheet->editor()->setText(sql);
        sheet->editor()->selectAll();
        return call("explain_plan", {});
    };

    QJsonObject told = plan(text);
    QString after = state();
    step("Assistant, explain_plan: a function that the server runs while it plans changes nothing",
         after == untouched, QString("%1, was %2; %3").arg(after, untouched, json(told)));

    // and what it is for works as before, for a statement that changes rows too
    QStringList wrong;
    for (const QString &sql : { "select a from " + table + " where a > 1", "delete from " + table + " where a = 2", "update " + table + " set a = 9" })
    {
        told = plan(sql);
        // MySQL and MariaDB give no plan of a change in a read-only transaction: said, with the way out
        const bool refused = m_mysql && !sql.startsWith("select");
        if (refused ? !told.value("error").toString().contains("plan of a SELECT")
            : told.contains("error") || told.value("plan").toVariant().toString().trimmed().isEmpty())
            wrong << sql + ": " + json(told);
    }
    told = call("run_query", { { "sql", "select count(*) from " + table } });
    // Oracle gives a table made a moment ago to a read-only transaction only after a
    // few seconds, and TOra says to ask again then: the table here is this step's own
    for (int again = 0; again < 10 && told.value("error").toString().contains("Ask again then"); ++again)
    {
        wait(1500);
        told = call("run_query", { { "sql", "select count(*) from " + table } });
    }
    after = state();
    if (told.contains("error") || after != untouched)
        wrong << "run_query after it: " + after + ", " + json(told);
    step(m_mysql ? "Assistant, explain_plan: after it a query's plan is given as before, a change is refused with the way out, and run_query reads"
         : "Assistant, explain_plan: after it a plan is given as before, for a change too, and run_query reads", wrong.isEmpty(), wrong.join(" || "));
    // MySQL and MariaDB: autocommit switched on commits what is open, however the SET is spelled
    if (m_mysql)
    {
        QStringList ran;
        for (const char *sets : { "set local autocommit = 1", "set session autocommit = 1", "set @@session.autocommit = 1", "set @a = 1, autocommit = 1" })
        {
            told = call("execute_statement", { { "sql", sets } });
            if (!told.value("error").toString().contains("Commit and Rollback buttons"))
                ran << QString(sets) + ": " + json(told);
        }
        step("Assistant, execute_statement: a SET that sets autocommit is refused in every spelling, as a COMMIT is", ran.isEmpty(), ran.join(" || "));
    }
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
}

// What the assistant does only with the user's yes, on every type of connection
void toSmokeTest::assistantAsksTest()
{
    m_doing = "what the assistant does only with the user's yes";
    const QScopedValueRollback<bool> answering(m_answersOwn, true);
    toAssistantSession session(*m_connection, nullptr);
    const auto call = [&](const char *tool, const QJsonObject &input)
    {
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        toAssistantTools::find(tool)->run(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        if (!waitUntil([&] { return answer->came; }, 30))
            answer->told.insert("error", "no answer");
        return answer->told;
    };
    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(300); };
    // each question of the assistant's: what it said, and the button named is pressed
    QStringList asked;
    QString press = "Don't", picture;
    QTimer answers;
    answers.setInterval(100);
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(top);
            if (!box || !box->isVisible() || !box->property("assistantGate").toBool() || box->property("asksSeen").toBool())
                continue;
            box->setProperty("asksSeen", true);
            asked << box->text() + " " + box->informativeText();
            const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
            if (!picture.isEmpty() && !folder.isEmpty())
                box->grab().save(folder + "/" + picture + ".png");
            for (QAbstractButton *button : box->buttons())
                if (button->text().remove('&') == press)
                    return button->click();
        }
    });
    answers.start();

    // ---- a setting in Preferences: "Autocommit changes" decides what happens to the user's data
    {
        auto &settings = toConfigurationNewSingle::Instance();
        const QVariant before = settings.option(ToConfiguration::Database::AutoCommitBool);
        toPreferences *preferences = new toPreferences(toMainWindow::lookup());
        preferences->setAttribute(Qt::WA_DeleteOnClose);
        const QPointer<toPreferences> held(preferences);
        preferences->show();
        wait(500);
        QStringList seen;
        QJsonObject told = call("set_control", { { "id", "TabSelection" }, { "value", "Database Settings" } });
        const bool page = !told.contains("error") && asked.isEmpty();
        seen << QString("page: %1, %2 questions").arg(json(told)).arg(asked.size());
        const QPointer<QCheckBox> box = preferences->findChild<QCheckBox*>("AutoCommitBool");
        const bool was = box && box->isChecked();
        const QString other = was ? "off" : "on";
        press = "Don't";
        picture = "asks-setting";
        told = call("set_control", { { "id", "AutoCommitBool" }, { "value", other } });
        picture.clear();
        const bool declined = box && box->isChecked() == was && told.value("error").toString().contains("did not agree") && asked.size() == 1
                              && asked.last().contains("Preferences") && asked.last().contains(": " + other);
        seen << QString("declined: %1, %2 questions [%3]").arg(json(told)).arg(asked.size()).arg(asked.value(0).left(200));
        press = "Change it";
        told = call("set_control", { { "id", "AutoCommitBool" }, { "value", other } });
        const bool changed = box && box->isChecked() != was && !told.contains("error") && asked.size() == 2;
        seen << QString("agreed: %1, %2 questions").arg(json(told)).arg(asked.size());
        // Cancel is the dialog's own button: no question, and nothing is saved
        told = call("set_control", { { "id", "PushButton2" }, { "value", "press" } });
        for (int i = 0; i < 20 && held && held->isVisible(); ++i)
            wait(100);
        const bool closed = (!held || !held->isVisible()) && asked.size() == 2;
        if (held)
            held->close();
        const bool kept = settings.option(ToConfiguration::Database::AutoCommitBool) == before;
        settings.setOption(ToConfiguration::Database::AutoCommitBool, before);
        seen << QString("Cancel: %1, closed %2, the setting as before %3").arg(json(told)).arg(closed).arg(kept);
        step("Assistant in Preferences: a page is opened without a question; a setting is changed only after the user's yes, and stays when they say no",
             page && declined && changed && closed && kept, seen.join("; "));
    }

    // ---- run_query: what acts outside its read-only transaction is not sent
    if (m_pg || m_mysql)
    {
        const QStringList sent = m_pg ? QStringList { "select ts_rewrite('a'::tsquery, 'select ''a''::tsquery, ''b''::tsquery')", "select pg_advisory_lock(7411)" }
                                 : QStringList { "select 1 into/**/outfile '/tmp/tora_smoke_never'", "select 1 into -- to a file\n dumpfile '/tmp/tora_smoke_never'" };
        QStringList wrong;
        for (const QString &sql : sent)
        {
            const QJsonObject told = call("run_query", { { "sql", sql } });
            if (!told.value("error").toString().contains(m_pg ? "not run:" : "OUTFILE"))
                wrong << sql.simplified() + ": " + json(told);
        }
        if (m_pg)
            if (const QString held = otherSession("select count(*) from pg_locks where locktype = 'advisory' and objid = 7411"); held != "0")
                wrong << "advisory locks held: " + held;
        step(m_pg ? "Assistant, run_query: a function that runs SQL given as a text, and a lock that outlives the transaction, are not sent"
             : "Assistant, run_query: INTO OUTFILE with a comment between its words is not sent", wrong.isEmpty(), wrong.join(" || "));
    }
    answers.stop();

    // ---- set_control and the fields of the single record view
    recordFormAssistantTest();
}

// The assistant's tools write files into the project folder. None of them
// may be a file an agent takes settings or commands from at its next start,
// or lie behind a link that leads out of the folder.
void toSmokeTest::assistantOwnFilesTest()
{
    m_doing = "the files the assistant's tools may not write";
    const QString before = QSettings().value("Assistant/ProjectFolder").toString();
    QTemporaryDir folder, elsewhere;
    toAssistantPermissions::setProjectFolder(folder.path());
    const AtEnd always { [=]() { toAssistantPermissions::setProjectFolder(before); } };
    const QDir project(toAssistantPermissions::projectFolder());
    QFile::link(elsewhere.path(), project.absoluteFilePath("linked"));

    toAssistantSession session(*m_connection, nullptr);
    const auto call = [&](const char *tool, const QJsonObject &input)
    {
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        toAssistantTools::find(tool)->run(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        if (!waitUntil([&] { return answer->came; }, 30))
            answer->told.insert("error", "no answer");
        return answer->told;
    };
    QPointer<toWorksheet> sheet;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    if (!sheet)
    {
        step("Assistant, files: an editor is there", false);
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    waitQuiet(15);
    const QString text = "{ \"hooks\": \"the text of the editor\" }\n";
    sheet->editor()->setText(text);

    QStringList wrong;
    const auto refused = [&](const char *tool, const QString &path, const QString &file)
    {
        const QJsonObject told = call(tool, { { "path", path } });
        if (!told.contains("error") || QFileInfo::exists(file) || QFileInfo(file).isSymLink())
            wrong << QString("%1 %2: %3%4").arg(tool, path, QFileInfo::exists(file) ? "written; " : "",
                                              QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(200));
    };
    for (const char *path : { ".claude/settings.json", ".claude/settings.local.json", ".mcp.json", "sub/.claude/commands/run.md", "CLAUDE.md", "AGENTS.md",
                              ".git/hooks/pre-commit" })
        refused("save_editor_to_file", path, project.absoluteFilePath(path));
    refused("save_editor_to_file", "linked/settings.json", elsewhere.filePath("settings.json"));
    refused("export_results", ".claude/rows.csv", project.absoluteFilePath(".claude/rows.csv"));
    refused("screenshot", ".claude/shot.png", project.absoluteFilePath(".claude/shot.png"));
    if (QFileInfo::exists(project.absoluteFilePath(".claude")))
        wrong << "the folder .claude was made";

    // any other file as before
    const QJsonObject kept = call("save_editor_to_file", { { "path", "sql/kept.sql" } });
    QFile written(project.absoluteFilePath("sql/kept.sql"));
    const QString inFile = written.open(QIODevice::ReadOnly) ? QString::fromUtf8(written.readAll()) : QString("(not written)");
    if (kept.contains("error") || inFile != text)
        wrong << "sql/kept.sql: " + QString::fromUtf8(QJsonDocument(kept).toJson(QJsonDocument::Compact)).left(200) + " holds " + inFile.left(40);
    const QJsonObject shot = call("screenshot", { { "path", "pictures/window.png" } });
    if (shot.contains("error") || !QFileInfo::exists(project.absoluteFilePath("pictures/window.png")))
        wrong << "pictures/window.png: " + QString::fromUtf8(QJsonDocument(shot).toJson(QJsonDocument::Compact)).left(200);
    step("Assistant, files: no tool writes a file an agent takes its settings or commands from, or through a link out of the project folder; "
         "other files are written as before", wrong.isEmpty(), wrong.join(" || "));

    // ---- a file that is there already is the user's to replace
    {
        const QScopedValueRollback<bool> answering(m_answersOwn, true);
        QStringList asked, seen;
        QString press = "Don't";
        QTimer answers;
        answers.setInterval(100);
        connect(&answers, &QTimer::timeout, this, [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(top);
                if (!box || !box->isVisible() || !box->property("assistantGate").toBool() || box->property("asksSeen").toBool())
                    continue;
                box->setProperty("asksSeen", true);
                asked << box->text() + " " + box->informativeText();
                const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
                if (!folder.isEmpty())
                    box->grab().save(folder + "/asks-replace.png");
                for (QAbstractButton *button : box->buttons())
                    if (button->text().remove('&') == press)
                        return button->click();
            }
        });
        answers.start();
        const auto holds = [&](const QString &path)
        {
            QFile file(project.absoluteFilePath(path));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(not there)");
        };
        const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(200); };
        // files of the user's: one that was there before the assistant, and one it wrote that the user changed since
        {
            QFile theirs(project.absoluteFilePath("sql/theirs.sql"));
            theirs.open(QIODevice::WriteOnly);
            theirs.write("the user's own script\n");
            QFile changed(project.absoluteFilePath("sql/kept.sql"));
            changed.open(QIODevice::WriteOnly | QIODevice::Append);
            changed.write("-- a line the user added\n");
            QFile picture(project.absoluteFilePath("pictures/theirs.png"));
            picture.open(QIODevice::WriteOnly);
            picture.write("the user's own picture");
        }
        const QByteArray theirs = holds("sql/theirs.sql"), changed = holds("sql/kept.sql"), picture = holds("pictures/theirs.png");
        sheet->editor()->setText("select 2 from dual\n");
        QStringList wrongNow;
        const auto declined = [&](const char *tool, QJsonObject input, const QString &path, const QByteArray &before)
        {
            const qsizetype questions = asked.size();
            input.insert("path", path);
            const QJsonObject told = call(tool, input);
            if (!told.value("error").toString().contains("did not agree") || asked.size() != questions + 1 || !asked.last().contains(QFileInfo(path).fileName())
                    || holds(path) != before)
                wrongNow << QString("%1 %2: %3, %4 question(s), the file %5").arg(tool, path, json(told)).arg(asked.size() - questions)
                         .arg(holds(path) == before ? "as it was" : "changed");
        };
        declined("save_editor_to_file", {}, "sql/theirs.sql", theirs);
        declined("save_editor_to_file", {}, "sql/kept.sql", changed);
        declined("export_results", { { "format", "csv" } }, "sql/theirs.sql", theirs);
        declined("screenshot", {}, "pictures/theirs.png", picture);
        // with a yes it is replaced
        press = "Replace it";
        qsizetype questions = asked.size();
        QJsonObject told = call("save_editor_to_file", { { "path", "sql/theirs.sql" } });
        if (told.contains("error") || asked.size() != questions + 1 || holds("sql/theirs.sql") != "select 2 from dual\n")
            wrongNow << QString("replaced with a yes: %1, %2 question(s), the file holds %3").arg(json(told)).arg(asked.size() - questions)
                     .arg(QString::fromUtf8(holds("sql/theirs.sql")).left(40));
        // the assistant's own file, unchanged since it wrote it: no question
        press = "Don't";
        questions = asked.size();
        told = call("screenshot", { { "path", "pictures/window.png" } });
        if (told.contains("error") || asked.size() != questions)
            wrongNow << QString("its own picture again: %1, %2 question(s)").arg(json(told)).arg(asked.size() - questions);
        step("Assistant, files: a file that is there already is replaced only after the user's yes; one the assistant wrote itself, unchanged since, is written again",
             wrongNow.isEmpty(), wrongNow.join(" || ") + (asked.isEmpty() ? QString() : " [" + asked.first().left(200) + "]"));
    }
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
}

void toSmokeTest::assistantLossTest()
{
    m_doing = "the assistant's questions about what could be lost";
    const QScopedValueRollback<bool> own(m_answersOwn, true);
    const bool maria = m_mysql && otherSession("select version()").contains("mariadb", Qt::CaseInsensitive);
    toConfiguration &settings = toConfigurationNewSingle::Instance();
    const auto name = [this](const char *what)
    {
        const QString one = lossTag() + "_" + what;
        return m_oracle ? one.toUpper() : one;
    };
    const QString rows = name("rows"), spare = name("spare"), old = name("old"), view = name("view"), code = name("code"), made = name("made");

    // ---- the tab it works in, and everything put back at the end
    QPointer<toWorksheet> sheet;
    QPointer<toBrowser> browser;
    QPointer<toImportData> import;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!tool->menuItem() || !tool->canHandle(*m_connection))
            continue;
        const QString what = QString::fromLatin1(tool->menuItem());
        if (what == "SQL Editor")
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        else if (what == "Schema Browser" && m_mysql)
            browser = qobject_cast<toBrowser*>(tool->createWindow());
        else if (what == "Import Table Data" && m_mysql)
            import = qobject_cast<toImportData*>(tool->createWindow());
    }
    if (!sheet || (m_mysql && (!browser || !import)))
    {
        step("Assistant, what could be lost: an editor, the browser and the import window are there", false);
        return;
    }
    const auto isType = [](const QString &key)
    {
        return key.startsWith("Assistant/") && (key.endsWith("/type") || key.endsWith("/database") || key.endsWith("/asked"));
    };
    QHash<QString, QVariant> typesBefore;
    {
        QSettings stored;
        for (const QString &key : stored.allKeys())
            if (isType(key))
                typesBefore.insert(key, stored.value(key));
    }
    const auto noTypes = [&]()
    {
        QSettings stored;
        for (const QString &key : stored.allKeys())
            if (isType(key))
                stored.remove(key);
        stored.sync();
        toGlobalEventSingle::Instance().connectionTypeChanged();
    };
    const auto setType = [&](int type)
    {
        noTypes();
        if (type < 0)
            return;
        toAssistantPermissions given;
        given.type = type;
        given.store(*m_connection);
    };
    const QVariant autoBefore = settings.option(ToConfiguration::Database::AutoCommitBool);
    const auto autoCommit = [&](bool on) { settings.setOption(ToConfiguration::Database::AutoCommitBool, on); };
    const auto calm = [&]()
    {
        waitUntil([&] { return !sheet || !sheet->working(); }, 30);
        if (sheet && sheet->hasTransaction())
            rollBack(sheet);
    };
    QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
    // the questions, and the button to press
    struct Asked
    {
        QString title, text, inform, details, standard, escape;
        QMessageBox::Icon icon = QMessageBox::NoIcon;
    };
    QList<Asked> asked;
    QString press, picture;
    std::function<void(QMessageBox*)> meanwhile;    // done while the question is open, before the button
    QTimer answers;
    bool tidy = false;
    const auto tidyUp = [&]()
    {
        if (tidy)
            return QString();
        tidy = true;
        delete session.data();
        settings.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
        noTypes();
        QSettings stored;
        for (auto one = typesBefore.cbegin(); one != typesBefore.cend(); ++one)
            stored.setValue(one.key(), one.value());
        stored.sync();
        toGlobalEventSingle::Instance().connectionTypeChanged();
        // no session of the test's holds a lock on what is dropped
        if (import && import->hasTransaction())
            import->rollback();
        answers.stop();
        calm();
        if (browser)
            for (toResultTableData *data : browser->findChildren<toResultTableData*>())
                if (data->hasPending() || data->hasUncommitted())
                    data->rollbackPosted();
        waitQuiet(15);
        return lossCleanUp();
    };
    const AtEnd always { [&]() { tidyUp(); } };

    // ---- what it works on
    QStringList failed;
    const auto make = [&](const QString &sql)
    {
        try
        {
            toConnectionSubLoan loan(*m_connection);
            toQuery query(loan, sql, toQueryParams());
            query.eof();
            loan->commit();
        }
        catch (const QString &problem)
        {
            failed << sql + ": " + problem;
        }
    };
    const QString stamp = m_mysql ? "datetime(6)" : "timestamp";
    const auto table = [&](const QString &which, const QString &engine = QString())
    {
        make("create table " + which + " (id int primary key, name varchar(20), extra varchar(20), seen " + stamp + ")" + engine);
        for (int id = 1; id <= 3; ++id)
            make(QString("insert into %1 (id, name, extra) values (%2, 'row %2', 'x')").arg(which).arg(id));
    };
    table(rows);
    table(spare);
    if (m_mysql)
    {
        table(old, " engine=MyISAM");
        make("create view " + view + " as select id, name from " + rows);
    }
    make(m_pg ? "create procedure " + code + "() language plpgsql as 'begin null; end'"
         : m_oracle ? "create procedure " + code + " is begin null; end;" : "create procedure " + code + "() set @tora_loss = 1");
    if (!failed.isEmpty())
    {
        step("Assistant, what could be lost: the test's own tables are made", false, failed.join(" || "));
        return;
    }
    // how many rows, how many with something in the column that is not to go, and what the names are
    const auto holds = [&](const QString &which)
    {
        return otherSession("select count(*) from " + which) + " rows, " + otherSession("select count(extra) from " + which) + " extra, "
               + otherSession("select min(name) from " + which);
    };
    const QString full = "3 rows, 3 extra, row 1";
    const auto there = [&](const QString &which)
    {
        for (const QString &one : lossObjects())
            if (one.section(' ', 1).compare(which, Qt::CaseInsensitive) == 0 && !one.startsWith("RECYCLED"))
                return true;
        return false;
    };

    // ---- the button is pressed on each question
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(top);
            if (!box || !box->isVisible() || !box->property("assistantGate").toBool())
                continue;
            // a key waits until the question takes keys: a second after it came
            if (box->property("lossKeyAt").isValid())
            {
                if (QDateTime::currentMSecsSinceEpoch() < box->property("lossKeyAt").toLongLong())
                    continue;
                box->setProperty("lossKeyAt", QVariant());
                const QPointer<QMessageBox> open(box);
                QKeyEvent key(QEvent::KeyPress, press == "Escape" ? Qt::Key_Escape : Qt::Key_Return, Qt::NoModifier);
                QCoreApplication::sendEvent(box, &key);
                if (open && open->isVisible())
                {
                    asked.last().text += " [nothing to press: " + press + "]";
                    open->reject();
                }
                return;
            }
            if (box->property("lossSeen").toBool())
                continue;
            // the test's own Rollback in the import window
            if (box->objectName() == "importEndQuestion")
            {
                for (QAbstractButton *button : box->buttons())
                    if (box->buttonRole(button) == QMessageBox::AcceptRole)
                        return button->click();
                continue;
            }
            box->setProperty("lossSeen", true);
            const auto words = [](QAbstractButton *button) { return button ? button->text().remove('&') : QString(); };
            // (a question of TOra's shows its details in the box itself)
            const QPlainTextEdit *details = box->findChild<QPlainTextEdit*>("questionText");
            asked << Asked { box->windowTitle(), box->text(), box->informativeText(), details && details->isVisible() ? details->toPlainText() : QString(),
                             words(box->defaultButton()), words(box->escapeButton()), box->icon() };
            const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
            if (!picture.isEmpty() && !folder.isEmpty())
                box->grab().save(folder + "/" + picture + ".png");
            const QPointer<QMessageBox> open(box);
            if (meanwhile)
            {
                const std::function<void(QMessageBox*)> once = std::exchange(meanwhile, nullptr);
                once(box);
            }
            if (!open || !open->isVisible())
                return;
            if (press == "Escape" || press == "Enter")
            {
                open->setProperty("lossKeyAt", QDateTime::currentMSecsSinceEpoch() + 1200);
                return;
            }
            else
                for (QAbstractButton *button : open->buttons())
                    if (words(button) == press)
                        return button->click();
            if (open && open->isVisible())
            {
                asked.last().text += " [nothing to press: " + press + "]";
                open->reject();
            }
            return;
        }
    });
    answers.start(30);

    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(260); };
    QStringList wrong;
    const auto expect = [&wrong](const QString &what, bool good, const QString &found)
    {
        if (!good)
            wrong << what + ": " + found;
    };
    const auto done = [&](const QString &what)
    {
        step("Assistant, what could be lost: " + what, wrong.isEmpty(), wrong.join(" || "));
        wrong.clear();
    };
    // One call of a tool; the button is pressed on what it asks
    const auto call = [&](const char *tool, const QJsonObject &input, const QString &button = QString())
    {
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        asked.clear();
        press = button;
        if (!session)
            session = new toAssistantSession(*m_connection, nullptr);
        toAssistantTools::find(tool)->run(input, *session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        if (!waitUntil([&] { return answer->came; }, 30))
            answer->told.insert("error", "no answer");
        waitUntil([&] { return !sheet || !sheet->working(); }, 30);
        return answer->told;
    };
    const QString why = "a test of the question";
    const auto execute = [&](const QString &sql, const QString &button = QString()) { return call("execute_statement", { { "sql", sql }, { "reason", why } }, button); };
    const auto script = [&](const QString &sql, const QString &button = QString()) { return call("run_script", { { "script", sql }, { "reason", why } }, button); };
    const auto heard = [&]()
    {
        QStringList all;
        for (const Asked &one : asked)
            all << one.title + " / " + one.text + " / " + one.inform;
        return QString("%1 asked [%2]").arg(asked.size()).arg(all.join(" ; "));
    };
    // (macOS shows a message box without its title)
    const auto titled = [](const QString &seen, const QString &title)
    {
#ifdef Q_OS_MACOS
        return seen.isEmpty() || seen == title;
#else
        return seen == title;
#endif
    };
    // It was asked once, about this, as agreed; the safe answer is the default
    const auto question = [&](const QString &what, const QString &title, const QString &sentence, const QString &no)
    {
        const Asked one = asked.value(0);
        QTextDocument plain;
        plain.setHtml(one.inform);
        const QString said = plain.toPlainText().simplified();
        expect(what + ", the question", asked.size() == 1 && titled(one.title, title) && one.text.contains(m_connection->description(false).toHtmlEscaped())
               && said.contains(sentence) && one.standard == no && one.escape == no && one.icon == QMessageBox::Warning,
               heard() + ", the default is " + one.standard + ", Escape is " + one.escape);
        return said;
    };
    const auto declined = [](const QJsonObject &told)
    {
        return told.value("declined_by_user").toBool() && told.value("user_was_asked").toBool(true) && !told.value("ran").toBool();
    };
    const QString statementTitle = "The assistant asks to run a statement", scriptTitle = "The assistant asks to run a script";
    const QString autoSays = "Your setting \"auto commit\" is on: it is committed at once and cannot be rolled back.";
    const QString now = m_oracle ? "Oracle commits it at once: it cannot be rolled back." : m_pg ? autoSays
                        : QString(maria ? "MariaDB" : "MySQL") + " commits it at once: it cannot be rolled back.";
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    waitQuiet(15);
    setType(toAssistantContext::Development);

    // ---- DROP, TRUNCATE, a dropped column, a type
    if (m_pg)
    {
        // nothing is lost while it still waits for Commit
        autoCommit(false);
        for (const QString &sql : { "drop table " + spare, "truncate table " + rows, "alter table " + rows + " drop column extra" })
        {
            const QJsonObject told = execute(sql);
            const bool waits = sheet->hasTransaction();
            calm();
            expect(sql, asked.isEmpty() && told.value("ran").toBool() && waits && there(spare) && holds(rows) == full, heard() + " " + json(told) + " " + holds(rows));
        }
        done("PostgreSQL is not asked about a DROP that still waits for Commit, and Rollback brings the table back");
    }
    autoCommit(m_pg);
    {
        struct Case { QString sql, sentence, button; };
        QList<Case> cases
        {
            { "drop table " + spare, "This removes the table " + spare + " and its rows. " + now, "Don't run" },
            { "truncate table " + rows, "This removes all rows of " + rows + ". " + now, "Enter" },
            { "alter table " + rows + " drop column extra", "This removes the column extra from " + rows + ", with everything in it. " + now, "Escape" }
        };
        cases << Case { m_oracle ? "alter table " + rows + " modify (seen date)" : m_pg ? "alter table " + rows + " alter column seen type date" : "alter table " + rows + " modify name varchar(3)",
                        QString("This changes the type of %1 in ").arg(m_mysql ? "name" : "seen") + rows + ". Values that do not fit may be shortened or rounded. " + now, "Don't run" };
        for (const Case &one : cases)
        {
            const QJsonObject told = execute(one.sql, one.button);
            const QString said = question(one.sql, statementTitle, one.sentence, "Don't run");
            expect(one.sql + ", the statement and the reason", said.contains(one.sql) && said.contains("Its reason: " + why), said);
            expect(one.sql + ", " + one.button, declined(told) && there(spare) && holds(rows) == full && holds(spare) == full, json(told) + " " + holds(rows) + ", " + holds(spare));
            calm();
        }
        // and agreed to it runs
        const QJsonObject told = execute("drop table " + spare + (m_oracle ? " purge" : ""), "Run it");
        question("agreed", statementTitle, "This removes the table " + spare + " and its rows. " + now, "Don't run");
        expect("agreed", told.value("ran").toBool() && told.value("user_was_asked").toBool() && !there(spare), json(told));
        calm();
    }
    done("a DROP, a TRUNCATE, a dropped column and a changed type are asked about once; No is the default, and only Run it runs them");
    table(spare);

    // ---- rows changed
    {
        const QString change = "update " + rows + " set name = 'changed' where id = 1", gone = "delete from " + rows + " where id = 1";
        autoCommit(false);
        for (const QString &sql : { change, gone })
        {
            const QJsonObject told = execute(sql);
            const bool waits = sheet->hasTransaction();
            expect(sql + ", auto commit off", asked.isEmpty() && told.value("ran").toBool() && waits && holds(rows) == full, heard() + " " + json(told) + " " + holds(rows));
            calm();
        }
        autoCommit(true);
        for (const QString &sql : { change, gone })
        {
            const QJsonObject told = execute(sql, "Don't run");
            question(sql, statementTitle, QString(sql == gone ? "This deletes rows of " : "This changes rows of ") + rows + ". " + autoSays, "Don't run");
            expect(sql + ", auto commit on, no", declined(told) && holds(rows) == full, json(told) + " " + holds(rows));
        }
        const QJsonObject told = execute(change, "Run it");
        expect("agreed", asked.size() == 1 && told.value("committed").toBool() && holds(rows) == "3 rows, 3 extra, changed", json(told) + " " + holds(rows));
        make("update " + rows + " set name = 'row 1' where id = 1");
    }
    done("UPDATE and DELETE are asked about with auto commit on only");

    // ---- what is not asked about, with auto commit on
    {
        const auto silent = [&](const QString &what, const QJsonObject &told, const QString &object)
        {
            const bool ran = told.value("ran").toBool() || !told.value("compiled").toArray().isEmpty() || told.value("statements").isArray() || told.contains("results");
            expect(what, asked.isEmpty() && !told.contains("error") && ran && (object.isEmpty() || there(object)), heard() + " " + json(told));
            calm();
        };
        silent("a new table", execute("create table " + made + " (id int)"), made);
        silent("a new row", execute("insert into " + made + " values (1)"), QString());
        expect("the new row", otherSession("select count(*) from " + made) == "1", otherSession("select count(*) from " + made));
        silent("a call", execute(m_oracle ? "begin " + code + "; end;" : "call " + code + "()"), QString());
        if (m_oracle)
        {
            silent("a block", script("begin\n  insert into " + made + " values (2);\nend;\n/"), QString());
            silent("a block with a query put together", script("declare\n  n number;\n  t varchar2(100) := '" + made + "';\nbegin\n  execute immediate 'select count(*) from ' || t into n;\nend;\n/"), QString());
            const QString fresh = name("fresh");
            silent("new code", call("compile_object", { { "sql", "create procedure " + fresh + " is begin null; end;" } }), fresh);
            silent("code with a copy", call("compile_object", { { "sql", "create or replace procedure " + fresh + " is begin " + code + "; end;" } }), fresh);
        }
        else
        {
            const QString fresh = name("fresh");
            silent("new code", execute(m_pg ? "create function " + fresh + "() returns int language sql as 'select 1'" : "create function " + fresh + "() returns int deterministic return 1"), fresh);
        }
    }
    done("a new table, a new row, a procedure's call, a harmless block and new code are not asked about");

    // ---- MySQL and MariaDB: tables without transactions
    if (m_mysql)
    {
        autoCommit(false);
        const QString for_good = old + " is a MyISAM table, which does not support transactions: this takes effect at once and cannot be rolled back.";
        const QString change = "update " + old + " set name = 'changed' where id = 1";
        for (const QString &sql : { change, "delete from " + old, "replace into " + old + " (id, name) values (1, 'other')",
                                    "insert into " + old + " (id, name) values (1, 'other') on duplicate key update name = 'other'" })
        {
            const QJsonObject told = execute(sql, "Don't run");
            question(sql, statementTitle, for_good, "Don't run");
            expect(sql + ", no", declined(told) && holds(old) == full, json(told) + " " + holds(old));
        }
        QJsonObject told = execute(change, "Run it");
        expect("agreed", asked.size() == 1 && told.value("ran").toBool() && holds(old) == "3 rows, 3 extra, changed", heard() + " " + json(told) + " " + holds(old));
        calm();
        make("update " + old + " set name = 'row 1' where id = 1");
        told = execute("insert into " + old + " (id) values (4)");
        expect("a new row", asked.isEmpty() && told.value("ran").toBool() && holds(old).startsWith("4 rows"), heard() + " " + json(told));
        calm();
        make("delete from " + old + " where id = 4");
        told = execute("update " + view + " set name = 'changed' where id = 1", "Don't run");
        question("a view", statementTitle, "TOra could not find out whether " + view + " supports transactions. If it does not, this cannot be rolled back.", "Don't run");
        expect("a view, no", declined(told) && holds(rows) == full, json(told));
        done("rows of a MyISAM table are asked about, those of an InnoDB table are not, and for a view it says that it does not know");

        // the Data tab
        for (const QString &which : { old, rows })
        {
            toResultTableData *data = nullptr;
            toResultTableViewEdit *grid = nullptr;
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
            browser->refresh();
            waitQuiet(15);
            toAssistantGui::setControl(browser, "browserObjectType", "Tables");
            waitQuiet(15);
            for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                        tabs->setCurrentIndex(i);
            if (!openData(browser, which, data, grid) || !waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 3; }, 10))
            {
                expect("the Data tab of " + which, false, "its rows did not come");
                continue;
            }
            const QJsonObject row { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "name", "changed" } } } };
            if (which == old)
            {
                told = call("edit_grid_row", row, "Don't");
                question("a row", "The assistant asks to change a row", for_good, "Don't");
                expect("a row, no", told.value("declined_by_user").toBool() && holds(which) == full && !data->hasPending(), json(told) + " " + holds(which));
                told = call("edit_grid_row", row, "Change it");
                expect("a row, yes", asked.size() == 1 && holds(which) == "3 rows, 3 extra, changed", heard() + " " + json(told) + " " + holds(which));
            }
            else
            {
                told = call("edit_grid_row", row);
                expect("a row that waits for Commit", asked.isEmpty() && !told.contains("error") && data->hasUncommitted() && holds(which) == full,
                       heard() + " " + json(told) + " " + holds(which));
            }
            if (data->hasPending() || data->hasUncommitted())
                data->rollbackPosted();
            waitQuiet(15);
        }
        make("update " + old + " set name = 'row 1' where id = 1");
        done("a row of the Data tab is asked about in a MyISAM table only");

        // What the server only remarks: each answer carries it, so that a
        // value stored changed is not taken for the value that was given.
        {
            const QString noted = name("noted");
            make("create table " + noted + " (id int primary key, amount decimal(5,2), name varchar(20))");
            make("insert into " + noted + " values (1, 1.11, 'one')");
            QStringList off;
            const auto has = [&](const QString &what, const QJsonObject &told, const QString &at, const QString &wanted, bool whole = false)
            {
                const QString whereSaid = whole ? QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)) : told.value(at).toString();
                if (told.contains("error") || (wanted.isEmpty() ? whereSaid.contains("warning") : !whereSaid.contains(wanted)))
                    off << what + ": " + QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(420);
            };
            autoCommit(false);
            toWorkSpaceSingle::Instance().setCurrentTool(sheet);
            waitQuiet(15);
            // a statement in the worksheet
            has("execute_statement", execute("insert into " + noted + " values (2, 2.555, 'two')"), "database_said", "1 warning");
            calm();
            // next door: none where the server gave none
            has("execute_statement, nothing to remark", execute("insert into " + noted + " values (2, 2.55, 'two')"), "database_said", QString());
            calm();
            // a script: by its statements, the count with the one it belongs to
            told = script("insert into " + noted + " values (3, 3.33, 'three');\ninsert into " + noted + " values (4, 4.555, 'four'), (5, 5.555, 'five');\n"
                          "update " + noted + " set name = 'x' where id = 3;");
            const QJsonArray ran = told.value("statements").toArray();
            if (ran.size() != 3 || ran.at(0).toObject().value("database_said").toString().contains("warning")
                    || !ran.at(1).toObject().value("database_said").toString().contains("2 warnings")
                    || ran.at(2).toObject().value("database_said").toString().contains("warning"))
                off << "run_script: " + QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(520);
            calm();
            // a query, in the assistant's own session: the texts are read there
            has("run_query", call("run_query", { { "sql", "select id, cast('12abc' as signed) as n from " + noted } }), "database_warned", "12abc");
            has("run_query, nothing to remark", call("run_query", { { "sql", "select id from " + noted } }), QString(), QString(), true);
            // a row of the Data tab
            toResultTableData *data = nullptr;
            toResultTableViewEdit *grid = nullptr;
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
            browser->refresh();
            waitQuiet(15);
            if (!openData(browser, noted, data, grid) || !waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 10))
                off << "the Data tab of " + noted + ": its rows did not come";
            else
            {
                has("edit_grid_row", call("edit_grid_row", { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "amount", "7.777" } } } }), "database_warned", "amount");
                waitQuiet(15);
                has("edit_grid_row, nothing to remark", call("edit_grid_row", { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "name", "uno" } } } }),
                    QString(), QString(), true);
                if (data->hasPending() || data->hasUncommitted())
                    data->rollbackPosted();
                waitQuiet(15);
            }
            // a load of the import window
            {
                QTemporaryDir folder;
                QFile file(folder.filePath("noted.csv"));
                const QString third = name("third");
                make("create table " + third + " (id int primary key, qty int, third decimal(5,2) as (qty / 3) stored)");
                if (file.open(QIODevice::WriteOnly))
                    file.write("id,qty\n1,1\n2,3\n");
                file.close();
                toWorkSpaceSingle::Instance().setCurrentTool(import);
                import->setFile(file.fileName());
                import->setTable(third);
                wait(300);
                if (QComboBox *combo = import->findChild<QComboBox*>("importMode"))
                {
                    combo->setCurrentIndex(0);
                    emit combo->activated(0);
                }
                wait(300);
                if (!waitUntil([&] { return import->idle() && import->hasTable() && import->checked(); }, 30))
                    off << "the import window: it did not come to rest";
                else
                    has("import_load", call("import_load", QJsonObject()), "database_warned", "1 warning: Data truncated for column 'third'");
                waitUntil([&] { return import->idle(); }, 30);
                if (import->hasTransaction())
                    import->rollback();
                waitUntil([&] { return import->idle() && !import->hasTransaction(); }, 30);
                make("drop table " + third);
            }
            make("drop table " + noted);
            step("Assistant, MySQL and MariaDB: an answer carries the warnings the server gave (execute_statement, run_script by its statements, run_query with "
                 "their texts, a row of the Data tab, a load of the import window), and none where it gave none", off.isEmpty(), off.join(" || "));
        }

        // the import window
        {
            QTemporaryDir folder;
            QFile file(folder.filePath("rows.csv"));
            if (file.open(QIODevice::WriteOnly))
                file.write("id,name\n1,changed\n");
            file.close();
            toWorkSpaceSingle::Instance().setCurrentTool(import);
            const auto ready = [&]() { return waitUntil([&] { return import->idle() && import->hasTable(); }, 30); };
            const auto mode = [&](int index)
            {
                QComboBox *combo = import->findChild<QComboBox*>("importMode");
                combo->setCurrentIndex(index);
                emit combo->activated(index);
                wait(300);
                return ready();
            };
            import->setFile(file.fileName());
            for (const QString &which : { old, rows })
            {
                import->setTable(which);
                wait(300);
                expect("the import window", ready() && mode(1), "it did not come to rest");
                if (which == old)
                {
                    told = call("import_load", QJsonObject(), "Don't load");
                    question("a load", "The assistant asks to load rows", "This changes or deletes rows that are there. " + for_good, "Don't load");
                    expect("a load, no", told.value("declined_by_user").toBool() && holds(which) == full, json(told) + " " + holds(which));
                    told = call("import_load", QJsonObject(), "Load");
                    expect("a load, yes", asked.size() == 1 && holds(which) == "3 rows, 3 extra, changed", heard() + " " + json(told) + " " + holds(which));
                }
                else
                {
                    told = call("import_load", QJsonObject());
                    expect("a load that waits for Commit", asked.isEmpty() && !told.contains("error") && holds(which) == full, heard() + " " + json(told) + " " + holds(which));
                }
                if (import->hasTransaction())
                    import->rollback();
                ready();
            }
            // new rows are not asked about: they can be deleted again
            make("delete from " + old + " where id = 1");
            import->setTable(old);
            wait(300);
            ready();
            mode(0);
            told = call("import_load", QJsonObject());
            expect("new rows", asked.isEmpty() && !told.contains("error") && holds(old).startsWith("3 rows"), heard() + " " + json(told) + " " + holds(old));
            if (import->hasTransaction())
                import->rollback();
            ready();
        }
        make("update " + old + " set name = 'row 1', extra = 'x' where id = 1");
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitQuiet(15);
        done("a load that changes rows is asked about in a MyISAM table only");
    }

    // ---- blocks and statements put together
    autoCommit(false);
    if (m_pg)
    {
        const QJsonObject told = script("do $$ begin delete from " + rows + "; execute 'drop table " + spare + "'; end $$;");
        const bool waits = sheet->hasTransaction();
        expect("a block", asked.isEmpty() && !told.contains("error") && waits && holds(rows) == full, heard() + " " + json(told) + " " + holds(rows));
        calm();
        expect("after Rollback", there(spare) && holds(rows) == full, holds(rows));
        done("PostgreSQL: a block is not asked about, what it does waits for Commit");
    }
    else
    {
        const QString readable = m_oracle ? "begin\n  execute immediate 'truncate table " + rows + "';\nend;\n/"
                                 : "prepare tora_loss from 'truncate table " + rows + "';\nexecute tora_loss;\ndeallocate prepare tora_loss;";
        QJsonObject told = script(readable, "Don't run");
        const bool several = !m_oracle;
        question("dynamic SQL written out", several ? scriptTitle : statementTitle, several ? "Statement 2: truncate table " + rows : "This block contains truncate table " + rows + ". " + now, "Don't run");
        expect("dynamic SQL written out, no", declined(told) && holds(rows) == full, json(told) + " " + holds(rows));
        const QString hidden = m_oracle ? "declare\n  s varchar2(200);\nbegin\n  s := 'delete from " + rows + "';\n  execute immediate s;\nend;\n/"
                               : "set @tora_loss = concat('dele', 'te from " + rows + "');\nprepare tora_loss from @tora_loss;\nexecute tora_loss;\ndeallocate prepare tora_loss;";
        told = script(hidden, "Don't run");
        question("dynamic SQL that cannot be read", several ? scriptTitle : statementTitle,
                 several ? "which TOra cannot read" : "This block builds a statement while it runs (EXECUTE IMMEDIATE, line 5), and TOra cannot read it beforehand. It may remove or change data for good.", "Don't run");
        expect("dynamic SQL that cannot be read, no", declined(told) && holds(rows) == full, json(told) + " " + holds(rows));
        told = script(m_oracle ? "begin\n  execute immediate 'drop table " + spare + " purge';\nend;\n/"
                      : "prepare tora_loss from 'drop table " + spare + "';\nexecute tora_loss;\ndeallocate prepare tora_loss;", "Run it");
        expect("agreed", asked.size() == 1 && !told.contains("error") && !there(spare), heard() + " " + json(told));
        calm();
        table(spare);
        done("a block that removes something, or that TOra cannot read, is asked about");
    }

    // ---- a script with more of them than the question has room for
    if (m_pg)
    {
        QString text;
        for (int i = 0; i < 11; ++i)
            text += "delete from " + rows + " where id = 1;\n";
        const QJsonObject told = script(text + "drop table " + spare + ";");
        const bool waits = sheet->hasTransaction();
        expect("a script", asked.isEmpty() && !told.contains("error") && waits && holds(rows) == full, heard() + " " + json(told));
        calm();
        expect("after Rollback", there(spare), "the table is gone");
        done("PostgreSQL: a script is not asked about while it waits for Commit");
    }
    else
    {
        QStringList text;
        for (int i = 0; i < 11; ++i)
            text << (m_oracle ? "declare\n  s varchar2(200) := 'update " + rows + " set extra = extra';\nbegin\n  execute immediate s;\nend;\n/"
                     : "update " + old + " set extra = 'y' where id = 1;");
        if (m_oracle)
            text << "begin\n  execute immediate 'truncate table " + rows + "';\nend;\n/" << "begin\n  execute immediate 'drop table " + spare + " purge';\nend;\n/";
        else
            text << "prepare tora_loss from 'drop table " + spare + "';" << "execute tora_loss;" << "deallocate prepare tora_loss;";
        const int total = int(text.size()), risky = m_oracle ? 13 : 12;
        const QString all = text.join('\n');
        QJsonObject told = script(all, "Don't run");
        const Asked one = asked.value(0);
        QStringList lines;
        static const QRegularExpression item("<li>(.*?)</li>");
        for (auto at = item.globalMatch(one.inform); at.hasNext();)
            lines << at.next().captured(1);
        question("a long script", scriptTitle, "These can lose data or code for good:", "Don't run");
        expect("its statements", one.text.contains(QString("a script of %1 statements").arg(total)) && one.inform.contains("What was committed by then stays."), one.text);
        expect("its list", lines.size() == 11 && lines.last() == QString("and %1 more").arg(risky - 10) && lines.first().startsWith(m_oracle ? "Statement 12: " : "Statement 13: ")
               && lines.first().contains(m_oracle ? "truncate table " + rows : "drop table " + spare)
               && (!m_oracle || lines.value(1) == "Statement 13: a block with drop table " + spare + " purge") && lines.value(m_oracle ? 2 : 1).startsWith("Statement 1: "),
               lines.join(" | "));
        // below it every one of them in the script's order, then the script
        const QStringList details = one.details.split('\n');
        qsizetype listed = 0, before = -1;
        for (const QString &line : details)
            if (line.startsWith("Statement "))
            {
                const qsizetype at = line.section(' ', 1, 1).section(':', 0, 0).toInt();
                expect("the full list's order", at > before, line);
                before = at;
                ++listed;
            }
        expect("the full list above the script", details.value(0) == "These can lose data or code for good:" && listed == risky
               && one.details.indexOf("-- statement 1\n") > one.details.lastIndexOf("\nStatement ") && one.details.contains(QString("-- statement %1\n").arg(total)),
               QString("%1 listed, ").arg(listed) + one.details.left(300));
        expect("a long script, no", declined(told) && there(spare) && holds(rows) == full && holds(m_oracle ? rows : old) == full, json(told) + " " + holds(rows));
        // a list that is whole is not shown twice; one with a line cut short is
        const QString heading = "These can lose data or code for good:";
        for (const QString &filler : { QString(), QString(" /*" + QString(170, 'x') + "*/") })
        {
            const QString two = text.first() + "\n" + (m_oracle ? "begin\n  execute immediate 'drop" + filler + " table " + spare + "';\nend;\n/"
                                                       : "prepare tora_loss from 'drop" + filler + " table " + spare + "';\nexecute tora_loss;\ndeallocate prepare tora_loss;");
            told = script(two, "Don't run");
            const Asked brief = asked.value(0);
            const bool cut = !filler.isEmpty();
            expect(cut ? "a line cut short" : "a short script", asked.size() == 1 && declined(told) && there(spare) && brief.inform.contains(heading) && brief.inform.contains("...") == cut
                   && brief.details.startsWith(cut ? heading : QString("-- statement 1\n")) && brief.details.contains(heading) == cut
                   && brief.details.section("-- statement 1\n", 0, 0).contains("table " + spare) == cut, brief.inform.left(700) + " / " + brief.details.left(500));
        }
        told = script(all, "Run it");
        expect("a long script, yes", asked.size() == 1 && !told.contains("error") && told.value("user_was_asked").toBool() && !there(spare)
               && (!m_oracle || holds(rows).startsWith("0 rows")), heard().left(200) + " " + json(told) + " " + holds(rows));
        calm();
        table(spare);
        if (m_oracle)
            for (int id = 1; id <= 3; ++id)
                make(QString("insert into %1 (id, name, extra) values (%2, 'row %2', 'x')").arg(rows).arg(id));
        done("a script is asked about once; of more than ten lines the DROP and the TRUNCATE come first, and the full list stands above the script; a list that is whole is shown once");
    }

    // ---- code there is no copy of (Oracle's is a step of its own: compile_object)
    if (!m_oracle)
    {
        const QString function = name("code2");
        const auto body = [&](int gives)
        {
            return m_pg ? QString("create or replace function %1() returns int language sql as 'select %2'").arg(function).arg(gives)
                   : QString("create or replace view %1 as select %2 as gives").arg(function).arg(gives);
        };
        const auto gives = [&]() { return otherSession("select " + (m_pg ? function + "()" : "gives from " + function)); };
        const QString kind = m_pg ? "function" : "view";
        autoCommit(true);
        QJsonObject told = execute(body(1));
        expect("new", asked.isEmpty() && gives() == "1", heard() + " " + json(told));
        calm();
        told = execute(body(2), "Don't run");
        question("replaced", statementTitle, "This replaces the " + kind + " " + function + ". TOra has no copy of the source it has now and cannot put it back.", "Don't run");
        expect("replaced, no", declined(told) && gives() == "1", json(told) + " gives " + gives());
        told = execute(body(3), "Run it");
        expect("replaced, yes", asked.size() == 1 && gives() == "3", heard() + " " + json(told) + " gives " + gives());
        calm();
        if (m_pg)
        {
            autoCommit(false);
            told = execute(body(4));
            expect("replaced, waiting for Commit", asked.isEmpty() && told.value("ran").toBool(), heard() + " " + json(told));
            calm();
            expect("and rolled back", gives() == "3", gives());
        }
        done("code is asked about when it replaces a source that TOra has no copy of, and not when it is new");
    }

    // ---- the schema the tab is in cannot be read: no other one is looked at in its place
    if (!m_pg)
    {
        const QString code3 = name("code3"), own = otherSession(m_oracle ? "select user from dual" : "select database()") + ".";
        const auto creates = [&](const QString &what)
        {
            return m_oracle ? "begin\n  execute immediate 'create or replace procedure " + what + " is begin null; end;';\nend;" : "create or replace view " + what + " as select 1 as gives";
        };
        const auto drop = [&]() { if (there(code3)) make((m_oracle ? "drop procedure " : "drop view ") + code3); };
        const QString notFound = "TOra could not find out whether there is one now.";
        autoCommit(false);
        drop();
        QJsonObject told = execute(creates(code3));
        expect("new code", asked.isEmpty() && there(code3), heard() + " " + json(told));
        calm();
        drop();
        qputenv("TORA_TEST_ASSISTANT_SCHEMA_FAILS", "1");
        const AtEnd again { [] { qunsetenv("TORA_TEST_ASSISTANT_SCHEMA_FAILS"); } };
        told = execute(creates(code3), "Don't run");
        question("code, the schema not known", statementTitle, notFound, "Don't run");
        expect("code, the schema not known, no", declined(told) && !there(code3), json(told));
        told = execute(creates(own + code3));
        expect("code, the schema written", asked.isEmpty() && there(code3), heard() + " " + json(told));
        calm();
        drop();
        if (m_mysql)
        {
            const QString changes = " set name = 'changed' where id = 1";
            told = execute("update " + rows + changes, "Don't run");
            question("rows, the schema not known", statementTitle, "could not find out whether " + rows + " supports transactions", "Don't run");
            expect("rows, the schema not known, no", declined(told) && !sheet->hasTransaction(), json(told));
            told = execute("update " + own + rows + changes);
            expect("rows, the schema written", asked.isEmpty() && told.value("ran").toBool() && sheet->hasTransaction() && holds(rows) == full, heard() + " " + json(told));
            calm();
        }
        done("where the schema of the tab cannot be read, a name without one counts as not found out, and is asked about");
    }

    // ---- the server sees more statements in a text than TOra does: they are not run
    if (!m_oracle)
    {
        // one statement to TOra, then what the server reads
        const auto hides = [&](const QString &seen, const QString &more)
        {
            return m_pg ? seen + " AS a" + QString(QChar(0xA0)) + "$$; COMMIT; " + more + "; COMMIT; --$$" : seen + " --" + QString(QChar(1)) + "'\n; " + more + " -- '";
        };
        const QString drop = "DROP TABLE " + spare;
        autoCommit(false);
        calm();

        // Explain Plan, chosen for the user
        toResultPlanExplain *plan = sheet->findChild<toResultPlanExplain*>();
        expect("the plan's pane", plan, "not found");
        const auto explain = [&](const QString &text)
        {
            QPointer<QTreeView> shown;
            QObject here;
            if (plan)
                connect(plan, &toResultPlanAbstr::planChanged, &here, [&](QTreeView *view) { shown = view; });
            sheet->editor()->setText(text);
            waitUntil([&] { return !sheet->working(); }, 10);
            wait(300);
            QString id;
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (id.isEmpty() && found.action->isEnabled() && found.described.text == "Explain plan of current statement")
                    id = found.described.id;
            const QJsonObject told = call("trigger_action", { { "id", id } });
            expect("explained", asked.isEmpty() && told.value("done").toBool(), id + " " + heard() + " " + json(told));
            waitQuiet(15);
            waitUntil([&] { return shown; }, 1);
            return shown && shown->model() ? shown->model()->rowCount() : 0;
        };
        const int steps = explain("select ';' s, name from " + rows + " where id = 1");
        expect("a plan", steps > 0, "none");
        for (const QString &text : { hides("SELECT 1", drop), hides("select name from " + rows, drop) })
        {
            explain(text);
            expect("more statements in Explain Plan", there(spare) && holds(rows) == full, "the table " + QString(there(spare) ? "is there" : "is gone"));
            if (!there(spare))
                table(spare);
        }
        calm();
        done("Explain Plan runs no statement that the server sees behind the one explained");

        // execute_statement: refused whole, with the user's uncommitted work left as it is
        const auto refused = [&](const QString &what, const QJsonObject &told, bool waits)
        {
            const bool stays = there(spare) && holds(rows) == full && !there(name("made2")), waiting = sheet->hasTransaction();
            expect(what, asked.isEmpty() && told.contains("error") && stays && waiting == waits,
                   heard() + " " + json(told) + (stays ? "" : ", it ran") + (waiting ? ", something waits" : ", nothing waits"));
            if (!there(spare))
                table(spare);
        };
        const QString insert = "INSERT INTO " + rows + " (id, name) " + (m_pg ? "SELECT 7, 'x'" : "VALUES (7, 'x')");
        refused("a row", execute(hides(insert, drop)), false);
        refused("a table", execute(hides("CREATE TABLE " + name("made2") + " AS SELECT 1", drop)), false);
        const auto ofTheUser = [&](const QString &sql)
        {
            const QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
            toQuery work(*loan, sql, toQueryParams());
            work.eof();
        };
        ofTheUser("update " + rows + " set name = 'the user' where id = 1");
        refused("a row beside the user's work", execute(hides(insert, drop)), true);
        {
            const QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
            toQuery mine(*loan, "select name from " + rows + " where id = 1", toQueryParams());
            expect("the user's work", !mine.eof() && (QString)mine.readValue() == "the user", "it is gone");
        }
        calm();
        // one with semicolons of its own runs as before
        QJsonObject told = execute("insert into " + rows + " (id, name) values (7, 'a;b') /* ; */");
        expect("a text with a semicolon", asked.isEmpty() && told.value("ran").toBool() && sheet->hasTransaction(), heard() + " " + json(told));
        calm();
        const QString code4 = name("code4");
        told = execute(m_pg ? "create procedure " + code4 + "() language plpgsql as $$ begin null; null; end $$"
                       : "create procedure " + code4 + "() begin set @a = 1; set @b = 2; end");
        expect("code with semicolons", asked.isEmpty() && told.value("ran").toBool(), heard() + " " + json(told));
        calm();
        if (m_mysql)
        {
            // a session that reads the letters otherwise than they are written
            ofTheUser("set names latin1");
            const QString letters = "update " + rows + " set name = '" + QString(QChar(0xE9)) + ";' where id = 1";
            told = execute(letters);
            expect("another character set", asked.isEmpty() && told.value("error").toString().contains("character set") && holds(rows) == full, heard() + " " + json(told));
            ofTheUser("set names utf8mb4");
            told = execute(letters);
            expect("and back", asked.isEmpty() && told.value("ran").toBool(), heard() + " " + json(told));
            calm();
        }
        done("execute_statement runs nothing of a text in which the server sees a second statement, and one with semicolons of its own as before");

        // run_script: it ends at such a statement, and what ran before it waits
        const QString plain = "insert into " + rows + " (id, name) values (8, 'a;b');";
        const auto ended = [&](const QString &what, const QString &text, int ran)
        {
            told = script(text);
            const QJsonArray all = told.value("statements").toArray();
            const bool stays = there(spare) && holds(rows) == full, waits = sheet->hasTransaction();
            expect(what, asked.isEmpty() && stays && waits == (ran > 0) && all.size() == ran + 1 && !all.last().toObject().value("ok").toBool(true),
                   heard() + " " + json(told) + (stays ? "" : ", it ran") + (waits ? ", something waits" : ", nothing waits"));
            calm();
            if (!there(spare))
                table(spare);
            if (holds(rows) != full)
                make("delete from " + rows + " where id > 3");
        };
        ended("a script that starts with it", hides(insert, drop) + "\n;\n" + plain, 0);
        ended("a script with it in second place", plain + "\n" + hides(insert, drop) + "\n;\n" + plain, 1);
        // and one with semicolons of its own runs to its end
        told = script(plain + "\n" + (m_pg ? "do $$ begin perform 1; perform 2; end $$;" : "set @a = 'x;y';") + "\nselect ';' s; -- ; the end\n");
        expect("a script with semicolons in its statements", asked.isEmpty() && told.value("all_ok").toBool() && told.value("statements").toArray().size() == 3 && sheet->hasTransaction(),
               heard() + " " + json(told));
        calm();
        done("run_script ends at a text in which the server sees a second statement, and runs nothing of it");

        // the actions of the SQL Editor that execute, chosen by the assistant
        const auto action = [&](const QString &words)
        {
            waitUntil([&] { return !sheet->working() && sheet->actionsSettled(); }, 10);
            wait(300);
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.action->isEnabled() && found.described.text == words)
                    return found;
            return toAssistantGui::Found();
        };
        const QString atCursor = "Execute current statement", all = "Execute all statements", again = "Re-execute Last Statement";
        // the script's own question after an error is answered with Stop
        QTimer stops;
        int stopped = 0;
        connect(&stops, &QTimer::timeout, this, [&]()
        {
            // (macOS shows the question without its title)
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                box && titled(box->windowTitle(), "Direct Execute Error") && (box->text() + box->informativeText()).contains("Stop the script here"))
                if (QAbstractButton *stop = box->button(QMessageBox::Yes))
                {
                    ++stopped;
                    stop->click();
                }
        });
        stops.start(50);
        const auto rest = [&]()
        {
            wait(300);
            waitUntil([&] { return !sheet->working() && !toQuestion::open(); }, 30);
            waitQuiet(15);
        };
        const auto chosen = [&](const QString &words)
        {
            const QJsonObject given = call("trigger_action", { { "id", action(words).described.id } });
            rest();
            return given;
        };
        const auto kept = [&](const QString &what, const QJsonObject &given, bool waits)
        {
            const bool stays = there(spare) && holds(rows) == full, waiting = sheet->hasTransaction();
            expect(what, asked.isEmpty() && given.value("done").toBool() && stays && waiting == waits,
                   heard() + " " + json(given) + (stays ? "" : ", it ran") + (waiting ? ", something waits" : ", nothing waits"));
            calm();
            if (!there(spare))
                table(spare);
            if (holds(rows) != full)
                make("delete from " + rows + " where id > 3");
        };
        sheet->editor()->setText(hides(insert, drop));
        kept(atCursor, chosen(atCursor), false);
        kept(again + ", of that", chosen(again), false);
        sheet->editor()->setText(hides(insert, drop));
        sheet->editor()->selectAll();
        kept(atCursor + ", selected", chosen(atCursor), false);
        sheet->editor()->setText(plain + "\n" + hides(insert, drop) + "\n;\n" + plain);
        kept(all, chosen(all), true);
        expect("the script's question", stopped == 1, QString("%1 times").arg(stopped));
        // the statement at the cursor is not known yet when it is chosen
        {
            const toAssistantGui::Found found = action(atCursor);
            sheet->editor()->setText(QString(";\n").repeated(3000) + hides(insert, drop));
            sheet->editor()->setCursorPosition(3001, 0);
            bool waited = false;
            if (found.action)
            {
                const toWorksheet::OfAssistant whose(sheet);
                found.action->trigger();
                waited = sheet->editor()->waitsForStatements();
            }
            waitUntil([&] { return !sheet->editor()->waitsForStatements(); }, 15);
            rest();
            expect("chosen before the statement is known", waited, "it did not wait");
            kept("chosen before the statement is known", { { "done", true } }, false);
        }
        // what the user runs goes as before, whatever is in it; chosen again by the assistant it does not
        sheet->editor()->setText(hides(insert, drop));
        if (const toAssistantGui::Found found = action(atCursor); found.action)
            found.action->trigger();
        rest();
        expect("the user's own", !there(spare), "the second statement did not run");
        calm();
        make("delete from " + rows + " where id > 3");
        if (!there(spare))
            table(spare);
        kept(again + ", of the user's", chosen(again), false);
        // and a statement with a semicolon in it runs, one by one and in a script
        sheet->editor()->setText(plain);
        const QJsonObject single = chosen(atCursor);
        expect("one with a semicolon", asked.isEmpty() && single.value("done").toBool() && sheet->hasTransaction(), json(single));
        calm();
        sheet->editor()->setText(plain + "\n" + QString(plain).replace("(8,", "(9,"));
        const QJsonObject both = chosen(all);
        {
            const QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
            toQuery count(*loan, "select count(*) from " + rows, toQueryParams());
            expect("a script with semicolons", !count.eof() && (QString)count.readValue() == "5" && stopped == 1, json(both));
        }
        calm();
        done("Execute, Execute All and Re-execute, chosen by the assistant, run nothing of a text in which the server sees a second statement; the user's own run as before");
    }

    // ---- Execute, chosen for the user
    {
        QString id;
        sheet->editor()->setText("update " + rows + " set name = 'changed' where id = 1");
        waitUntil([&] { return !sheet->working(); }, 10);
        wait(300);
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (id.isEmpty() && found.action->isEnabled() && found.described.text == "Execute current statement")
                id = found.described.id;
        const auto choose = [&](const QString &button = QString())
        {
            const QJsonObject told = call("trigger_action", { { "id", id } }, button);
            wait(200);
            waitUntil([&] { return !sheet->working(); }, 30);
            return told;
        };
        autoCommit(false);
        QJsonObject told = choose();
        expect("auto commit off", asked.isEmpty() && told.value("done").toBool() && sheet->hasTransaction() && holds(rows) == full, id + " " + heard() + " " + json(told));
        calm();
        autoCommit(true);
        told = choose("Don't");
        question("auto commit on", "The assistant asks to use TOra", "This changes rows of " + rows + ". " + autoSays, "Don't");
        expect("auto commit on, no", told.value("declined_by_user").toBool() && holds(rows) == full, json(told) + " " + holds(rows));
        told = choose("Do it");
        waitUntil([&] { return holds(rows) != full; }, 10);
        expect("auto commit on, yes", asked.size() == 1 && told.value("done").toBool() && holds(rows) == "3 rows, 3 extra, changed", heard() + " " + json(told) + " " + holds(rows));
        calm();
        make("update " + rows + " set name = 'row 1' where id = 1");
        if (m_oracle)
        {
            // what is judged is the statement with the values its substitution variables have
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.described.text == "Execute all statements" && found.action->isEnabled())
                {
                    sheet->editor()->setText("define tora_loss_what = " + rows + "\n");
                    found.action->trigger();
                    break;
                }
            wait(300);
            waitUntil([&] { return !sheet->working(); }, 30);
            sheet->editor()->setText("delete from &tora_loss_what where id = 1");
            wait(300);
            told = choose("Don't");
            question("a substitution variable", "The assistant asks to use TOra", "This deletes rows of " + rows + ". " + autoSays, "Don't");
            expect("a substitution variable, no", told.value("declined_by_user").toBool() && holds(rows) == full, json(told) + " " + holds(rows));
        }
        sheet->editor()->setText(QString());
        sheet->editor()->setModified(false);
        calm();
        done("Execute chosen for the user is asked about when auto commit would commit it");
    }

    // ---- the same loss in a spelling that was not read, and what reaches past a rollback
    {
        autoCommit(false);
        QJsonObject told;
        const auto ofTheUser = [&](const QString &sql)
        {
            const QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
            toQuery work(*loan, sql, toQueryParams());
            work.eof();
        };
        const auto refused = [&](const QString &what, const QString &sql)
        {
            told = execute(sql);
            expect(what, asked.isEmpty() && told.value("error").toString().contains("Committing and rolling back are the user's"), heard() + " " + json(told));
        };
        const auto kept = [&](const QString &what, const QString &sql, const QString &sentence)
        {
            told = execute(sql, "Don't run");
            question(what, statementTitle, sentence, "Don't run");
            expect(what + ", no", declined(told) && there(spare) && holds(rows) == full, json(told) + " " + holds(rows));
        };
        if (m_oracle)
        {
            refused("COMMIT behind a comment", "begin execute immediate /* x */ 'commit'; end;");
            kept("a package's name in quotes", "begin \"DBMS_UTILITY\".\"EXEC_DDL_STATEMENT\"('drop table " + spare + " purge'); end;",
                 "This block contains drop table " + spare + " purge.");
            kept("a job", "begin dbms_scheduler.create_job(job_name => '" + name("job") + "', job_type => 'PLSQL_BLOCK', job_action => "
                 "'begin execute immediate ''drop table " + spare + " purge''; end;', enabled => true); end;",
                 "This block contains drop table " + spare + " purge.");
            kept("FLASHBACK TABLE", "flashback table " + rows + " to timestamp systimestamp - interval '3' second",
                 "This puts " + rows + " back as it was at an earlier time.");
            // DDL in a block commits what waits in the tab: not run while something does
            const QString fresh = name("made2"), creates = "begin execute immediate 'create table " + fresh + " (x int)'; end;";
            ofTheUser("update " + rows + " set name = 'theirs' where id = 2");
            told = execute(creates);
            expect("DDL in a block, with work waiting", asked.isEmpty() && told.value("error").toString().contains("has uncommitted work")
                   && !there(fresh) && sheet->hasTransaction(), heard() + " " + json(told));
            calm();
            told = execute(creates);
            expect("DDL in a block, nothing waiting", asked.isEmpty() && told.value("ran").toBool() && told.value("committed").toBool() && there(fresh),
                   heard() + " " + json(told));
        }
        else if (m_mysql)
        {
            refused("autocommit switched on in dynamic SQL", maria ? "execute immediate /* x */ 'set autocommit = 1'" : "prepare tora_loss_s from 'set autocommit = 1'");
            kept("RESET of the binary logs", "reset master", "This deletes every binary log file of the server.");
            // autocommit on in the session itself, by a text that is not read: a change there is final
            ofTheUser("set @tora_loss_on = 'set autocommit = 1'");
            ofTheUser("prepare tora_loss_s from @tora_loss_on");
            ofTheUser("execute tora_loss_s");
            const QString final = "The autocommit of this session is on: the server commits it at once, and it cannot be rolled back.";
            kept("a DELETE with the session's autocommit on", "delete from " + rows + " where id = 3", "This deletes rows of " + rows + ". " + final);
            if (maria)
                kept("ANALYZE of a DELETE with the session's autocommit on", "analyze delete from " + rows, "This deletes rows of " + rows + ". " + final);
            ofTheUser("set autocommit = 0");
            told = execute("delete from " + rows + " where id = 3");
            expect("autocommit off again", asked.isEmpty() && told.value("ran").toBool() && sheet->hasTransaction(), heard() + " " + json(told));
            calm();
            expect("and rolled back", holds(rows) == full, holds(rows));
        }
        else
        {
            kept("COPY to a file of the server", "copy " + rows + " to '/tmp/" + rows + ".csv'",
                 "This writes the file /tmp/" + rows + ".csv on the database server, over what that file holds now.");
            kept("COPY through a program on the server", "copy " + rows + " to program 'cat'", "This runs a program on the database server");
        }
        calm();
        done("what ends a transaction or loses data in another spelling is refused or asked about: dynamic SQL behind a comment, a package in quotes, "
             "a job, FLASHBACK TABLE, RESET of the logs, COPY to the server, the session's own autocommit");
    }

    // ---- the other connection types
    {
        autoCommit(m_pg);
        const QString sql = "drop table " + spare;
        for (int type : { int(toAssistantContext::Production), -1 })
        {
            setType(type);
            const QJsonObject told = execute(sql, "Don't run");
            const QString what = type < 0 ? "no type set" : "Production";
            expect(what, asked.size() == 1 && !asked.value(0).inform.contains("This removes the table") && declined(told) && there(spare), heard() + " " + json(told));
        }
        setType(toAssistantContext::Test);
        for (int round = 0; round < 2; ++round)
        {
            const QJsonObject told = execute(sql, "Don't run");
            question("Test", statementTitle, "This removes the table " + spare + " and its rows. " + now, "Don't run");
            expect("Test, no", declined(told) && there(spare), json(told));
        }
        if (!m_oracle)
        {
            // new code once for each object; code replaced without a copy is one question, not two
            const QString function = name("code3");
            const QString kind = m_pg ? "function" : "view", what = m_pg ? "() returns int language sql as 'select 1'" : " as select 1 as gives";
            autoCommit(true);
            QJsonObject told = execute("create " + kind + " " + function + what, "Create");
            expect("Test, new code", asked.size() == 1 && titled(asked.value(0).title, "The assistant asks to create code") && there(function), heard() + " " + json(told));
            // a name that goes on with a letter outside A to Z is another object: it is asked about, by its whole name
            const QString longer = function + QString::fromUtf8("\u00e9");
            told = execute("create " + kind + " " + longer + what, "Create");
            expect("Test, new code of a longer name", asked.size() == 1 && titled(asked.value(0).title, "The assistant asks to create code")
                   && asked.value(0).text.contains(longer) && there(longer), heard() + " " + json(told));
            if (m_mysql)
            {
                // an option with a bracket before the kind of object: it is still new code, asked about by its name
                const QString bracket = name("code5");
                told = execute("create definer=current_user() " + kind + " " + bracket + what, "Create");
                expect("Test, new code behind an option with a bracket", asked.size() == 1
                       && titled(asked.value(0).title, "The assistant asks to create code") && asked.value(0).text.contains(bracket)
                       && there(bracket), heard() + " " + json(told));
            }
            told = execute("create or replace " + kind + " " + function + what, "Run it");
            question("Test, replaced", statementTitle, "This replaces the " + kind + " " + function + ".", "Don't run");
            expect("Test, replaced", told.value("ran").toBool(), json(told));
        }
        setType(toAssistantContext::Development);
        calm();
        done("Production and a connection with no type ask as before, Test asks each time about what could be lost, one question for a statement");
    }

    // ---- what goes wrong while the question is open
    {
        autoCommit(m_pg);
        const QString sql = "drop table " + spare;
        // the agent stopped
        meanwhile = [&](QMessageBox*) { session->end(); };
        {
            asked.clear();
            press = "Run it";
            const QPointer<toAssistantSession> stopped = session;
            toAssistantTools::find("execute_statement")->run({ { "sql", sql }, { "reason", why } }, *session, [](const QJsonObject &) {});
            const bool gone = waitUntil([&]
            {
                // what is deleted later goes when the main loop comes round, which inside a step is never
                if (stopped)
                    QCoreApplication::sendPostedEvents(stopped, QEvent::DeferredDelete);
                return !stopped && !toQuestion::open();
            }, 10);
            wait(300);
            expect("the agent stopped", asked.size() == 1 && gone && there(spare), heard() + QString(", its session %1").arg(stopped ? "there" : "gone"));
        }
        // and stopped before the question, while the database is asked
        if (!m_oracle)
        {
            session = new toAssistantSession(*m_connection, nullptr);
            asked.clear();
            const QPointer<toAssistantSession> stopped = session;
            if (m_pg)
                autoCommit(true);
            const QString looks = m_pg ? "create or replace function " + name("code2") + "() returns int language sql as 'select 9'" : "update " + old + " set name = 'changed'";
            toAssistantTools::find("execute_statement")->run({ { "sql", looks }, { "reason", why } }, *session, [](const QJsonObject &) {});
            session->end();
            const bool gone = waitUntil([&]
            {
                if (stopped)
                    QCoreApplication::sendPostedEvents(stopped, QEvent::DeferredDelete);
                return !stopped;
            }, 10);
            wait(1000);
            const QString is = m_pg ? otherSession("select " + name("code2") + "()") : otherSession("select count(*) from " + old + " where name = 'changed'");
            expect("the agent stopped while the database is asked", asked.isEmpty() && gone && is == (m_pg ? "3" : "0"), heard() + " " + is);
        }
        session = new toAssistantSession(*m_connection, nullptr);
        // work of the user's begun in the tab: the DROP would commit it
        if (!m_pg)
        {
            meanwhile = [&](QMessageBox*)
            {
                const QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
                toQuery work(*loan, "update " + rows + " set name = 'the user' where id = 1", toQueryParams());
                work.eof();
            };
            const QJsonObject told = execute(sql, "Run it");
            const bool waits = sheet->hasTransaction();
            expect("work begun meanwhile", asked.size() == 1 && told.value("error").toString().contains("has uncommitted work") && there(spare) && waits && holds(rows) == full,
                   heard() + " " + json(told) + (waits ? "" : ", nothing waits"));
            calm();
        }
        // the tab stays while the question is open
        meanwhile = [&](QMessageBox*)
        {
            sheet->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        };
        const QJsonObject told = execute(sql, "Don't run");
        expect("the tab closed", asked.size() == 1 && sheet && declined(told) && there(spare), heard() + " " + json(told) + (sheet ? "" : ", the tab is gone"));
        done("the agent stopped or work begun in the tab while the question is open: nothing is run; the tab stays until it is answered");
    }

    // ---- pictures of the question, for the eye; both are declined
    if (m_mysql && qEnvironmentVariableIsSet("TORA_TEST_PICTURES"))
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && !sheet)
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        const QString look = qEnvironmentVariable("TORA_TEST_THEME", "system");
        picture = "loss-statement-" + look;
        call("execute_statement", { { "sql", "DROP TABLE employees_old" }, { "reason", "The rows were copied to employees; the old table is not used any more." } }, "Don't run");
        expect("the statement's picture", asked.size() == 1, heard());
        picture = "loss-script-" + look;
        call("run_script", { { "script", "INSERT INTO " + old + " (id, name) VALUES (7, 'seven');\nDELETE FROM " + old + " WHERE id < 7;\nPREPARE one FROM 'DROP TABLE employees_old';\n"
                                         "EXECUTE one;\nSET @what = CONCAT('TRUNCATE TABLE ', 'staging_rows');\nPREPARE two FROM @what;\nEXECUTE two;" },
                             { "reason", "Clears what the last import left behind." } }, "Don't run");
        expect("the script's picture", asked.size() == 1, heard());
        picture.clear();
        done("pictures of its questions");
    }

    const QString left = tidyUp();
    const QStringList still = lossObjects();
    step("Assistant, what could be lost: what the test made is dropped again", left.isEmpty() && still.isEmpty(), left + " " + still.join(", "));
}

Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorepeat,
                                    ushort count);

// The user types into the SQL Editor while the assistant's tools are called:
// nothing is written under their hands, no tab comes to the front while keys
// are pressed, and a statement they have not finished is not ended for them.
// The keys are real ones, sent to the window as the window system does.
void toSmokeTest::assistantTypingTest()
{
    m_doing = "the assistant while the user types";
    const QString table = lossTag() + "_typ";
    const AtEnd always { [this]() { lossCleanUp(); } };
    auto &settings = toConfigurationNewSingle::Instance();
    const QVariant autoBefore = settings.option(ToConfiguration::Database::AutoCommitBool);
    const toAssistantPermissions typeBefore = toAssistantPermissions::of(*m_connection);
    QStringList wrong;
    otherSession("create table " + table + " (id int)");
    QPointer<toWorksheet> sheet;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    if (!sheet || !lossObjects().contains("TABLE " + table, Qt::CaseInsensitive))
    {
        step("Assistant while the user types: an editor and the test's own table are there", false, lossObjects().join(", "));
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    waitQuiet(15);
    {
        toAssistantPermissions given = typeBefore;
        given.type = toAssistantContext::Development;
        given.store(*m_connection);
    }
    settings.setOption(ToConfiguration::Database::AutoCommitBool, false);
    toAssistantSession session(*m_connection, nullptr);
    toWorksheetText *editor = sheet->editor();

    struct Answer { QJsonObject told; bool came = false; };
    // as the tool server calls a tool: behind what stands before every tool that acts on the screen
    const auto start = [&](const char *tool, const QJsonObject &input)
    {
        const auto answer = std::make_shared<Answer>();
        toAssistantTools::find(tool)->call(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
        return answer;
    };
    const auto finish = [&](const std::shared_ptr<Answer> &answer, int seconds = 30)
    {
        if (!waitUntil([&] { return answer->came; }, seconds))
            answer->told.insert("error", "no answer");
        return answer->told;
    };
    const auto said = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(120); };
    const auto key = [&](int code, const QString &text)
    {
        QWindow *native = editor->window()->windowHandle();
        if (!native)
            return;
        if (!editor->window()->isActiveWindow())
        {
            editor->window()->activateWindow();
            QApplication::processEvents();
        }
        qt_handleKeyEvent(native, QEvent::KeyPress, code, Qt::NoModifier, text, false, 1);
        qt_handleKeyEvent(native, QEvent::KeyRelease, code, Qt::NoModifier, text, false, 1);
        QApplication::processEvents();
    };
    const auto type = [&](const QString &text)
    {
        for (const QChar c : text)
            key(c.toUpper().unicode(), QString(c));
    };
    // the user's tab in front, empty, with the keyboard in its editor
    const auto fresh = [&]()
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        editor->setText(QString());
        editor->setFocus();
        QApplication::processEvents();
        wait(1200);
    };
    const auto text = [&]() { return editor->text(); };
    // a tab the assistant opened: what it holds, and gone again without a question
    const auto otherTab = [&]()
    {
        QString holds = "(no new tab)";
        toWorksheet *front = qobject_cast<toWorksheet*>(toWorkSpaceSingle::Instance().currentTool());
        if (front && front != sheet)
        {
            holds = front->editor()->text();
            front->editor()->setText(QString());
            front->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(front);
            QApplication::processEvents();
        }
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QApplication::processEvents();
        return holds;
    };
    const QString unfinished = "delete from " + table + " ";
    const QString added = "select 2 from " + table;

    // 1. typed and not finished, the assistant writes: it waits, and its text goes to a tab of its own
    fresh();
    type(unfinished);
    std::shared_ptr<Answer> answer = start("write_editor", { { "sql", added }, { "note", "two" } });
    wait(300);
    bool waited = !answer->came;
    type("wh");
    wait(300);
    waited = waited && !answer->came;
    type("ere id = 3");
    QJsonObject told = finish(answer);
    QString theirs = text(), its = otherTab();
    if (!waited || !told.value("placed_in_editor").toBool() || !told.value("note").toString().contains("new editor tab")
            || theirs != unfinished + "where id = 3" || !its.contains(added + ";") || !its.contains("-- two"))
        wrong << QString("write_editor while a statement is typed: waited %1, told %2, the user's tab holds [%3], the new tab [%4]")
                 .arg(waited).arg(said(told), theirs, its.simplified());

    // 2. the same statement left standing, the user quiet: still not ended, by write_editor and by execute_statement
    fresh();
    type(unfinished);
    wait(1300);
    told = finish(start("write_editor", { { "sql", added } }));
    theirs = text();
    its = otherTab();
    if (!told.value("note").toString().contains("new editor tab") || theirs != unfinished || !its.contains(added + ";"))
        wrong << QString("write_editor behind a statement left unfinished: told %1, the user's tab holds [%2], the new tab [%3]").arg(said(told), theirs, its.simplified());
    editor->setFocus();
    wait(1200);
    told = finish(start("execute_statement", { { "sql", "insert into " + table + " values (9)" }, { "reason", "a row for the test" } }), 60);
    waitRan(sheet, 30);
    theirs = text();
    if (!told.value("ran").toBool() || theirs != unfinished)
        wrong << QString("execute_statement behind a statement left unfinished: told %1, the user's tab holds [%2]").arg(said(told), theirs);
    rollBack(sheet);
    waitUntil([&] { return !sheet->hasTransaction(); }, 15);

    // 3. a statement the user ran as it stands has been left: TOra's end goes behind it, and the block below
    const QString whole = "select count(*) from " + table;
    fresh();
    type(whole);
    trigger(sheet, "Execute current statement");
    waitRan(sheet, 30);
    waitQuiet(15);
    wait(1200);
    told = finish(start("write_editor", { { "sql", added }, { "note", "two" } }));
    theirs = text();
    its = otherTab();
    if (theirs != whole + ";\n\n-- two\n" + added + ";\n" || its != "(no new tab)" || told.contains("note"))
        wrong << QString("write_editor below a statement that was run: told %1, the tab holds [%2], a new tab [%3]").arg(said(told), theirs, its.simplified());
    //    changed after it ran: not left
    fresh();
    type(whole);
    trigger(sheet, "Execute current statement");
    waitRan(sheet, 30);
    waitQuiet(15);
    editor->setFocus();
    // (End: running a statement leaves it selected)
    editor->setCursorPosition(0, whole.size());
    type(" where id = 1");
    wait(1200);
    told = finish(start("write_editor", { { "sql", added } }));
    theirs = text();
    its = otherTab();
    if (theirs != whole + " where id = 1" || !its.contains(added + ";"))
        wrong << QString("write_editor below a statement changed after it ran: told %1, the tab holds [%2], the new tab [%3]").arg(said(told), theirs, its.simplified());

    // 4. ended in writing: added below; with the user in the editor their cursor and selection stay
    fresh();
    type(whole + ";");
    int lineWas = 0, indexWas = 0;
    editor->getCursorPosition(&lineWas, &indexWas);
    wait(1200);
    told = finish(start("write_editor", { { "sql", added } }));
    int line = 0, index = 0;
    editor->getCursorPosition(&line, &index);
    theirs = text();
    if (theirs != whole + ";\n\n" + added + ";\n" || line != lineWas || index != indexWas || editor->hasSelectedText() || told.contains("note"))
        wrong << QString("write_editor below a finished statement, the user in the editor: told %1, the tab holds [%2], the cursor at %3,%4 (was %5,%6), selected %7")
                 .arg(said(told), theirs).arg(line).arg(index).arg(lineWas).arg(indexWas).arg(editor->hasSelectedText());
    //    replace and insert are refused while the user is in it
    for (const char *mode : { "replace", "insert" })
    {
        const QString before = text();
        told = finish(start("write_editor", { { "sql", "select 7" }, { "mode", mode } }));
        if (!told.value("error").toString().contains("the user is in this editor") || text() != before)
            wrong << QString("write_editor %1 with the user in the editor: told %2, the tab holds [%3]").arg(mode, said(told), text());
    }
    //    and taken when the keyboard is somewhere else
    m_window->setFocus();
    QApplication::processEvents();
    told = finish(start("write_editor", { { "sql", added + ";" } }));
    const bool selected = editor->hasSelectedText();
    told = finish(start("write_editor", { { "sql", "select 7" }, { "mode", "replace" } }));
    if (!selected || text() != "select 7" || told.contains("error") || QApplication::focusWidget() != m_window)
        wrong << QString("write_editor with the keyboard elsewhere: the added block selected %1, replace told %2, the tab holds [%3], the keyboard in %4")
                 .arg(selected).arg(said(told), text(), QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "nothing");

    // 4b. a statement the assistant runs moves nothing in the user's editor: the cursor, the selection
    // and the place of the next letter stay, whether its statement was written below or not
    QStringList moved;
    const auto ranLeaving = [&](const QString &what, const QString &expected, bool fails = false)
    {
        int lineBefore = 0, indexBefore = 0;
        editor->getCursorPosition(&lineBefore, &indexBefore);
        const QJsonObject ran = finish(start("execute_statement", { { "sql", QString("insert into %1 values (%2)").arg(table, fails ? "8, 8, 8" : "8") },
                                                                    { "reason", "a row for the test" } }), 60);
        waitRan(sheet, 30);
        waitQuiet(15);
        int lineAfter = 0, indexAfter = 0;
        editor->getCursorPosition(&lineAfter, &indexAfter);
        const bool selection = editor->hasSelectedText();
        const QString before = text();
        type("x");
        QString after = text(), wanted = before;
        wanted.insert(editor->positionFromLineIndex(lineBefore, indexBefore), 'x');
        // (the Return key ends a line as the system does: two characters on Windows)
        const QString lines = QString(before).replace("\r\n", "\n");
        if (ran.value("ran").toBool() == fails || lineAfter != lineBefore || indexAfter != indexBefore || selection || after != wanted || (!expected.isEmpty() && lines != expected))
            moved << QString("%1: told %2, the cursor at %3,%4 (was %5,%6), selected %7, the tab held [%8], and with a letter typed [%9]")
                     .arg(what, said(ran)).arg(lineAfter).arg(indexAfter).arg(lineBefore).arg(indexBefore).arg(selection).arg(before.simplified(), after.simplified());
        rollBack(sheet);
        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
    };
    //    not written: the user's statement is not finished
    fresh();
    type(unfinished);
    wait(1200);
    ranLeaving("run unwritten behind a statement the user has not finished", unfinished);
    //    the same with the cursor in the middle of two lines
    fresh();
    type("select 1");
    key(Qt::Key_Return, "\r");
    type(unfinished);
    editor->setCursorPosition(0, 3);
    wait(1200);
    ranLeaving("run unwritten, the cursor in the first line", "select 1\n" + unfinished);
    //    and one the database refuses: the cursor is not sent to the place of an error in a text that is not the user's
    //    (the cursor near the start: the database names a place further on)
    editor->setCursorPosition(0, 2);
    ranLeaving("run unwritten and refused by the database", QString(), true);
    //    written below a finished statement, the user in the editor
    fresh();
    type(whole + ";");
    wait(1200);
    ranLeaving("written below and run, the user in the editor", QString());
    editor->setCursorPosition(0, 2);
    ranLeaving("written below and refused by the database, the user in the editor", QString(), true);
    step("Assistant while the user types: a statement the assistant runs leaves the user's cursor where it is and selects nothing, so the next "
         "letter lands where the user was (not written behind an unfinished statement, the cursor at the end or in the middle; written below a "
         "finished one; a statement the database refuses as well)", moved.isEmpty(), moved.join("; "));

    // 5. a tab is not opened under the user's fingers: every letter lands where it was typed
    fresh();
    type("ab");
    answer = start("open_tab", {});
    wait(300);
    waited = !answer->came;
    type("cd");
    wait(300);
    waited = waited && !answer->came;
    type("ef");
    told = finish(answer);
    theirs = text();
    its = otherTab();
    if (!waited || !told.value("opened").toBool() || theirs != "abcdef" || !its.isEmpty())
        wrong << QString("open_tab while the user types: waited %1, told %2, the user's tab holds [%3], the new tab [%4]").arg(waited).arg(said(told), theirs, its);

    // 6. the user does not stop: after twenty seconds the tool gives up and says so, and nothing was done
    fresh();
    type(unfinished);
    answer = start("write_editor", { { "sql", added } });
    QElapsedTimer typing;
    typing.start();
    while (!answer->came && !typing.hasExpired(25000))
    {
        type("x");
        wait(400);
    }
    told = answer->told;
    theirs = text();
    its = otherTab();
    if (!told.value("error").toString().contains("did not stop for 20 seconds") || !theirs.startsWith(unfinished + "x") || theirs.contains(';')
            || its != "(no new tab)")
        wrong << QString("write_editor while the user types on: told %1 after %2 s, the user's tab holds [%3], a new tab [%4]")
                 .arg(said(told)).arg(typing.elapsed() / 1000).arg(theirs.left(60), its.simplified());

    // 7. what is typed to the assistant itself holds nothing up (a box of
    // the test's own in the Assistant panel: the panel's has none without an agent)
    QString toAssistant = "not checked: there is no Assistant panel in this window";
    QWidget *dock = nullptr;
    for (QWidget *each : QApplication::allWidgets())
        if (each->inherits("toAssistantDock") && each->window() == editor->window())
            dock = each;
    if (dock)
    {
        const bool shown = dock->isVisible();
        dock->show();
        QLineEdit *box = new QLineEdit(dock);
        box->show();
        fresh();
        box->setFocus();
        QApplication::processEvents();
        type("hi");
        answer = start("open_tab", {});
        wait(300);
        toAssistant = box->text() != "hi" ? QString("the keys did not reach the box in the Assistant panel: it holds [%1]").arg(box->text())
                      : answer->came ? QString() : "open_tab waited for keys typed into the Assistant panel";
        finish(answer);
        otherTab();
        delete box;
        dock->setVisible(shown);
    }
    if (!toAssistant.isEmpty() && !toAssistant.startsWith("not checked"))
        wrong << toAssistant;

    editor->setText(QString());
    editor->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    settings.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
    typeBefore.store(*m_connection);
    toGlobalEventSingle::Instance().connectionTypeChanged();
    step("Assistant while the user types into the SQL Editor: write_editor and open_tab wait until a second after the last key, a statement the user "
         "has not finished is never ended for them (the assistant's text goes to a tab of its own, execute_statement runs unwritten), TOra's end "
         "goes only behind a statement that was run as it stands, below a finished text the user's cursor stays, replace and insert are refused "
         "while the user is in the editor, a user who types on for twenty seconds is told about, with nothing done, and what is typed "
         "into the Assistant panel holds no tool up",
         wrong.isEmpty(), wrong.join("; ") + (toAssistant.startsWith("not checked") ? " (" + toAssistant + ")" : QString()));
}

