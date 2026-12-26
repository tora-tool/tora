// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "main/tosmoketestparts.h"

void toSmokeTest::runPart4()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    // Save last SQL, then Insert saved and Recall: their buttons open their
    // menus on a click (they did nothing), and Recall runs the saved
    // statement itself, not what stands in the editor
    if (alive && sheet)
    {
        m_doing = "SQL Editor: saved SQL";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        // PostgreSQL has no DUAL
        const QString dual = m_pg ? QString() : QString(" from dual");
        sheet->editor()->setText("select 'tora recall test' saved" + dual);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 20, nullptr);
        trigger(sheet, "Save last SQL");
        wait(300);
        QStringList why;
        QMenu *recall = nullptr;
        for (QToolButton *button : sheet->findChildren<QToolButton*>())
        {
            QAction *action = button->defaultAction();
            if (!action || !action->menu())
                continue;
            const QString text = action->text();
            if (text != "Run current saved SQL" && text != "Insert current saved SQL")
                continue;
            if (button->popupMode() != QToolButton::InstantPopup)
                why << text + ": opens only when held";
            emit action->menu()->aboutToShow();
            bool listed = false;
            for (QAction *entry : action->menu()->actions())
                listed = listed || entry->data().toString().contains("tora recall test");
            if (!listed)
                why << text + ": the saved statement is not listed";
            if (text == "Run current saved SQL")
                recall = action->menu();
        }
        // both are among the actions the assistant is shown
        QStringList listed;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            listed << found.described.text;
        for (const char *name : { "Insert current saved SQL", "Run current saved SQL" })
            if (!listed.contains(QString::fromLatin1(name)))
                why << QString::fromLatin1(name) + ": not among the assistant's actions";
        // something else in the editor: Recall runs the saved statement
        sheet->editor()->setText("select 'not this one' other" + dual);
        QStringList row;
        if (recall)
            for (QAction *entry : recall->actions())
                if (entry->data().toString().contains("tora recall test"))
                {
                    emit recall->triggered(entry);
                    break;
                }
        if (!recall)
            why << "no Recall button";
        else if (!waitForRows(sheet, 20, &row) || !row.join(" ").contains("tora recall test"))
            why << "Recall gave: " + row.join(" | ");
        step("SQL Editor: Insert saved and Recall open on a click and Recall runs the saved statement", why.isEmpty(), why.join("; "));
        sheet->editor()->setModified(false);
    }

    // Read All of the grid, triggered as the assistant does (not from the
    // menu on the right mouse button): it did nothing
    if (alive && sheet)
    {
        m_doing = "SQL Editor: Read All";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(m_oracle ? "select object_name from all_objects" : "select * from information_schema.columns");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        const int first = toAssistantGui::readGrid(sheet, 1).loaded;
        QAction *readAll = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Read All")
                readAll = found.action;
        if (readAll)
            readAll->trigger();
        int after = first;
        for (int waited = 0; after <= first && waited < 20000; waited += 500)
        {
            wait(500);
            after = toAssistantGui::readGrid(sheet, 1).loaded;
        }
        step("SQL Editor: Read All, triggered as the assistant does, reads every row", readAll && after > first,
             !readAll ? QString("no Read All among the actions") : QString("%1 rows loaded, then %2").arg(first).arg(after));
        sheet->editor()->setModified(false);
    }

    // Messages lists every statement; the newest is the one row selected
    if (alive && sheet)
    {
        m_doing = "SQL Editor: Messages selects one row";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        const QString dual = m_oracle ? " from dual" : QString();
        for (const QString &sql : { "select 1 a" + dual, "select 2 b" + dual, "select 3 c" + dual })
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitForRows(sheet, 20, nullptr);
            waitIdle(sheet, 20);
        }
        int rows = 0, selected = -1;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                    if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                    {
                        rows = list->topLevelItemCount();
                        selected = list->selectedItems().size();
                    }
        step("SQL Editor: Messages has the newest statement selected, and only that one", rows >= 3 && selected == 1,
             QString("%1 rows, %2 selected").arg(rows).arg(selected));
        sheet->editor()->setModified(false);
    }

    // The same through the assistant's tools while the keyboard is in a
    // window of its own (the chat): trigger_action by id, then read_results
    if (alive && sheet && m_connection)
    {
        m_doing = "SQL Editor: Read All by trigger_action with the keyboard elsewhere";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        sheet->editor()->setText(m_oracle ? "select object_name from all_objects" : "select * from information_schema.columns");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        QPlainTextEdit chat;
        chat.setWindowTitle("chat");
        chat.show();
        chat.activateWindow();
        chat.setFocus();
        QCoreApplication::processEvents();
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto call = [&](const char *name, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *tool = toAssistantTools::find(name))
                tool->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            return result;
        };
        QString id;
        for (const QJsonValue &each : call("list_actions", QJsonObject { { "words", "read all" } }).value("actions").toArray())
            if (each.toObject().value("text").toString() == "Read All")
                id = each.toObject().value("id").toString();
        const QJsonObject before = call("read_results", QJsonObject { { "max_rows", 1 } });
        const QJsonObject triggered = id.isEmpty() ? QJsonObject() : call("trigger_action", QJsonObject { { "id", id } });
        QJsonObject after = before;
        for (int waited = 0; !after.value("grid_has_read_every_row").toBool() && waited < 20000; waited += 500)
        {
            wait(500);
            after = call("read_results", QJsonObject { { "max_rows", 1 } });
        }
        // an action that opens a dialog has been carried out, and the answer says so
        QString aboutId;
        for (const QJsonValue &each : call("list_actions", QJsonObject { { "words", "about" } }).value("actions").toArray())
            if (each.toObject().value("text").toString().remove('&').startsWith("About TOra"))
                aboutId = each.toObject().value("id").toString();
        // (the dialog's own loop runs inside the call: the answer is taken and
        // the dialog closed from a timer)
        m_answersOwn = true;
        QJsonObject opened;
        bool aboutAnswered = false, aboutShown = false;
        if (const toAssistantTool *tool = toAssistantTools::find("trigger_action"); tool && !aboutId.isEmpty())
        {
            QTimer closer;
            connect(&closer, &QTimer::timeout, this, [&]
            {
                if (!aboutAnswered)
                    return;
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (top->isVisible() && top->windowTitle().startsWith("About TOra"))
                    {
                        aboutShown = true;
                        top->close();
                    }
            });
            closer.start(100);
            tool->run(QJsonObject { { "id", aboutId } }, *session, [&](const QJsonObject &given) { opened = given; aboutAnswered = true; });
            for (int waited = 0; !(aboutAnswered && aboutShown) && waited < 10000; waited += 100)
                wait(100);
            closer.stop();
        }
        wait(300);
        m_answersOwn = false;
        step("Assistant: trigger_action on an action that opens a dialog answers that it was carried out, with the dialog open",
             aboutShown && !opened.contains("error"),
             QString("id \"%1\"; dialog open: %2; answer: %3").arg(aboutId).arg(aboutShown)
                 .arg(QString::fromUtf8(QJsonDocument(opened).toJson(QJsonDocument::Compact)).left(180)));
        chat.close();
        step("Assistant: trigger_action Read All with the keyboard in the chat reads every row, and read_results says so",
             !id.isEmpty() && !triggered.contains("error") && !before.value("grid_has_read_every_row").toBool()
             && after.value("grid_has_read_every_row").toBool()
             && after.value("rows_loaded_in_the_grid").toInt() > before.value("rows_loaded_in_the_grid").toInt(),
             QString("id \"%1\"; trigger: %2; before %3 rows (all read: %4), after %5 rows (all read: %6)")
                 .arg(id, QString::fromUtf8(QJsonDocument(triggered).toJson(QJsonDocument::Compact)).left(150))
                 .arg(before.value("rows_loaded_in_the_grid").toInt()).arg(before.value("grid_has_read_every_row").toBool())
                 .arg(after.value("rows_loaded_in_the_grid").toInt()).arg(after.value("grid_has_read_every_row").toBool()));
        // a NULL is not an empty text (on Oracle an empty text is a NULL)
        sheet->editor()->setText(m_oracle ? "select null as a, 'x' as c from dual" : "select null as a, '' as b, 'x' as c");
        sheet->editor()->setCursorPosition(0, 5);
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        wait(300);
        const QJsonArray cells = call("read_results", QJsonObject { { "max_rows", 1 } }).value("rows").toArray().at(0).toArray();
        const QString given = QString::fromUtf8(QJsonDocument(cells).toJson(QJsonDocument::Compact));
        const QJsonArray asked = call("run_query", QJsonObject { { "sql", m_oracle ? "select null as a, 'x' as c from dual"
                                                                                   : "select null as a, '' as b, 'x' as c" } })
                                 .value("rows").toArray().at(0).toArray();
        const QString queried = QString::fromUtf8(QJsonDocument(asked).toJson(QJsonDocument::Compact));
        step("Assistant: read_results and run_query give a NULL as null and an empty text as \"\"",
             given == (m_oracle ? "[null,\"x\"]" : "[null,\"\",\"x\"]") && queried == given, given + " / " + queried);
        // the same in a list of a tool (MySQL's sessions have no transaction as a rule: NULL there)
        if (!m_oracle && !m_pg)
        {
            QPointer<toToolWidget> sessions;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (!sessions && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Sessions" && tool->canHandle(*m_connection))
                    sessions = tool->createWindow();
            QString listed;
            bool nullCell = false;
            if (sessions)
            {
                toWorkSpaceSingle::Instance().setCurrentTool(sessions);
                waitUntil([&] {
                    const QJsonArray rows = call("read_results", QJsonObject { { "max_rows", 20 } }).value("rows").toArray();
                    listed = QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Compact));
                    for (const QJsonValue &row : rows)
                        for (const QJsonValue &cell : row.toArray())
                            if (cell.isNull())
                                nullCell = true;
                    return nullCell;
                }, 15);
                toWorkSpaceSingle::Instance().closeToolWidget(sessions);
                toWorkSpaceSingle::Instance().setCurrentTool(sheet);
            }
            step("Assistant: read_results gives a NULL of a tool's list as null too (Sessions)",
                 nullCell, listed.left(260));
        }
        delete session.data();
        sheet->editor()->setModified(false);
    }

    // A statement that changes the state of its session: the tab keeps the
    // session from then on, says so, and the next statement finds what was
    // set. With no transaction open each statement took any free session of
    // the pool; here the first statement's session, if it went back to the
    // pool, is held by the test, so that the second cannot have it by luck.
    if (alive && sheet && m_connection)
    {
        m_doing = "SQL Editor: a tab keeps its session after a statement that changes it";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        if (sheet->hasTransaction())
            rollBack(sheet);
        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
        QAction *lock = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Lock connection to this worksheet")
                lock = found.action;
        if (lock && lock->isChecked())
            lock->setChecked(false);
        wait(300);
        // the tool's own line, or the one that stands for it where its toolbar is drawn anew
        QLabel *says = sheet->findChild<QLabel*>("worksheetKeepsSession");
        if (says && !says->isVisible())
            if (QLabel *stands = sheet->findChild<QLabel*>("flowSheetKeeps"))
                says = stands;
        const bool saidBefore = says && says->isVisible();
        const auto run = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitRan(sheet, 30);
        };
        run(m_pg ? "set tora.pin = 'held'" : m_mysql ? "set @tora_pin = 'held'"
            : "alter session set nls_date_format = 'YYYY\"-held-\"MM'");
        const bool kept = sheet->keepsSession(), said = says && says->isVisible(), ticked = lock && lock->isChecked();
        const QString mine = sheet->work().session.join(",");
        bool marked = false;
        if (const QSharedPointer<toConnectionSubLoan> its = sheet->assistantLoan())
            marked = (*its)->isAltered();
        // the sessions of the pool, taken one after the other: the tab's is
        // not among them, and what is taken goes back afterwards, so that
        // there are several to choose from
        bool pooled = false;
        {
            std::vector<std::unique_ptr<toConnectionSubLoan>> loans;
            for (int i = 0; i < 5 && !pooled; ++i)
                try
                {
                    loans.emplace_back(new toConnectionSubLoan(*m_connection));
                    QStringList ids;
                    for (const toQValue &id : (*loans.back())->sessionId())
                        ids << id.displayData();
                    pooled = !mine.isEmpty() && ids.join(",") == mine;
                    if (pooled)
                    {
                        // held while the second statement runs
                        run(m_pg ? "select current_setting('tora.pin', true) v" : m_mysql ? "select @tora_pin v"
                            : "select to_char(date '2026-03-04') v from dual");
                    }
                }
                catch (...)
                {
                    break;
                }
        }
        if (!pooled)
            run(m_pg ? "select current_setting('tora.pin', true) v" : m_mysql ? "select @tora_pin v"
                : "select to_char(date '2026-03-04') v from dual");
        frontTab(sheet, "Result");
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 2);
        const QString got = grid.rows.isEmpty() ? QString("(no rows)") : grid.rows.first().join(" ");
        const bool held = got.contains("held");
        const QString after = sheet->work().session.join(",");
        // the button releases it again
        if (lock && lock->isChecked())
            lock->setChecked(false);
        wait(300);
        const bool released = !sheet->keepsSession() && says && !says->isVisible();
        step(m_doing + ": it says so, and the next statement finds the setting",
             !saidBefore && kept && said && ticked && !pooled && held && after == mine && !mine.isEmpty() && released,
             QString("said before: %1; after the statement: keeps %2, says so %3, button ticked %4; its session in the pool: %5; "
                     "the next statement read \"%6\" in session %7 (was %8); released by the button: %9")
                 .arg(saidBefore).arg(kept).arg(said).arg(ticked).arg(pooled).arg(got.left(60), after, mine).arg(released));
        // Nobody else is lent a session in which a statement of the user's
        // has set something: nothing puts a session back as it was. The
        // tab's session is marked so (read here before the button released
        // it), and a session so marked is closed when it is given back.
        // (A setting is the wrong witness on PostgreSQL, where the rollback
        // of a returned session takes a SET with it; the session's id is not.)
        {
            const QString self = m_oracle ? "select sys_context('userenv', 'sid') || ',' || sys_context('userenv', 'sessionid') from dual"
                                 : m_pg ? "select pg_backend_pid()" : "select connection_id()";
            QString error, gone;
            QStringList lent;
            try
            {
                {
                    toConnectionSubLoan one(*m_connection);
                    toQuery who(one, self, toQueryParams());
                    gone = (QString) who.readValue();
                    one->setAltered();
                }
                std::vector<std::unique_ptr<toConnectionSubLoan>> loans;
                for (int i = 0; i < 6; ++i)
                {
                    loans.emplace_back(new toConnectionSubLoan(*m_connection));
                    toQuery who(*loans.back(), self, toQueryParams());
                    lent << (QString) who.readValue();
                }
            }
            catch (const QString &said)
            {
                error = said;
            }
            step("Session pool: a session in which a statement of the user's changed something is marked, and is closed when it is given back, not lent again",
                 marked && error.isEmpty() && !gone.isEmpty() && lent.size() == 6 && !lent.contains(gone),
                 QString("the tab's session marked: %1; a marked session %2 given back; lent after it: %3 %4").arg(marked).arg(gone, lent.join(" "), error));
        }
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
    }

    // The server closes a session that was idle too long (MySQL's
    // wait_timeout, 8 hours by default; PostgreSQL's idle timeouts): the
    // next statement says so, the session is dropped with no transaction
    // left (closing TOra was refused, its ROLLBACK failing), and the one
    // after runs in a new session. Made to happen in 2 seconds here
    if (alive && sheet && (m_mysql || m_pg))
    {
        m_doing = "SQL Editor: the server closes an idle session";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitRan(sheet, 30);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        m_seen += message->Message->text().simplified().left(200);
                        message->Message->clear();
                        message->hide();
                    }
        };
        m_seen.clear();
        // the session is kept by the worksheet for this: with none kept and
        // no transaction open, each statement takes any free session of the
        // pool, and the setting went to one and the query to another
        QAction *keep = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Lock connection to this worksheet")
                keep = found.action;
        const bool kept = keep && keep->isChecked();
        if (keep && !kept)
            keep->setChecked(true);
        wait(300);
        // PostgreSQL's time is longer than the test waits between its
        // statements: the session was closed before the second setting
        run(m_pg ? "set idle_session_timeout = '6s'" : "set session wait_timeout = 2");
        if (m_pg)
            run("set idle_in_transaction_session_timeout = '6s'");
        wait(m_pg ? 8000 : 4000);
        run("select 1 as after_timeout");
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        const bool told = said.contains("server closed this session");
        const bool open = sheet->hasTransaction();
        QStringList row;
        run("select 2 as new_session");
        const bool again = waitForRows(sheet, 10, &row) && row.value(0) == "2";
        step(m_doing + ": the next statement says so, nothing is left open, the one after runs in a new session",
             told && !open && again,
             QString("said: %1; transaction left open: %2; next: %3%4").arg(said.left(160), open ? "yes" : "no", row.join(", "),
                     m_seen.isEmpty() ? QString() : "; window: " + m_seen));
        m_seen.clear();
        if (keep && !kept)
            keep->setChecked(false);
        wait(300);
        sheet->editor()->setModified(false);
    }

    // Run Script's window during a long statement: it shows (title, size),
    // and its Cancel stops the statement running, without the question
    // whether to go on (it was frozen until the statement ended)
    if (alive && sheet)
    {
        m_doing = "Run Script: Cancel during a long statement";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        // the statement after the one stopped leaves a mark in the session: it must not run
        const QString sleep = m_pg ? QString("select pg_sleep(30);\nselect set_config('tora.after_cancel', 'ran', false);\n")
                              : (m_mysql ? QString("select sleep(30);\nset @tora_after_cancel = 'ran';\n")
                                 : QString("begin dbms_session.sleep(30); end;\n/\nbegin dbms_application_info.set_client_info('ran'); end;\n/\n"));
        const QString mark = m_pg ? QString("select coalesce(nullif(current_setting('tora.after_cancel', true), ''), 'not run')")
                             : (m_mysql ? QString("select coalesce(@tora_after_cancel, 'not run')")
                                : QString("select nvl(sys_context('userenv', 'client_info'), 'not run') from dual"));
        sheet->editor()->setText(sleep);
        bool shown = false, asked = false;
        QString title;
        int width = 0;
        QTimer look;
        look.setInterval(250);
        QElapsedTimer clock;
        clock.start();
        qint64 canceledAt = -1;
        QObject::connect(&look, &QTimer::timeout, [&] {
            if (qobject_cast<QMessageBox*>(toQuestion::open()))
            {
                asked = true;
                toQuestion::open()->close();
                return;
            }
            for (QProgressDialog *progress : sheet->findChildren<QProgressDialog*>())
                if (progress->isVisible() && canceledAt < 0)
                {
                    shown = true;
                    title = progress->windowTitle();
                    width = progress->width();
                    canceledAt = clock.elapsed();
                    progress->cancel();
                    emit progress->canceled();
                }
        });
        look.start();
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        // refused while the statement of the step before still reads its
        // rows (a database across a slow link): it says so and returns at once
        for (int again = 0; again < 10 && canceledAt < 0 && !asked && clock.elapsed() < 500; ++again)
        {
            wait(2000);
            clock.restart();
            QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        }
        const qint64 ended = clock.elapsed();
        look.stop();
        const qint64 afterCancel = canceledAt < 0 ? -1 : ended - canceledAt;
        // in the worksheet's session, which the script ran in
        QStringList row;
        sheet->editor()->setText(mark);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 10, &row);
        step(m_doing + ": the window shows, Cancel stops the statement without asking, and the rest of the script is not run",
             shown && title == "Run Script" && width >= 480 && !asked && afterCancel >= 0 && afterCancel < 8000 && row.value(0) == "not run",
             QString("shown %1, title \"%2\", width %3, asked %4, ended %5 ms after Cancel (%6 ms in all), the next statement: %7")
                 .arg(shown ? "yes" : "no", title).arg(width).arg(asked ? "yes" : "no").arg(afterCancel).arg(ended).arg(row.join(", ")));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // The Schema Browser's Body tab of a PostgreSQL routine: the definition
    // the server keeps, argument names and language included (it was
    // rebuilt by hand: names lost, types out of order, "language plpgsql")
    if (alive && m_pg && m_connection)
        postgresBodyTest(browser);

    // PostgreSQL: the triggers of a table (Schema Browser, Triggers). The
    // statement read a column that went with 9.0 and failed on every server
    // since. A table with one trigger is made and dropped.
    if (alive && m_pg && m_connection)
    {
        m_doing = "Schema Browser: triggers of a PostgreSQL table";
        // in one session: DDL is committed as it runs
        const auto runAll = [&](toConnectionSubLoan &session, std::initializer_list<const char*> statements)
        {
            for (const char *sql : statements)
            {
                toQuery make(session, QString::fromLatin1(sql), toQueryParams());
                make.eof();
            }
        };
        const auto drop = [&]()
        {
            try
            {
                toConnectionSubLoan other(*m_connection);
                runAll(other, { "drop table if exists tora_trigger_test", "drop function if exists tora_trigger_test_f()" });
            }
            catch (const QString &)
            {
            }
        };
        drop();
        QString shown;
        try
        {
            toConnectionSubLoan other(*m_connection);
            runAll(other, { "create table tora_trigger_test (id int)",
                            "create function tora_trigger_test_f() returns trigger language plpgsql as $$ begin return new; end $$",
                            "create trigger tora_trigger_test_t before insert on tora_trigger_test "
                            "for each row execute function tora_trigger_test_f()" });
            toQuery triggers(other, toSQL::string("toBrowser:TableTrigger", *m_connection),
                             toQueryParams() << QString("public") << QString("tora_trigger_test"));
            shown = triggers.eof() ? QString("(none)") : (QString) triggers.readValue();
            if (!triggers.eof())
                shown += " | " + (QString) triggers.readValue();
        }
        catch (const QString &problem)
        {
            shown = "error: " + problem;
        }
        drop();
        step(m_doing, shown.startsWith("tora_trigger_test_t | CREATE TRIGGER"), shown.simplified().left(200));
    }

    // MySQL, MariaDB, PostgreSQL: the statements behind a table's Triggers
    // and Information panes in the Schema Browser run on this server
    if (alive && (m_pg || m_mysql) && m_connection)
    {
        m_doing = "Schema Browser: a table's Triggers and Information statements";
        const QString schema = m_pg ? QString("public") : otherSession("select database()");
        const QString table = m_pg ? QString("departments") : qEnvironmentVariable("TORA_TEST_EDIT_TABLE", "TORA_EDIT_TEST");
        QStringList said;
        bool ok = true;
        for (const char *name : { "toBrowser:TableTrigger", "toBrowser:TableInformation" })
        {
            try
            {
                toConnectionSubLoan other(*m_connection);
                toQuery query(other, toSQL::string(name, *m_connection), toQueryParams() << schema << table);
                const toQColumnDescriptionList described = query.describe();
                const int columns = described.size();
                int values = 0;
                while (!query.eof())
                {
                    query.readValue();
                    ++values;
                }
                said << QString("%1: %2 columns, %3 values").arg(QLatin1String(name)).arg(columns).arg(values);
                // PostgreSQL: what a person asks of a table under names of its own, not the row of pg_class
                if (m_pg && QByteArray(name).endsWith("Information"))
                {
                    QStringList names;
                    for (const auto &column : described)
                        names << column.Name;
                    if (!names.contains("Owner") || !names.contains("Total size") || names.contains("relfilenode"))
                    {
                        ok = false;
                        said << "its columns: " + names.join(",").left(150);
                    }
                }
                // a table has a row of information
                if (QByteArray(name).endsWith("Information") && values == 0)
                    ok = false;
            }
            catch (const QString &problem)
            {
                ok = false;
                said << QString("%1: %2").arg(QLatin1String(name), problem.simplified().left(120));
            }
        }
        step(m_doing, ok, said.join("; "));
    }

    // a view's SQL tab on PostgreSQL: the statement that makes the view, not its query alone
    if (alive && m_pg && m_connection)
    {
        m_doing = "Schema Browser: a view's SQL";
        QString text;
        try
        {
            toConnectionSubLoan other(*m_connection);
            toQuery query(other, toSQL::string("toBrowser:ViewSQL", *m_connection), toQueryParams() << QString("public") << QString("emp_details"));
            text = query.readValue().displayData();
        }
        catch (const QString &problem)
        {
            text = problem;
        }
        step("Schema Browser: a view's SQL is the statement that makes it (PostgreSQL)",
             text.startsWith("CREATE OR REPLACE VIEW public.emp_details AS\n") && text.contains("SELECT", Qt::CaseInsensitive),
             text.simplified().left(160));
    }

    // MySQL and MariaDB: a view is on the Views page with the statement that makes it, and not among the tables
    if (alive && m_mysql && m_connection)
    {
        m_doing = "Schema Browser: views on MySQL";
        const QString view = "tora_smoke_view";
        QStringList tables, views;
        QString text, pages;
        try
        {
            toConnectionSubLoan other(*m_connection);
            const QString schema = m_connection->database();
            toQuery(other, "drop view if exists " + view, toQueryParams()).eof();
            toQuery(other, "create sql security invoker view " + view + " as select 1 as one", toQueryParams()).eof();
            toQuery listed(other, toSQL::string("toBrowser:ListTables", *m_connection), toQueryParams() << schema);
            while (!listed.eof())
            {
                tables << listed.readValue().displayData();
                for (int c = 1; c < listed.columns(); ++c)
                    listed.readValue();
            }
            toQuery seen(other, toSQL::string("toBrowser:ListView", *m_connection), toQueryParams() << schema);
            while (!seen.eof())
                views << seen.readValue().displayData();
            toQuery query(other, toSQL::string("toBrowser:ViewSQL", *m_connection), toQueryParams() << schema << view);
            query.readValue();   // the view's name; the statement follows it
            text = query.readValue().displayData();
            toQuery(other, "drop view " + view, toQueryParams()).eof();
        }
        catch (const QString &problem)
        {
            text = problem;
        }
        if (m_browser)
            if (QTabWidget *main = m_browser->findChild<QTabWidget*>())
                for (int i = 0; i < main->count(); ++i)
                    if (main->isTabEnabled(i))
                        pages += main->tabText(i).remove('&') + " ";
        step("Schema Browser: a view is on the Views page with the statement that makes it, and not among the tables (MySQL)",
             !tables.contains(view) && !tables.isEmpty() && views.contains(view)
             && text.startsWith("CREATE ") && text.contains("`" + view + "` AS ") && text.contains("SQL SECURITY INVOKER")
             && text.contains("DEFINER=") && pages.contains("Views"),
             QString("tables %1, views [%2], pages [%3], statement: %4").arg(tables.size()).arg(views.join(","), pages.simplified(), text.simplified().left(120)));
    }

    // Help, Report a Bug: the entry is there, and what it fills in is known
    // (the Oracle client's version from the client TOra loaded). The
    // browser is not opened here
    if (alive)
    {
        QAction *report = m_window->findChild<QAction*>("helpReportBug");
        const QString client = toBugReport::oracleClientVersion(toConnectionProviderRegistrySing::Instance().loaded("Oracle").value("LIBPATH").toString());
        const QUrl url = toBugReport::url(QString::fromLatin1(TORAVERSION), toBugReport::operatingSystem(), QString::fromLatin1(qVersion()), client);
        const bool oracle = !m_pg && !m_mysql;
        step("Help: Report a Bug is in the menu and fills in the versions", report && url.isValid() && (!oracle || !client.isEmpty()),
             QString::fromLatin1(url.toEncoded()));
    }

    // Help, Check for Updates: the check reads a list of releases (a file
    // of the test's own in GitHub's form, never the network) and tells of a
    // newer one with its downloads for this system, in the About dialog and
    // in the status bar
    if (alive)
    {
        QTemporaryDir folder;
        const QString list = folder.path() + "/releases.json";
        QFile file(list);
        const QString asset = toReleaseCheck::platform() == QLatin1String("windows") ? QStringLiteral("TOra-99.0.0-windows-x64.msi")
                               : toReleaseCheck::platform() == QLatin1String("macos") ? QStringLiteral("TOra-99.0.0-macos-arm64.zip")
                               : QStringLiteral("tora_99.0.0-1_amd64.deb");
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(QStringLiteral("[{\"tag_name\": \"v99.0.0\", \"draft\": false, \"prerelease\": false, \"name\": \"TOra 99\", "
                                      "\"body\": \"Smoke notes\", \"html_url\": \"https://example.invalid/v99\", "
                                      "\"assets\": [{\"name\": \"%1\", \"browser_download_url\": \"https://example.invalid/%1\"}]}]").arg(asset).toUtf8());
            file.close();
        }
        QString told;
        bool newer = false;
        toUpdater &updater = toUpdaterSingle::Instance();
        const auto finished = connect(&updater, &toUpdater::updatingFinished, this, [&told](const QString &text) { told = text; });
        const auto announced = connect(&updater, &toUpdater::newerVersion, this, [&newer](const QString &version) { newer = version == QLatin1String("v99.0.0"); });
        qputenv("TORA_UPDATE_URL", QUrl::fromLocalFile(list).toEncoded());
        updater.check();
        waitUntil([&told]() { return !told.isEmpty(); }, 10);
        qunsetenv("TORA_UPDATE_URL");
        disconnect(finished);
        disconnect(announced);
        QLabel *label = m_window->findChild<QLabel*>("newerVersion");
        const bool menu = m_window->findChild<QAction*>("helpCheckUpdates") != nullptr;
        step("Help: Check for Updates finds a newer release with its download for this system, and the status bar says so",
             menu && newer && told.contains("v99.0.0") && told.contains(asset) && told.contains("Smoke notes") && label && label->text().contains("TOra 99.0.0 is out"),
             QString("menu %1, newer %2, status bar %3; ").arg(menu).arg(newer).arg(label ? label->text() : QString("none")) + told.left(160).simplified());
        delete label;
        // and for a run that may use the network (TORA_TEST_UPDATE_LIVE): the
        // real list, read from GitHub over an encrypted connection
        if (qEnvironmentVariableIsSet("TORA_TEST_UPDATE_LIVE"))
        {
            QString live;
            const auto ended = connect(&updater, &toUpdater::updatingFinished, this, [&live](const QString &text) { live = text; });
            updater.check();
            waitUntil([&live]() { return !live.isEmpty(); }, 30);
            disconnect(ended);
            delete m_window->findChild<QLabel*>("newerVersion");
            step("Help: Check for Updates reads the list of releases from GitHub",
                 live.contains("4.0.0") && !live.contains("could not reach") && !live.contains("HTTP"), live.left(200).simplified());
        }
    }

    // Keep idle sessions open (Firewall Mode, Preferences, Database): a
    // session pinged within the server's idle timeout stays open. The
    // timeout is made 7 seconds; idle 4, pinged, idle 5 more: 9 in all,
    // which without the ping closed it. Oracle: the ping changes nothing
    if (alive && sheet && m_connection)
    {
        m_doing = "Keep idle sessions open";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitRan(sheet, 30);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        m_seen += message->Message->text().simplified().left(200);
                        message->Message->clear();
                        message->hide();
                    }
        };
        const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::FirewallModeBool);
        // the preference stays off: the round below is asked for directly, so
        // that the connection's own minute timer cannot ping at another moment
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::FirewallModeBool, QVariant(false));
        m_seen.clear();
        if (m_pg)
        {
            run("set idle_session_timeout = '7s'");
            run("set idle_in_transaction_session_timeout = '7s'");
        }
        else if (m_mysql)
            run("set session wait_timeout = 7");
        const bool openBefore = sheet->hasTransaction();
        wait(3000);
        QMetaObject::invokeMethod(m_connection, "keepAliveNow");
        wait(4500);
        const bool openAfter = sheet->hasTransaction();
        QStringList row;
        // (a query without FROM is Oracle 23ai's; 19c wants DUAL)
        run(QString("select 3 as still_open") + (m_oracle ? " from dual" : ""));
        const bool alive3 = waitForRows(sheet, 10, &row) && row.value(0) == "3";
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::FirewallModeBool, before);
        // the session's timeout put back as the server has it
        if (m_pg)
        {
            run("reset idle_session_timeout");
            run("reset idle_in_transaction_session_timeout");
        }
        else if (m_mysql)
            run("set session wait_timeout = @@global.wait_timeout");
        step(m_doing + ": a pinged session outlives the server's idle timeout, and the ping opens no transaction",
             alive3 && openBefore == openAfter,
             QString("next statement: %1 (%2); transaction before %3, after %4%5")
                 .arg(row.join(", "), said.left(120), openBefore ? "open" : "none", openAfter ? "open" : "none",
                      m_seen.isEmpty() ? QString() : "; window: " + m_seen));
        m_seen.clear();
        sheet->editor()->setModified(false);
    }

    // A statement with a password in it that fails: the password is in
    // nothing TOra shows about it (the error of Oracle quotes the whole
    // statement), only in the editor where it was typed
    if (alive && sheet)
    {
        m_doing = "A password in a failed statement";
        const QString secret = "Tora5ecret7Word";
        const QString statement = m_mysql ? "ALTER USER 'tora_smoke_no_such_user'@'nowhere' IDENTIFIED BY '" + secret + "'"
                                  : m_pg ? "ALTER ROLE tora_smoke_no_such_user PASSWORD '" + secret + "'"
                                  : "ALTER USER tora_smoke_no_such_user IDENTIFIED BY \"" + secret + "\"";
        // as a tool runs it, and the error as a tool reports it
        const QString error = otherSession(statement);
        Utils::toStatusMessage(error);
        // as the user runs it
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(statement);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitRan(sheet, 30);
        QStringList where;
        auto look = [&](const QString &text, const QString &place) {
            if (text.contains(secret) && !where.contains(place))
                where << place;
        };
        look(error, "the error of a query");
        look(m_window->statusBar()->currentMessage(), "the status line");
        for (QWidget *widget : QApplication::allWidgets())
        {
            if (qobject_cast<QsciScintilla*>(widget))
                continue;   // the editor has what was typed
            const QString place = QString::fromLatin1(widget->metaObject()->className());
            if (const QLabel *label = qobject_cast<const QLabel*>(widget))
                look(label->text(), place);
            if (const QPlainTextEdit *edit = qobject_cast<const QPlainTextEdit*>(widget))
                look(edit->toPlainText(), place);
            if (const QTextEdit *edit = qobject_cast<const QTextEdit*>(widget))
                look(edit->toPlainText(), place);
            if (const QTreeWidget *tree = qobject_cast<const QTreeWidget*>(widget))
                for (int row = 0; row < qMin(tree->topLevelItemCount(), 500); ++row)
                    for (int column = 0; column < tree->columnCount(); ++column)
                        look(tree->topLevelItem(row)->text(column), place);
            else if (const QAbstractItemView *view = qobject_cast<const QAbstractItemView*>(widget))
                if (const QAbstractItemModel *model = view->model())
                    for (int row = 0; row < qMin(model->rowCount(), 500); ++row)
                        for (int column = 0; column < model->columnCount(); ++column)
                            look(model->index(row, column).data().toString(), place);
            for (const QAction *action : widget->actions())
                look(action->text() + action->toolTip() + action->statusTip(), place + ", an action");
        }
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        // the log (what the Logging docklet shows): a statement on one line, and over two
        toLog::instance().append("execute: alter user tora_smoke identified by " + secret);
        toLog::instance().append("ALTER USER tora_smoke IDENTIFIED BY");
        toLog::instance().append("  \"" + secret + "\" ACCOUNT UNLOCK");
        for (const QString &line : toLog::instance().lines())
            look(line, "the log");
        step("A failed statement with a password: the password shows nowhere but in the editor",
             error.startsWith("error: ") && where.isEmpty(),
             !error.startsWith("error: ") ? QString("the statement did not fail: ") + error.left(100) : where.isEmpty() ? QString() : "it shows in: " + where.join(", "));
        sheet->editor()->setModified(false);
    }

    // A statement that fails in the SQL Editor: its error shows in the
    // editor's Messages tab and the status bar, as a console would, not in
    // a window of warnings (it came twice)
    if (alive && sheet)
    {
        m_doing = "SQL Editor: a statement that fails";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText("select * from tora_smoke_no_such_table");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(500);
        // the longest time the window does not answer while the statement fails
        QElapsedTimer beat;
        qint64 stall = 0;
        QTimer heart;
        connect(&heart, &QTimer::timeout, this, [&]() { stall = qMax(stall, beat.restart()); });
        beat.start();
        heart.start(10);
        trigger(sheet, "Execute current statement");
        wait(3000);
        heart.stop();
        step("SQL Editor: a statement that fails does not freeze the window", stall < 500,
             QString("the longest freeze was %1 ms").arg(stall));
        bool window = false;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    window = true;
                    m_seen = message->Message->text().simplified().left(300);
                    message->Message->clear();
                    message->hide();
                }
        QString front;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            if (tabs->isVisible())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages" && tabs->currentIndex() == i)
                        front = "Messages";
        step("SQL Editor: a failed statement shows in its Messages tab, not in a window", !window && front == "Messages",
             window ? QString("a window of warnings opened: ") + m_seen : front.isEmpty() ? QString("the Messages tab is not in front") : QString());
        sheet->editor()->setModified(false);
    }

    // A DELETE run alone says what it did in the Messages tab, in front,
    // as Toad does ("0 rows deleted."): it said nothing on screen but a
    // passing line in the status bar, the pane under the editor closed
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "SQL Editor: a DELETE says what it did";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("delete from %1 where 1 = 0").arg(editTable));
        sheet->editor()->setCursorPosition(0, 3);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitRan(sheet, 30);
        QString said;
        bool front = false;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                {
                    front = tabs->isVisible() && tabs->currentIndex() == i;
                    if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                        for (int j = 0; j < list->topLevelItemCount(); ++j)
                            if (list->topLevelItem(j)->text(0).startsWith("delete from"))
                                said = list->topLevelItem(j)->text(1);
                }
        step("SQL Editor: a DELETE says \"0 rows deleted.\" in the Messages tab, in front", front && said == "0 rows deleted.",
             !front ? QString("the Messages tab is not in front") : QString("it says: ") + said);
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
    }

}


void toSmokeTest::postgresBodyTest(toBrowser *browser)
{
    m_doing = "Schema Browser: Body of a PostgreSQL function";
    toBrowserCodeWidget *code = browser ? browser->findChild<toBrowserCodeWidget*>() : nullptr;
    QWidget *page = code ? code->findChild<QWidget*>("bodyView") : nullptr;
    toSqlText *body = page ? page->findChild<toSqlText*>() : nullptr;
    try
    {
        if (!body)
            throw QString("no Body editor in the browser");
        // Hold the temporary schema open while the browser reads the
        // committed catalog rows. Closing this session removes all three.
        toConnectionSubLoan fixture(*m_connection);
        fixture->setAltered();
        fixture.execute(QStringLiteral("create function pg_temp.tora_body_single(dept integer) returns text language sql "
                                       "as $function$\n  select $label$Example$label$;  \n\n$function$"));
        fixture.execute(QStringLiteral("create function pg_temp.tora_body_pair(dept integer) returns integer language sql "
                                       "as $$\n  select 1;\n$$"));
        fixture.execute(QStringLiteral("create function pg_temp.tora_body_pair(dept text) returns text language sql "
                                       "as $$\n  select 'example';\n$$"));
        if (fixture->hasTransaction())
            fixture->commit();
        toQuery schemaQuery(fixture, "select nspname from pg_namespace where oid = pg_my_temp_schema()", toQueryParams());
        const QString schema = schemaQuery.eof() ? QString() : (QString) schemaQuery.readValue();
        if (schema.isEmpty())
            throw QString("no temporary schema for the Body test");

        code->setCurrentWidget(page); // the only tab on PostgreSQL
        const auto checkBody = [&](const QString &name, int count)
        {
            // Compare with the individual definitions, preserving even
            // the whitespace inside the dollar quotes and between overloads.
            QStringList definitions;
            {
                toConnectionSubLoan other(*m_connection);
                toQuery raw(other, "select pg_get_functiondef(p.oid) from pg_proc p join pg_namespace n on n.oid = p.pronamespace"
                                   " where n.nspname = :f1 and p.proname = :f2 order by p.oid",
                            toQueryParams() << schema << name);
                while (!raw.eof())
                {
                    QString def = (QString) raw.readValue();
                    while (def.endsWith('\r') || def.endsWith('\n'))
                        def.chop(1);
                    definitions << def + ';';
                }
            }
            const QString expected = definitions.join("\n\n");
            code->changeParams(schema, name, "FUNCTION");
            waitUntil([&] { return body->text().contains(name); }, 15);
            const QString shown = body->text();
            const int tag = shown.toUtf8().lastIndexOf("$function$;");
            const bool marked = tag >= 0 && body->SendScintilla(QsciScintilla::SCI_INDICATORVALUEAT, 11, tag);
            body->editSelectAll();
            body->editCopy();
            const QString copied = qApp->clipboard()->text();
            step(m_doing + ": display and copy " + name,
                 definitions.size() == count && shown == expected && copied == expected && marked
                 && shown.contains("dept integer") && shown.contains("LANGUAGE sql"),
                 QString("%1 definitions, display %2, copy %3, closing tag %4, last characters: %5")
                     .arg(definitions.size()).arg(shown == expected).arg(copied == expected).arg(marked).arg(shown.right(60)));
        };
        checkBody("tora_body_single", 1);
        checkBody("tora_body_pair", 2);
    }
    catch (const QString &problem)
    {
        step(m_doing, false, problem);
    }
}
