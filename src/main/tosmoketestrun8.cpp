// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "main/tosmoketestparts.h"

void toSmokeTest::runPart8()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    // The assistant ends a session of the database: one of this TOra's own
    // that holds no work goes without a question where TOra can know it is
    // its own (Oracle), else the user is asked; never a name that is no id.
    if (alive && m_connection)
    {
        m_doing = "assistant: end_session";
        QPointer<toAssistantSession> ender = new toAssistantSession(*m_connection, nullptr);
        const auto end = [&](const QString &id)
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("end_session")->run(QJsonObject { { "id", id } }, *ender, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 30000; waited += 50)
                wait(50);
            return result;
        };
        QString id, problem, after;
        bool asked = false;
        try
        {
            auto lent = std::make_unique<toConnectionSubLoan>(*m_connection);
            const toQueryParams ids = (*lent)->sessionId();
            id = m_oracle && ids.size() >= 2 ? QString("%1,%2").arg((QString) ids.at(0), (QString) ids.at(1)) : (QString) ids.value(0);
            m_answersOwn = true;
            QTimer *answer = new QTimer(this);
            connect(answer, &QTimer::timeout, this, [&asked]()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                    if (box->property("assistantGate").toBool())
                        for (QAbstractButton *b : box->buttons())
                            if (b->text().remove('&') == "End Session")
                            {
                                asked = true;
                                b->click();
                                return;
                            }
            });
            answer->start(200);
            const QJsonObject wrong = end("1 or 1=1");
            const QJsonObject ended = end(id);
            answer->stop();
            answer->deleteLater();
            m_answersOwn = false;
            try
            {
                toQuery still(*lent, m_oracle ? QString("select 1 from dual") : QString("select 1"), toQueryParams());
                still.eof();
                after = "it still answers";
            }
            catch (const QString &gone)
            {
                // said as a closed session, with the server's line and
                // without the statement that met it
                const bool plain = !m_oracle || (gone.contains("server closed this session") && gone.contains("ORA-") && !gone.contains("from dual"));
                after = (plain ? "gone: " : "raw: ") + gone.simplified().left(60) + " ... " + gone.simplified().right(80);
            }
            (*lent)->setBroken();
            if (!wrong.contains("error") || !ended.value("ended").toBool() || !after.startsWith("gone")
                    || ended.value("asked_the_user").toBool() != asked || (m_oracle ? asked : !asked))
                problem = QString("an id that is none: %1 | ended: %2").arg(QString::fromUtf8(QJsonDocument(wrong).toJson(QJsonDocument::Compact)).left(120),
                                                                            QString::fromUtf8(QJsonDocument(ended).toJson(QJsonDocument::Compact)).left(300));
        }
        catch (const QString &error)
        {
            m_answersOwn = false;
            problem = "the test's own session: " + error.simplified();
        }
        delete ender.data();
        step("Assistant: end_session ends the session named, asks the user unless it is plainly this TOra's own and idle, and takes nothing that is no id",
             problem.isEmpty(), QString("session %1, the user was asked: %2, afterwards %3. %4").arg(id).arg(asked).arg(after, problem));
        alive = look("assistant: end_session");
    }

    // The assistant while a statement of the worksheet runs: its reading
    // tools answer from their own session, the window stays alive, and the
    // statement goes on. The tools that need the worksheet's session say that
    // it is taken, at once: they neither stop the statement nor wait for it.
    if (alive && sheet && m_connection && !editTable.isEmpty())
    {
        m_doing = "assistant: while a statement of the worksheet runs";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        if (sheet->hasTransaction())
            rollBack(sheet);
        // Rows the user changed and has not committed: the assistant's own
        // session does not see them, and its result says so
        {
            QPointer<toAssistantSession> reader = new toAssistantSession(*m_connection, nullptr);
            const auto count = [&]
            {
                QJsonObject result;
                bool answered = false;
                toAssistantTools::find("run_query")->run(QJsonObject { { "sql", QString("select count(*) from %1 where id = 1").arg(editTable) } },
                                                         *reader, [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 15000; waited += 50)
                    wait(50);
                return result;
            };
            const QJsonObject clean = count();
            sheet->editor()->setText(QString("delete from %1 where id = 1").arg(editTable));
            sheet->editor()->setCursorPosition(0, 3);
            QMetaObject::invokeMethod(sheet, "slotExecute");
            waitRan(sheet, 30);
            const bool open = sheet->hasTransaction();
            const QJsonObject dirty = count();
            rollBack(sheet);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString rows = dirty.value("rows").toArray().at(0).toArray().at(0).toString();
            step("Assistant: a query of its own says that it cannot see what the user has not committed",
                 open && !clean.contains("uncommitted_not_seen") && !clean.contains("error") && rows == "1"
                 && dirty.value("uncommitted_not_seen").toString().contains("cannot see uncommitted"),
                 QString("the user deleted the row, uncommitted: %1; the assistant counts %2 row; said before: \"%3\"; said then: \"%4\"")
                     .arg(open).arg(rows, clean.value("uncommitted_not_seen").toString().left(40),
                          dirty.value("uncommitted_not_seen").toString().left(90)));
            delete reader.data();
        }
        // A query of far more rows, or of far more text, than is asked for:
        // reading ends at the limit, the statement is ended on the server, and
        // the session takes the next one at once.
        {
            QPointer<toAssistantSession> reader = new toAssistantSession(*m_connection, nullptr);
            // an answer that comes after its wait is over belongs to no later question
            bool late = false;
            const auto ask = [&](const QString &sql, int rows, qint64 *took)
            {
                if (late)
                    return QJsonObject { { "error", "not asked: an earlier answer did not come in time" } };
                auto answer = std::make_shared<std::pair<QJsonObject, bool>>(QJsonObject(), false);
                QElapsedTimer timer;
                timer.start();
                toAssistantTools::find("run_query")->run(QJsonObject { { "sql", sql }, { "max_rows", rows }, { "timeout_seconds", 60 } },
                                                         *reader, [answer](const QJsonObject &given) { *answer = { given, true }; });
                for (int waited = 0; !answer->second && waited < 90000; waited += 50)
                    wait(50);
                *took = timer.elapsed();
                if (!answer->second)
                {
                    late = true;
                    return QJsonObject { { "error", "no answer in 90 seconds" } };
                }
                return answer->first;
            };
            // n rows of 20,000 characters, and n rows of one short value
            const auto wideOf = [&](int n)
            {
                return m_pg ? QString("select repeat('x', 4000) a, repeat('y', 4000) b, repeat('z', 4000) c, repeat('u', 4000) d, repeat('v', 4000) e from generate_series(1, %1)").arg(n)
                       : m_mysql ? QString("select repeat('x', 4000) a, repeat('y', 4000) b, repeat('z', 4000) c, repeat('u', 4000) d, repeat('v', 4000) e "
                                           "from information_schema.columns a, information_schema.columns b limit %1").arg(n)
                       : QString("select rpad('x', 4000, 'x') a, rpad('y', 4000, 'y') b, rpad('z', 4000, 'z') c, rpad('u', 4000, 'u') d, rpad('v', 4000, 'v') e "
                                 "from dual connect by level <= %1").arg(n);
            };
            const auto shortOf = [&](int n)
            {
                return m_pg ? QString("select g from generate_series(1, %1) g").arg(n)
                       : m_mysql ? QString("select 1 from information_schema.columns limit %1").arg(n)
                       : QString("select level from dual connect by level <= %1").arg(n);
            };
            const QString many = m_pg ? QString("select repeat('x', 400) from generate_series(1, 9000000)")
                                 : m_mysql ? QString("select repeat('x', 100) from information_schema.columns a, information_schema.columns b limit 200000")
                                 : QString("select rpad('x', 400, 'x') from (select level n from dual connect by level <= 3000) a, "
                                           "(select level n from dual connect by level <= 3000) b");
            const QString wide = wideOf(2000);
            qint64 tookMany = 0, tookWide = 0, tookAfter = 0;
            const QJsonObject first = ask(many, 10, &tookMany);
            const QJsonObject second = ask(wide, 1000, &tookWide);
            // the session is usable afterwards: the stop was the statement's alone
            const QJsonObject after = ask(m_pg || m_mysql ? QString("select 7") : QString("select 7 from dual"), 10, &tookAfter);
            const int wideRows = second.value("row_count").toInt();
            // the limits are exact: the row at the limit is the last kept, and
            // "more exist" is said only when a row more was there
            qint64 unused = 0;
            const QJsonObject exactText = ask(wideOf(800), 1000, &unused), overText = ask(wideOf(801), 1000, &unused);
            const QJsonObject exactRows = ask(shortOf(10), 10, &unused), overRows = ask(shortOf(11), 10, &unused);
            const auto shape = [](const QJsonObject &o)
            {
                return QString("%1%2%3").arg(o.value("row_count").toInt()).arg(o.value("more_rows_exist").toBool() ? "+" : "")
                       .arg(o.contains("error") ? " (" + o.value("error").toString().left(60) + ")" : QString());
            };
            const QString limits = QString("%1, %2, %3, %4").arg(shape(exactText), shape(overText), shape(exactRows), shape(overRows));
            step("Assistant: a query of many more rows, or of much more text, than asked for is read to its limit and no further, and the next one answers",
                 first.value("row_count").toInt() == 10 && first.value("more_rows_exist").toBool() && !first.contains("error") && tookMany < 15000
                 && wideRows == 800 && second.value("more_rows_exist").toBool() && !second.contains("error")
                 && limits == "800, 800+, 10, 10+"
                 && after.value("rows").toArray().at(0).toArray().at(0).toString() == "7",
                 QString("10 of very many rows: %1 rows, more exist: %2, %3 ms%4; 1,000 of 2,000 rows of 20,000 characters: %5 rows, more exist: %6, %7 ms%8; 800 and 801 such rows, 10 and 11 rows for a limit of 10 (+: more exist): %10; then \"select 7\": %9")
                     .arg(first.value("row_count").toInt()).arg(first.value("more_rows_exist").toBool()).arg(tookMany)
                     .arg(first.contains("error") ? " (" + first.value("error").toString().left(80) + ")" : QString())
                     .arg(wideRows).arg(second.value("more_rows_exist").toBool()).arg(tookWide)
                     .arg(second.contains("error") ? " (" + second.value("error").toString().left(80) + ")" : QString())
                     .arg(after.value("rows").toArray().at(0).toArray().at(0).toString()).arg(limits));
            // one value as long as everything that is kept, and a short one
            // after it in the same row
            const QString longFirst = m_pg || m_mysql ? QString("select repeat('x', 16000000) a, 'OK' b")
                                      : QString("select rpad(to_clob('x'), 16000000, 'x') a, 'OK' b from dual");
            const QJsonObject both = ask(longFirst, 10, &unused);
            const QJsonArray bothRow = both.value("rows").toArray().at(0).toArray();
            step("Assistant: a value as long as all the text that is kept leaves the values after it in its row as they are",
                 !both.contains("error") && both.value("row_count").toInt() == 1 && !both.value("more_rows_exist").toBool()
                 && bothRow.at(1).toString() == "OK" && bothRow.at(0).toString().size() == 2000 && both.value("long_values_cut").toBool(),
                 QString("rows: %1%2; the long value: %3 characters given, said to be cut: %4; the value after it: \"%5\"%6")
                     .arg(both.value("row_count").toInt()).arg(both.value("more_rows_exist").toBool() ? "+" : "")
                     .arg(bothRow.at(0).toString().size()).arg(both.value("long_values_cut").toBool()).arg(bothRow.at(1).toString().left(20))
                     .arg(both.contains("error") ? " (" + both.value("error").toString().left(80) + ")" : QString()));
            delete reader.data();
        }
        // a query that works for a long time, so that it has a plan to show
        // (a sleep has none); PostgreSQL has no plan of a running statement
        const QString longOne = m_pg ? QString("select pg_sleep(45)")
                                : m_mysql ? QString("select count(*) from information_schema.columns a join information_schema.columns b "
                                                    "on a.column_name <> b.column_name join information_schema.columns c "
                                                    "on c.ordinal_position <> a.ordinal_position")
                                : QString("select count(*) from (select level n from dual connect by level <= 20000) a, "
                                          "(select level n from dual connect by level <= 20000) b where a.n <> b.n + 1");
        const QString longWord = m_pg ? QString("sleep") : m_mysql ? QString("information_schema") : QString("connect by");
        sheet->editor()->setText(longOne);
        sheet->editor()->setCursorPosition(0, 3);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        waitUntil([&] { return sheet->stopEnabled(); }, 5);
        wait(1500);
        const bool started = sheet->stopEnabled();
        // the window's own pulse: the longest time the interface thread was
        // away while the tools were called
        QElapsedTimer beat;
        qint64 longest = 0;
        QTimer pulse;
        pulse.setInterval(50);
        QObject::connect(&pulse, &QTimer::timeout, &pulse, [&] { longest = qMax(longest, beat.restart()); });
        beat.start();
        pulse.start();
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        struct Call
        {
            const char *tool;
            QJsonObject input;
            bool needsWorksheet;
        };
        const QList<Call> calls
        {
            { "get_context", QJsonObject(), false },
            { "read_editor", QJsonObject(), false },
            { "list_objects", QJsonObject { { "name_like", editTable } }, false },
            { "describe_table", QJsonObject { { "table", editTable } }, false },
            { "run_query", QJsonObject { { "sql", "select count(*) from " + editTable } }, false },
            { "top_sql", QJsonObject { { "limit", 3 } }, false },
            { "sessions_and_locks", QJsonObject(), false },
            { "execute_statement", QJsonObject { { "sql", QString("update %1 set id = id where 1 = 0").arg(editTable) }, { "reason", "smoke test" } }, true },
            { "run_script", QJsonObject { { "script", QString("update %1 set id = id where 1 = 0;\n").arg(editTable) }, { "reason", "smoke test" } }, true },
        };
        QStringList problems, seen;
        for (const Call &each : calls)
        {
            const toAssistantTool *tool = toAssistantTools::find(each.tool);
            QJsonObject result;
            bool answered = false;
            QElapsedTimer took;
            took.start();
            if (tool)
                tool->run(each.input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            const qint64 ms = took.elapsed();
            const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
            const bool running = sheet->stopEnabled();
            if (!answered)
                problems << QString("%1: no answer in 15 s").arg(each.tool);
            else if (!running)
                problems << QString("%1: the statement of the worksheet no longer runs (%2)").arg(each.tool, text.left(160));
            else if (each.needsWorksheet && (!text.contains("is running a statement") || ms > 2000))
                problems << QString("%1: wanted a refusal at once, got %2 after %3 ms").arg(each.tool, text.left(200)).arg(ms);
            else if (!each.needsWorksheet && result.contains("error")
                     && !result.value("error").toString().startsWith("not permitted"))
                problems << QString("%1: %2").arg(each.tool, result.value("error").toString().left(160));
            else
                seen << QString("%1 %2 ms").arg(each.tool).arg(ms);
            if (!running)
                break;
        }
        // what the statement is doing, read from the assistant's session
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
            const QJsonObject line = result.value("session").toArray().at(0).toObject();
            // what each database says of a session that sleeps
            const QString waits = line.value("waiting_on").toString() + line.value("state").toString();
            const bool said = m_pg ? waits.contains("PgSleep") : m_mysql ? !waits.isEmpty() : waits.contains("on CPU");
            // the plan the statement runs with: Oracle, MySQL and MariaDB show it
            const qsizetype planned = result.value("plan").toArray().size();
            const bool plan = m_pg || planned > 0;
            QStringList errors;
            for (auto it = result.constBegin(); it != result.constEnd(); ++it)
                if (it.key().endsWith("_error") && !it.value().toString().startsWith("not permitted"))
                    errors << it.key() + ": " + it.value().toString().left(120);
            if (!answered || !result.value("running").toBool() || !result.value("statement").toString().contains(longWord)
                    || result.value("seconds_since_it_was_started").toInt() < 1 || !said || !plan || !errors.isEmpty() || !sheet->stopEnabled())
                problems << QString("running_statement: %1").arg(!answered ? QString("no answer") : text.left(700));
            else
                seen << QString("running_statement: %1 s, %2, %3 plan steps").arg(result.value("seconds_since_it_was_started").toInt()).arg(waits.left(40)).arg(planned);
        }
        // asked behind a long query of the assistant's own (one session: the
        // tool's statements wait their turn): the seconds are those of the
        // moment of the answer, not of the moment the call began
        if (problems.isEmpty())
        {
            const QString slow = m_pg ? QString("select pg_sleep(4)") : m_mysql ? QString("select sleep(4)")
                                 : QString("select max(dbms_random.value) from (select level from dual connect by level <= 3000) a, "
                                           "(select level from dual connect by level <= 3000) b");
            bool queried = false, answered = false;
            QString queryGave;
            QJsonObject result;
            QElapsedTimer took;
            took.start();
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", slow }, { "timeout_seconds", 60 } }, *session,
                                                     [&](const QJsonObject &given) { queryGave = QString::fromUtf8(QJsonDocument(given).toJson(QJsonDocument::Compact)).left(120); queried = true; });
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 60000; waited += 50)
                wait(50);
            const qint64 ms = took.elapsed();
            const int theirs = int(sheet->work().seconds);
            const int said = result.value("seconds_since_it_was_started").toInt(-1);
            if (!answered || !result.value("running").toBool() || ms < 2000 || said < theirs - 1 || said > theirs)
                problems << QString("running_statement behind a query of the assistant's own: answered after %1 ms with %2 s, the tab's clock says %3 s%4")
                         .arg(ms).arg(said).arg(theirs).arg(queried ? ", the query gave " + queryGave : ", the query not done");
            else
                seen << QString("behind an own query of %1 ms: %2 s of %3").arg(ms).arg(said).arg(theirs);
            for (int waited = 0; !queried && waited < 60000; waited += 50)
                wait(50);
        }
        // and through TOra's own actions: neither Stop nor an action that
        // executes the editor is done for the assistant now
        if (problems.isEmpty())
        {
            QString stopId, executeId;
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            {
                if (found.described.text == "Stop execution")
                    stopId = found.described.id;
                else if (executeId.isEmpty() && found.action->isEnabled() && found.described.path.contains("SQL Editor")
                         && toAssistantTools::actionExecutes(found.described) && toAssistantTools::actionRefused(found.described).isEmpty())
                    executeId = found.described.id;
            }
            for (const QString &id : { stopId, executeId })
            {
                QJsonObject result;
                bool answered = false;
                if (!id.isEmpty())
                    toAssistantTools::find("trigger_action")->run(QJsonObject { { "id", id } }, *session,
                                                                  [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 10000; waited += 50)
                    wait(50);
                const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                if (id.isEmpty() || !answered || !result.contains("error") || !sheet->stopEnabled())
                    problems << QString("trigger_action %1: %2").arg(id.isEmpty() ? QString(&id == &stopId ? "(no Stop action)" : "(no executing action)") : id,
                                                                     !answered ? QString("no answer") : text.left(200));
                else
                    seen << "trigger_action " + id + " refused";
            }
        }
        pulse.stop();
        const bool still = sheet->stopEnabled();
        if (still)
            sheet->stopStatement();
        waitUntil([&] { return !sheet->stopEnabled(); }, 50);
        waitIdle(sheet, 30);
        // the statement stopped: nothing runs, and the tool says so
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            if (!answered || !result.contains("running") || result.value("running").toBool())
                problems << "running_statement after the stop: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(200);
        }
        delete session.data();
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        step("Assistant while a statement of the worksheet runs: reading tools answer, the others say the session is taken, the statement goes on",
             started && still && problems.isEmpty() && longest < 3000,
             QString("statement started: %1, running at the end: %2; the window was away %3 ms at most; %4")
                 .arg(started).arg(still).arg(longest).arg(problems.isEmpty() ? seen.join(", ") : problems.join(" | ")));
        alive = look("assistant while a statement runs");
    }

    // The agent's statement ends the user's transaction through dynamic SQL,
    // which no check of its text sees: the result says so. On the scratch
    // table: a lock opens the transaction, changing nothing; it is rolled back.
    // Oracle: the dynamic SQL is a PL/SQL block.
    if (alive && sheet && !editTable.isEmpty() && m_oracle)
    {
        m_doing = "assistant: a transaction ended by dynamic SQL";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto run = [&](const QString &sql, int kind)
        {
            toAssistantContext::Outcome got;
            bool answered = false;
            session->runWithConsent(sql, kind, "smoke test", [&](const toAssistantContext::Outcome &outcome)
            {
                got = outcome;
                answered = true;
            });
            for (int waited = 0; !answered && waited < 15000; waited += 100)
                wait(100);
            return got;
        };
        const toAssistantContext::Outcome locked = run(QString("lock table %1 in row exclusive mode").arg(editTable), toAssistantTools::Change);
        const bool open = locked.ran && sheet->hasTransaction();
        const toAssistantContext::Outcome ended = run("begin execute immediate 'roll' || 'back'; end;", toAssistantTools::Block);
        const bool closed = !sheet->hasTransaction();
        delete session.data();
        step("Assistant: a rollback in dynamic SQL is reported, not denied", open && ended.ran && ended.transactionEnded && closed,
             QString("lock: %1, transaction open %2; block: %3, reported ended %4, open after %5")
             .arg(locked.ran ? QString("ran") : locked.message).arg(open).arg(ended.ran ? QString("ran") : ended.message)
             .arg(ended.transactionEnded).arg(!closed));
    }

    // Values as the database holds them. Oracle: numbers with their digits,
    // timestamps with fractions and zone, and the types of Oracle 23.
    // MySQL: DECIMAL digits, DATETIME(6), JSON, text in any script, bytes.
    if (alive && m_connection)
    {
        const auto value = [&](const QString &expression)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, "select " + expression + (m_pg ? "" : " from dual"), toQueryParams());
                const toQValue got = query.readValue();
                // what the grid shows: bytes in hex
                return got.isComplexType() ? got.userData() : m_oracle ? (QString) got : got.displayData();
            }
            catch (const QString &problem)
            {
                return "error: " + problem.left(80);
            }
        };
        struct Expected { const char *expression; const char *pattern; };
        static const Expected mysqlChecks[] =
        {
            { "1/3", "^0\\.3333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            // Qt's MySQL driver reads a DATETIME to the millisecond
            { "cast('2026-11-30 10:16:15.123456' as datetime(6))", "^2026-11-30 10:16:15\\.123$" },
            { "cast('2026-11-30 10:16:15' as datetime)", "^2026-11-30 10:16:15$" },
            { "cast('03:04:05.120' as time(3))", "^03:04:05\\.120$" },
            { "cast('03:04:05.987654' as time(6))", "^03:04:05\\.987654$" },
            { "cast('03:04:05' as time)", "^03:04:05$" },
            { "date '2026-11-30'", "^2026-11-30$" },
            { "true", "^1$" },
            { "json_object('a', 1)", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "_utf8mb4'\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d'", "^\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d$" },
            { "x'00ff'", "^00ff$" },
        };
        static const Expected pgChecks[] =
        {
            { "1/3::numeric", "^0\\.33333333333333333333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            { "timestamp '2026-11-30 10:16:15.123456'", "^2026-11-30 10:16:15\\.123456$" },
            { "timestamptz '2026-11-30 10:16:15.5+02'", "^2026-11-30 \\d\\d:\\d\\d:15\\.5[+-]\\d\\d(:\\d\\d)?$" },
            { "date '2026-11-30'", "^2026-11-30$" },
            { "'infinity'::date", "^infinity$" },
            { "'0044-03-15 BC'::date", "^0044-03-15 BC$" },
            { "interval '1 day 02:03:04'", "^1 day 02:03:04$" },
            { "true", "^(true|t)$" },
            { "'{\"a\": 1}'::jsonb", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "'\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d'::text", "^\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d$" },
            { "'\\x00ff'::bytea", "^00ff$" },
            { "'{1,2,3}'::int[]", "^\\{1,2,3\\}$" },
            { "'a0eebc99-9c0b-4ef8-bb6d-6bb9bd380a11'::uuid", "^\\{?a0eebc99-9c0b-4ef8-bb6d-6bb9bd380a11\\}?$" },
            { "'192.168.0.1/24'::inet", "^192\\.168\\.0\\.1/24$" },
        };
        static const Expected checks[] =
        {
            { "1/3", "^0\\.3333333333333333333333333333333333333333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            // a RAW has the bytes it holds, not the size of its column
            { "cast(hextoraw('00FF27') as raw(10))", "^00FF27$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            { "to_timestamp_tz('2026-11-30 10:16:15.123456 +02:00', 'YYYY-MM-DD HH24:MI:SS.FF TZH:TZM')",
              "^2026-11-30 10:16:15\\.123456\\d* \\+02:00$" },
            { "to_timestamp('2026-11-30 10:16:15.5', 'YYYY-MM-DD HH24:MI:SS.FF')", "^2026-11-30 10:16:15\\.50*$" },
            { "to_binary_float(1.5)", "^1\\.5" },
            { "to_binary_double(0.25)", "^2\\.5E-0*1$|^0\\.25$" },
            { "true", "^(TRUE|true|1)$" },
            { "json_object('a' value 1 returning json)", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "to_vector('[1,2,3]')", "^\\[\\s*1(\\.0+)?(E\\+0+)?\\s*,\\s*2" },
        };
        QStringList wrong, read;
        const QList<Expected> all = m_mysql ? QList<Expected>(std::begin(mysqlChecks), std::end(mysqlChecks))
                                    : m_pg ? QList<Expected>(std::begin(pgChecks), std::end(pgChecks))
                                    : QList<Expected>(std::begin(checks), std::end(checks));
        for (const Expected &check : all)
        {
            // BOOLEAN, the JSON type as a result and VECTOR came with Oracle 21 and 23
            const QByteArray expression(check.expression);
            if (m_oracle && m_connection->version() < "23"
                    && (expression == "true" || expression.contains("returning json") || expression.contains("to_vector")))
            {
                read << QString("%1: not in Oracle %2").arg(QString::fromUtf8(expression).left(12), m_connection->version());
                continue;
            }
            const QString got = value(QString::fromUtf8(check.expression));
            read << got.left(50);
            // A client older than 21 does not know the JSON type: the
            // database sends such a value to it as a BLOB. What the client
            // is, is the user's; noted, not a failure.
            if (QByteArray(check.expression).contains("returning json") && got.startsWith("Datatype: Oracle BLOB"))
            {
                read.last() = "JSON as a BLOB: an Oracle client older than 21";
                continue;
            }
            if (!QRegularExpression(QString::fromUtf8(check.pattern), QRegularExpression::CaseInsensitiveOption).match(got).hasMatch())
                wrong << QString("%1 gave \"%2\"").arg(QString::fromUtf8(check.expression).left(40), got.left(60));
        }
        step(m_mysql ? "Values as MySQL has them: DECIMAL digits, DATETIME(6), TIME with a fraction, JSON, Unicode, bytes"
             : m_pg ? "Values as PostgreSQL has them: numeric digits, timestamps to the microsecond, interval, JSON, Unicode, bytea, arrays, uuid, inet"
             : "Values as Oracle has them: NUMBER digits, timestamps, BINARY_*, BOOLEAN, JSON, VECTOR", wrong.isEmpty(),
             wrong.isEmpty() ? read.join(" | ") : wrong.join("; "));
    }

    // PostgreSQL: the type of each column of a result. Qt gave its number
    // as QSqlField::typeID() and stopped (6.8): every column read "UNKNOWN".
    if (alive && m_connection && m_pg)
    {
        QStringList types;
        QString problem;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, "select 1::int4, 'a'::text, now(), 1.5::numeric, true, '\\x00'::bytea", toQueryParams());
            for (const toCache::ColumnDescription &column : query.describe())
                types << column.Datatype.section(' ', 0, 0);   // without the size
        }
        catch (const QString &text)
        {
            problem = text;
        }
        step("PostgreSQL: a result's columns have their types", problem.isEmpty()
             && types.join(" ") == "INT4OID TEXTOID TIMESTAMPTZOID NUMERICOID BOOLOID BYTEAOID",
             problem.isEmpty() ? types.join(" ") : problem);
    }

    // Sorting the grid by a click on a header. Rows with the same key keep
    // their order ascending and turn around descending (as it always was);
    // on Oracle a LOB column too: sorting on it took the LOBs out of the
    // cells, which then read "deleted value(clone)".
    if (alive && sheet)
    {
        m_doing = "sort the grid";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        QStringList selects;
        for (int n = 1; n <= 6; ++n)
            selects << QString("select %1 n, %2 k, %3 c%4").arg(n).arg(n % 2)
                       .arg(m_oracle ? QString("to_clob('text %1')").arg(n) : QString("'text %1'").arg(n), m_pg ? "" : " from dual");
        sheet->editor()->setText(selects.join(" union all "));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        const bool triggered = trigger(sheet, "Execute current statement");
        QTableView *view = nullptr;
        for (int waited = 0; triggered && !view && waited < 20000; waited += 200)
        {
            wait(200);
            for (QTableView *candidate : sheet->findChildren<QTableView*>())
                if (candidate->isVisible() && candidate->model() && candidate->model()->rowCount() == 6 && candidate->model()->columnCount() == 4)
                    view = candidate;
        }
        QString up, down, lobs;
        if (view)
        {
            const auto column = [&](int which)
            {
                QStringList cells;
                for (int row = 0; row < view->model()->rowCount(); ++row)
                    cells << view->model()->index(row, which).data().toString();
                return cells.join(which == 1 ? "" : " | ");
            };
            view->sortByColumn(2, Qt::AscendingOrder);
            wait(200);
            up = column(1);
            view->sortByColumn(2, Qt::DescendingOrder);
            wait(200);
            down = column(1);
            view->sortByColumn(3, Qt::AscendingOrder);
            wait(200);
            view->sortByColumn(3, Qt::DescendingOrder);
            wait(200);
            lobs = column(3);
        }
        step("Grid: sorted by a column, rows with the same key in their order, a LOB column unharmed",
             up == "246135" && down == "531642" && !lobs.contains("deleted value") && !lobs.isEmpty(),
             !view ? QString("no grid with the six rows") : QString("ascending %1, descending %2, third column after sorting on it: %3").arg(up, down, lobs.left(120)));
        alive = look("sort the grid");
    }

    // A column of numbers and codes is sorted the same way whatever order
    // its rows came in; the row that is selected stays selected; and a grid
    // that has read more rows since is sorted again when asked the same way.
    if (alive && sheet)
    {
        m_doing = "sort a column of mixed values";
        const auto run = [&](const QString &sql, int columns, int atLeast) -> QTableView*
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            QTableView *view = nullptr;
            const bool triggered = trigger(sheet, "Execute current statement");
            for (int waited = 0; triggered && !view && waited < 20000; waited += 200)
            {
                wait(200);
                for (QTableView *candidate : sheet->findChildren<QTableView*>())
                    if (candidate->isVisible() && candidate->model() && candidate->model()->rowCount() >= atLeast
                            && candidate->model()->columnCount() == columns)
                        view = candidate;
            }
            return view;
        };
        const auto column = [](QTableView *view, int which, int most)
        {
            QStringList cells;
            for (int row = 0; row < view->model()->rowCount() && row < most; ++row)
                cells << view->model()->index(row, which).data().toString();
            return cells.join(' ');
        };
        const QString dual = m_pg ? "" : " from dual";
        QString up, down, chosen;
        if (QTableView *view = run(QString("select '1a' c%1 union all select '10'%1 union all select '2'%1").arg(dual), 2, 3))
        {
            view->sortByColumn(1, Qt::AscendingOrder);
            wait(200);
            up = column(view, 1, 10);
            for (int row = 0; row < view->model()->rowCount(); ++row)
                if (view->model()->index(row, 1).data().toString() == "10")
                    view->setCurrentIndex(view->model()->index(row, 1));
            view->sortByColumn(1, Qt::DescendingOrder);
            wait(200);
            down = column(view, 1, 10);
            chosen = view->currentIndex().data().toString() + " in row " + QString::number(view->currentIndex().row() + 1);
        }
        // more rows than the first reading takes, the largest first
        const int many = 5000;
        const QString big = m_pg ? QString("select %1 - g n from generate_series(0, %1 - 1) g").arg(many)
                            : m_mysql ? QString("select n from (select row_number() over () n from information_schema.columns a, "
                                                "information_schema.columns b limit %1) t order by n desc").arg(many)
                            : QString("select %1 - level + 1 n from dual connect by level <= %1").arg(many);
        int first = 0, all = 0;
        bool ordered = false;
        QString head;
        if (QTableView *view = run(big, 2, 1))
        {
            QAbstractItemModel *model = view->model();
            first = model->rowCount();
            model->sort(1, Qt::AscendingOrder);
            for (int waited = 0; model->rowCount() < many && waited < 60000; waited += 100)
            {
                if (model->canFetchMore(QModelIndex()))
                    model->fetchMore(QModelIndex());
                wait(100);
            }
            all = model->rowCount();
            model->sort(1, Qt::AscendingOrder);
            wait(200);
            ordered = all == many;
            for (int row = 0; ordered && row < all; ++row)
                ordered = model->index(row, 1).data().toString().remove(QRegularExpression("[^0-9]")).toInt() == row + 1;
            head = column(view, 1, 3);
        }
        const bool tried = first > 0 && first < all;
        step("Grid: a column of numbers and codes is in one order however its rows came, the chosen row stays chosen, and rows read after a sort are sorted when the same sort is asked again",
             up == "2 10 1a" && down == "1a 10 2" && chosen == "10 in row 2" && tried && ordered,
             QString("ascending: %1; descending: %2; chosen: %3; %4 of %5 rows there at the first sort%6; in order after the second: %7 (begins %8)")
                 .arg(up, down, chosen).arg(first).arg(all).arg(tried ? "" : " - not tried: every row was there already").arg(ordered).arg(head));
        alive = look("sort a column of mixed values");
    }

    // A LONG longer than one piece of the fetch (8 KB): the text of a view.
    // Rows with one were lost without an error when they came first. Oracle's.
    if (alive && m_connection && m_oracle)
    {
        const auto rows = [&](const QString &sql, QStringList &names, QList<int> &lengths)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                while (!query.eof())
                {
                    names << (QString) query.readValue();
                    toQValue text = query.readValue();
                    lengths << (text.isComplexType() ? text.userData() : (QString) text).size();
                }
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        const QString big = otherSession("select view_name from (select view_name from user_views where text_length > 8192 "
                                         "order by text_length) where rownum = 1");
        const QString bigLength = otherSession(QString("select text_length from user_views where view_name = '%1'").arg(big));
        const QString shortView = otherSession("select view_name from (select view_name from user_views where text_length < 1000 "
                                           "order by text_length desc) where rownum = 1");
        if (big == "(none)" || shortView == "(none)")
            step("LONG over 8 KB: a view's text whole", true, "no view of this user has text over 8 KB and one under 1 KB: not tested");
        else
        {
            QStringList alone, firstOfTwo, afterShort;
            QList<int> aloneLength, firstLength, afterLength;
            QString why = rows(QString("select view_name, text from user_views where view_name = '%1'").arg(big), alone, aloneLength);
            if (why.isEmpty())
                why = rows(QString("select view_name, text from user_views where view_name in ('%1', '%2') order by text_length desc").arg(big, shortView),
                           firstOfTwo, firstLength);
            if (why.isEmpty())
                why = rows(QString("select view_name, text from user_views where view_name in ('%1', '%2') order by text_length").arg(big, shortView),
                           afterShort, afterLength);
            const int expected = bigLength.toInt();
            step("LONG over 8 KB: a view's text whole, alone, first of two and after a short one",
                 why.isEmpty() && alone == QStringList { big } && aloneLength.value(0) == expected
                 && firstOfTwo == QStringList({ big, shortView }) && firstLength.value(0) == expected
                 && afterShort == QStringList({ shortView, big }) && afterLength.value(1) == expected,
                 !why.isEmpty() ? why
                 : QString("%1 (%2 characters): alone %3 rows %4; first of two %5 rows %6; after a short one %7 rows %8")
                   .arg(big, bigLength).arg(alone.size()).arg(aloneLength.value(0)).arg(firstOfTwo.size()).arg(firstLength.value(0))
                   .arg(afterShort.size()).arg(afterLength.value(1)));
        }
    }

    // Long values of the kinds read as text. A JSON value of over 32,767
    // bytes failed the query (ORA-40478) and a VECTOR was cut there without
    // a word: both come whole now. A LONG past the limit of the preferences
    // is cut as before, and its cell says so.
    if (alive && m_connection && m_oracle)
    {
        const auto one = [&](const QString &sql, QString &text)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                if (!query.eof())
                {
                    toQValue got = query.readValue();
                    text = got.isComplexType() ? got.userData() : (QString) got;
                }
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        QStringList says, wrong;
        {
            // a document with letters outside ASCII, read through toQuery
            QString document;
            const QString why = one(QString::fromUtf8("select xmltype('<d>\u00e9\u20ac \u4e2d</d>') x from dual"), document);
            says << QString("XMLTYPE \"%1\"%2").arg(document.simplified(), why.isEmpty() ? QString() : ": " + why);
            if (!why.isEmpty() || !document.contains(QString::fromUtf8("<d>\u00e9\u20ac \u4e2d</d>")))
                wrong << "the XMLTYPE with letters outside ASCII";
        }
        if (m_connection->version() < "23")
            says << QString("JSON and VECTOR: not in Oracle %1").arg(m_connection->version());
        else
        {
            QString json, vector;
            QString why = one("select json_arrayagg(rpad('z', 1000, 'z') returning json) j from dual connect by level <= 60", json);
            // A client older than 21 is given JSON as text in a BLOB: it is
            // read as the text all the same, with any client.
            says << QString("JSON of %1 characters%2").arg(json.size()).arg(why.isEmpty() ? QString() : ": " + why);
            if (!why.isEmpty() || json.size() != 60181 || !json.startsWith("[\"zzzz") || !json.endsWith("zzzz\"]"))
                wrong << "the JSON value";
            {
                // a document read in several pieces, with letters of two
                // bytes all along it: none is broken where a piece ends
                QString wide;
                why = one(QString::fromUtf8("select json_arrayagg(rpad('\u00e9', 999, '\u00e9') || level returning json) j from dual connect by level <= 400"), wide);
                const qsizetype letters = wide.count(QChar(0x00e9)), broken = wide.count(QChar(0xfffd));
                says << QString("JSON of %1 characters in several pieces: %2 letters of two bytes, %3 broken%4").arg(wide.size()).arg(letters).arg(broken)
                        .arg(why.isEmpty() ? QString() : ": " + why);
                if (!why.isEmpty() || letters != 400 * 999 || broken || !wide.endsWith("400\"]"))
                    wrong << "the JSON value read in several pieces";
            }
            {
                // letters outside ASCII in a document, and a BLOB of the
                // user's own beside it, which stays a BLOB
                QStringList row;
                QString problem;
                bool blobKept = false;
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, QString::fromUtf8("select json('{\"n\":\"\u00e9\u20ac \u4e2d\"}') j, "
                                  "to_blob(utl_raw.cast_to_raw('{\"plain\":1}')) b from dual"), toQueryParams());
                    if (!query.eof())
                    {
                        toQValue j = query.readValue(), b = query.readValue();
                        row << (j.isComplexType() ? j.userData() : (QString) j);
                        blobKept = b.isComplexType();
                    }
                }
                catch (const QString &text)
                {
                    problem = text;
                }
                says << QString("JSON beside a BLOB: \"%1\", the BLOB a BLOB: %2%3").arg(row.value(0)).arg(blobKept)
                        .arg(problem.isEmpty() ? QString() : ": " + problem);
                if (!problem.isEmpty() || !blobKept || !row.value(0).contains(QString::fromUtf8("\u00e9\u20ac \u4e2d")))
                    wrong << "the JSON value beside a BLOB";
            }
            why = one("select to_vector('[' || rtrim(xmlcast(xmlagg(xmlelement(e, level || ',') order by level) as clob), ',') || ']') v "
                      "from dual connect by level <= 8000", vector);
            if (vector.startsWith("Datatype: Oracle CLOB"))
                says << "VECTOR as a CLOB: an Oracle client older than 23";
            else
            {
                says << QString("VECTOR of %1 characters, %2 numbers%3").arg(vector.size()).arg(vector.count(',') + 1).arg(why.isEmpty() ? QString() : ": " + why);
                if (!why.isEmpty() || vector.count(',') != 7999 || !vector.startsWith("[1") || !vector.endsWith("E+003]"))
                    wrong << "the VECTOR value";
            }
        }
        const int most = toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::MaxLong).toInt();
        // a view of the test's own whose text is longer than the limit (made here, dropped here)
        if (most <= 0)
            says << "LONG past the limit: there is no limit set, not tested";
        else
        {
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, sql, toQueryParams());
                    query.eof();
                    return QString();
                }
                catch (const QString &problem)
                {
                    return problem;
                }
            };
            QStringList columns;
            for (int i = 0; i <= most / 100 + 20; ++i)
                columns << QString("'%1' c%2").arg(QString(90, QChar('a' + i % 26))).arg(i);
            QString why = run("create or replace view TORA_SMOKE_LONG_V as select " + columns.join(", ") + " from dual");
            QString text, lengthSaid;
            if (why.isEmpty())
            {
                one("select text_length from user_views where view_name = 'TORA_SMOKE_LONG_V'", lengthSaid);
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, QString("select view_name, text from user_views where view_name = 'TORA_SMOKE_LONG_V'"), toQueryParams());
                    if (!query.eof())
                    {
                        query.readValue();
                        toQValue got = query.readValue();
                        text = got.isComplexType() ? got.userData() : (QString) got;
                    }
                }
                catch (const QString &problem)
                {
                    why = problem;
                }
            }
            const QString dropped = run("drop view TORA_SMOKE_LONG_V");
            const QString mark = QString(" {cut: the first %1 characters}").arg(QLocale(QLocale::English).toString(most));
            says << QString("a LONG of %1 characters past the limit of %2: %3 characters read, ends \"%4\"%5%6").arg(lengthSaid).arg(most).arg(text.size())
                    .arg(text.right(40).simplified(), why.isEmpty() ? QString() : ": " + why, dropped.isEmpty() ? QString() : "; drop: " + dropped);
            if (!why.isEmpty() || !dropped.isEmpty() || lengthSaid.toInt() <= most || !text.endsWith(mark) || text.size() != most + mark.size())
                wrong << "the LONG cut at the limit";
        }
        step("Long values on Oracle: JSON and VECTOR whole, a LONG cut at its limit says so", wrong.isEmpty(),
             (wrong.isEmpty() ? QString() : "WRONG: " + wrong.join(", ") + ". ") + says.join("; "));
    }

    // The file of an editor: a change made to it by another program is asked
    // about, also after a Save As that was canceled, an Open that failed
    // and a "No" to the question; and opening another file over a changed
    // text does what the button chosen says.
    {
        m_doing = "editor files";
        QTemporaryDir folder;
        toWorksheetText *editor = sheet->editor();
        const QString textWas = editor->text();
        const auto closeMessages = [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top); message && message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        };
        const auto put = [&](const QString &name, const QByteArray &bytes)
        {
            QFile file(folder.filePath(name));
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
                file.write(bytes);
            file.close();
            return folder.filePath(name);
        };
        // boxes shown and the button pressed in each, by its text
        int boxes = 0;
        QString press = "No";
        QTimer presser;
        connect(&presser, &QTimer::timeout, this, [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible())
                    for (QAbstractButton *button : box->buttons())
                        if (button->text().remove('&') == press)
                        {
                            ++boxes;
                            button->click();
                            return;
                        }
        });
        m_answersOwn = true;
        presser.start(100);
        const auto asked = [&](const std::function<void()> &change)
        {
            const int before = boxes;
            change();
            wait(1200);
            return boxes - before;
        };
        const QString one = put("one.sql", "select 1 from dual"), two = folder.filePath("two.sql");
        QStringList wrong;
        editor->openFilename(one);
        wait(300);
        if (asked([&] { put("one.sql", "select 11 from dual"); }) != 1)
            wrong << "a change to the opened file was not asked about once";
        if (asked([&] { put("one.sql", "select 12 from dual"); }) != 1)
            wrong << "after No, the next change was not asked about";
        // Save As, canceled in the dialog
        qputenv("TORA_TEST_SAVE_FILE_AS", "<cancel>");
        const bool canceled = !editor->editSave(true);
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        if (!canceled || asked([&] { put("one.sql", "select 13 from dual"); }) != 1)
            wrong << "after a canceled Save As, a change was not asked about";
        // an Open that fails
        bool threw = false;
        try
        {
            editor->openFilename(folder.filePath("none.sql"));
        }
        catch (...)
        {
            threw = true;
        }
        wait(300);
        closeMessages();
        if (!threw || editor->filename() != one || asked([&] { put("one.sql", "select 14 from dual"); }) != 1)
            wrong << QString("after an Open that failed (threw %1, file %2), a change was not asked about").arg(threw).arg(QFileInfo(editor->filename()).fileName());
        // another program saves by putting a new file in its place; Yes reads it
        press = "Yes";
        if (asked([&] { put("new.sql", "select 15 from dual"); QFile::remove(one); QFile::rename(folder.filePath("new.sql"), one); }) != 1
                || editor->text() != "select 15 from dual")
            wrong << "a file replaced by another was not asked about and read: the editor holds " + editor->text().left(30);
        press = "No";
        if (asked([&] { put("one.sql", "select 16 from dual"); }) != 1)
            wrong << "after such a replacement, the next change was not asked about";
        // Save As to another file: that one is watched, the first no more
        qputenv("TORA_TEST_SAVE_FILE_AS", two.toUtf8());
        const bool savedAs = editor->editSave(true);
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        wait(300);
        if (!savedAs || asked([&] { put("two.sql", "select 2 from dual"); }) != 1 || asked([&] { put("one.sql", "select 17 from dual"); }) != 0)
            wrong << "after Save As, the new file was not watched alone";
        step("SQL Editor: a file changed by another program is asked about each time, also after a canceled Save As, a failed Open and a \"No\"",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 questions answered").arg(boxes) : wrong.join(" | "));

        // opening a file over a text that was changed
        QStringList openWrong;
        const QString three = put("three.sql", "select 3 from dual");
        const auto openOver = [&](const QString &button)
        {
            editor->setText("a draft");
            editor->setModified(true);
            press = button;
            const bool opened = editor->editOpen(three);
            wait(300);
            return opened;
        };
        // Discard: the file is opened here
        if (!openOver("Discard") || editor->text() != "select 3 from dual" || editor->filename() != three)
            openWrong << "Discard did not open the file: the editor holds " + editor->text().left(30);
        // Save: the draft goes to the editor's file, then the other is opened
        editor->openFilename(two);
        wait(200);
        if (!openOver("Save") || editor->text() != "select 3 from dual" || Utils::toReadFile(two) != "a draft")
            openWrong << QString("Save did not save and open: the editor holds [%1], its file had [%2]").arg(editor->text().left(30), Utils::toReadFile(two).left(30));
        // Save that is canceled at the name: the draft stays
        editor->setFilename(QString());
        qputenv("TORA_TEST_SAVE_FILE_AS", "<cancel>");
        const bool openedAnyway = openOver("Save");
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        if (openedAnyway || editor->text() != "a draft" || !editor->isModified())
            openWrong << "a Save canceled at the file name did not keep the draft: the editor holds " + editor->text().left(30);
        presser.stop();
        m_answersOwn = false;
        step("SQL Editor: opening a file over a changed text saves it, or discards it, as chosen, and a Save that is canceled keeps the text",
             openWrong.isEmpty(), openWrong.isEmpty() ? QString("Discard, Save, Save canceled") : openWrong.join(" | "));
        editor->openFilename(three);     // a file that stays: none of the folder is watched for long
        editor->setFilename(QString());
        editor->setText(textWas);
        editor->setModified(false);
        closeMessages();
        m_doing = "connect";
    }
}
