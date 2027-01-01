// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "main/tosmoketestparts.h"

void toSmokeTest::runPart3()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    if (alive && !m_oracle)
    {
        // 10,000 rows, of which one cannot be worked out: the server sends
        // rows first and the error after them. (Qt's MySQL driver reads a
        // result whole when the statement is run, with a bound value or
        // without: there the error is the statement's and no row is given.)
        const QString digits = "(select 0 n union all select 1 union all select 2 union all select 3 union all select 4 union all"
                               " select 5 union all select 6 union all select 7 union all select 8 union all select 9)";
        const QString sql = "select case when a.n + 10 * b.n + 100 * c.n + 1000 * d.n = 7777"
                            " then (select x.n from " + digits + " x where x.n < 2 + a.n * 0)"
                            " else a.n end from " + digits + " a, " + digits + " b, " + digits + " c, " + digits + " d";
        int rows = 0;
        QString said;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, sql, toQueryParams());
            while (!query.eof())
            {
                query.readValue();
                ++rows;
            }
        }
        catch (const QString &problem)
        {
            said = problem;
        }
        step("A query whose rows stop with an error of the server says the error, and does not read as ended",
             !said.isEmpty() && rows < 10000 && (rows > 0 || !m_pg), QString("%1 rows read; said: %2").arg(rows).arg(said.simplified().left(160)));
    }
    if (alive && browser && !editTable.isEmpty())
        exportSqlTest(browser);
    if (alive)
        extractRowsTest();
    // TORA_SMOKE_ONLY=exportsql: the steps up to here, which end with Export as SQL's
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("exportsql"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    if (alive && !editTable.isEmpty())
        importTest();
    // The Schema Browser's Import Data button opens the window with the table chosen there
    if (alive && browser && !editTable.isEmpty())
    {
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        if (openData(browser, editTable, data, grid))
        {
            QAction *import = browser->findChild<QAction*>("browserImportData");
            const int before = toWorkSpaceSingle::Instance().toolWindowList().size();
            if (import)
                import->trigger();
            wait(500);
            toImportData *window = qobject_cast<toImportData*>(toWorkSpaceSingle::Instance().currentTool());
            if (window)
                waitUntil([&]() { return window->idle(); }, 30);
            QTableWidget *map = window ? window->findChild<QTableWidget*>("importMapping") : nullptr;
            QLineEdit *named = window ? window->findChild<QLineEdit*>("importTable") : nullptr;
            step("Schema Browser: Import Data opens Import Table Data with the table chosen and its columns",
                 import && window && toWorkSpaceSingle::Instance().toolWindowList().size() == before + 1 && named
                 && named->text().contains(editTable, Qt::CaseInsensitive) && map && map->rowCount() >= 2,
                 QString("action %1, window %2, table [%3], %4 columns").arg(import != nullptr).arg(window != nullptr)
                 .arg(named ? named->text() : QString()).arg(map ? map->rowCount() : -1));
            if (window)
                toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(300);
        }
    }

    // The local index of the user's schema, built from the data dictionary
    // (MySQL: information_schema, PostgreSQL: pg_catalog), and completion in
    // the SQL Editor
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "local index";
        toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
        bool over = false, built = false;
        QString said;
        const QMetaObject::Connection watch = connect(&indexer, &toMetadataIndexer::finished, this, [&](const QString &result, bool ok)
        {
            over = true;
            built = ok;
            said = result;
        });
        indexer.build();
        for (int waited = 0; !over && waited < 120000; waited += 250)
            wait(250);
        disconnect(watch);
        QStringList columns, primary;
        if (indexer.index())
        {
            for (const toMetadataIndex::Column &column : indexer.index()->columns(indexer.ownSchema(), editTable))
                columns << column.name;
            for (const toMetadataIndex::Constraint &constraint : indexer.index()->constraints(indexer.ownSchema(), editTable))
                if (constraint.type == 'P')
                    primary << constraint.columns;
        }
        if (!m_connection->providerIs("Oracle"))
        {
            // the schema indexed is not the login here: the file is this login's alone
            const QString base = QFileInfo(indexer.file()).completeBaseName();
            const QString identity = indexer.index() ? indexer.index()->note("identity") : QString();
            // the login as a file's name holds it: other characters folded, cut
            static const QRegularExpression folded("[^A-Za-z0-9.-]");
            const QString inName = QString(m_connection->user()).replace(folded, "_").left(40);
            QStringList others;
            for (const QFileInfo &info : QFileInfo(indexer.file()).dir().entryInfoList(QStringList("*.sqlite"), QDir::Files))
                if (info.completeBaseName() != base && base.startsWith(info.completeBaseName() + "-"))
                    others << info.fileName();
            step("Local index: its file is the login's own, and says so inside; none is left that every login of the database shared",
                 built && base.contains("-" + inName + "-") && identity.split(QChar(0x1f)).value(4) == m_connection->user() && others.isEmpty(),
                 QString("file %1; identity inside names the login: %2; shared files: %3").arg(base, identity.split(QChar(0x1f)).value(4), others.join(", ")));
        }
        step("Local index: built for the schema " + indexer.ownSchema() + ", with the columns and key of " + editTable,
             built && columns.join(',').toUpper().startsWith("ID,NAME") && primary.join(',').toUpper() == "ID",
             QString("%1; columns %2; primary key %3").arg(over ? said : QString("not finished in 2 minutes"), columns.join(','), primary.join(',')));

        // Ctrl+Space after "t." offers the columns of the table
        m_doing = "completion";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        toWorksheetText *text = sheet->findChild<toWorksheetText*>();
        QStringList offered;
        if (text)
        {
            const QString table = m_mysql ? "`" + editTable + "`" : editTable;
            text->setText("select t. from " + table + " t");
            text->setCursorPosition(0, 9);
            text->setFocus();
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier);
            QApplication::sendEvent(text, &press);
            for (int waited = 0; waited < 5000 && offered.isEmpty(); waited += 250)
            {
                wait(250);
                if (toComplPopup *popup = text->findChild<toComplPopup*>())
                    if (popup->isVisible())
                        for (int i = 0; i < popup->list()->count(); ++i)
                            offered << popup->list()->item(i)->text();
            }
            if (toComplPopup *popup = text->findChild<toComplPopup*>())
                popup->hide();
            text->setText(QString());
            text->setModified(false);
        }
        step("SQL Editor: Ctrl+Space after \"t.\" offers the columns of " + editTable,
             offered.join(',').toUpper().startsWith("ID,NAME"), text ? "offered: " + offered.join(", ") : QString("no editor"));
    }

    // Run Script after a query that showed its first rows and holds the rest:
    // it was refused ("A query of this worksheet is still running"), for as
    // long as the grid had rows left to read, which for a large table is for good
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "Run Script: after a query with rows left to read";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        sheet->editor()->setText(m_oracle ? QString("select level n from dual connect by level <= 20000")
                                 : m_pg ? QString("select n from generate_series(1, 20000) n")
                                 : QString("select a.table_name from information_schema.columns a, information_schema.columns b limit 20000"));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
        wait(700);
        bool held = false;
        int shown = 0;
        for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            if (view->isVisible() && view->model() && view->model()->rowCount() > 0)
            {
                held = held || view->running();
                shown = qMax(shown, view->model()->rowCount());
            }
        sheet->editor()->setText(QString("update %1 set name = name where id = 1;\n").arg(editTable));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return sheet->hasTransaction(); }, 20);
        const bool ran = sheet->hasTransaction();
        if (ran)
            rollBack(sheet);
        step("Run Script: it runs after a query that has rows left to read", came && ran,
             !came ? QString("the query gave no rows")
             : QString("%1 rows shown, the grid %2; the script %3").arg(shown)
               .arg(held ? "held more" : "had read them all (nothing to prove here)", ran ? "ran" : "did not run"));
        sheet->editor()->setModified(false);
        wait(500);
    }

    // Run Script keeps what its statements changed, for the user to commit:
    // it ran them on sessions of the pool, which roll back when given back
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "Run Script: a change stays to be committed";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        sheet->editor()->setText(QString("update %1 set name = name where id = 1;\nselect count(*) from %1;\n").arg(editTable));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return sheet->hasTransaction(); }, 30);
        wait(1000);   // its second statement
        const bool kept = sheet->hasTransaction();
        step("Run Script: what it changed waits to be committed, in the worksheet's session", kept,
             kept ? QString() : QString("no transaction after the script: its UPDATE was rolled back or ran elsewhere"));
        sheet->editor()->setModified(false);

        // The main window's Rollback with another, empty SQL Editor in front:
        // it took TOra down (that worksheet had no session), and the work
        // stayed where it was. It goes to the worksheet that holds the work,
        // and asks before.
        toToolWidget *other = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                other = tool->createWindow();
        waitQuiet(15);
        QAction *rollback = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, toWorkSpaceSingle::Instance().currentTool()))
            if (found.described.text == "Rollback Connection")
                rollback = found.action;
        // lit with the other worksheet in front: it was greyed there
        const bool lit = rollback && rollback->isEnabled();
        QString asked;
        if (rollback)
            asked = answered(rollback, "Yes");
        wait(1000);
        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
        const bool rolledBack = !sheet->hasTransaction();
        if (!rolledBack)
            rollBack(sheet);
        if (other)
            toWorkSpaceSingle::Instance().closeToolWidget(other);
        step("Rollback of the main window with another worksheet in front: no crash, the work rolled back",
             other && rollback && lit && rolledBack && !asked.isEmpty(),
             !other ? QString("no second SQL Editor") : !rollback ? QString("no Rollback in the toolbar")
             : !lit ? QString("Rollback was greyed with the other worksheet in front") : rolledBack ? asked : QString("the work stayed; asked: %1").arg(asked));
        wait(500);
    }

    // Run Script cuts a script by the rules of the database's own client:
    // SET is SQL there, not a command of SQL*Plus to be skipped, and a body
    // with semicolons in it is one statement (PostgreSQL: dollar quotes;
    // MySQL: DELIMITER)
    if (alive && sheet && (m_mysql || m_pg))
    {
        m_doing = "Run Script: the client's rules";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        const QString script = m_pg
                               ? QString("set application_name = 'tora_smoke_script';\n"
                                         "create temporary table tora_script_test (a int);\n"
                                         "do $$\nbegin\n  insert into tora_script_test values (1);\n  insert into tora_script_test values (2);\nend\n$$;\n"
                                         "commit;\n"
                                         "select count(*), current_setting('application_name') from tora_script_test;\n")
                               : QString("set @tora_smoke = 'script';\n"
                                         "create temporary table tora_script_test (a int);\n"
                                         "DELIMITER //\ninsert into tora_script_test values (length('a;b'))//\nDELIMITER ;\n"
                                         "insert into tora_script_test values (0); # a comment; with a semicolon\n"
                                         "commit;\n"
                                         "select count(*), @tora_smoke from tora_script_test;\n");
        const QStringList wanted { "2", m_pg ? "tora_smoke_script" : "script" };
        // the query alone after it: Run Script shows no rows, only what each statement did
        const QString read = script.trimmed().section('\n', -1);
        sheet->editor()->setText(script.left(script.size() - read.size() - 1));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        // a statement that fails asks whether to stop
        QString failed;
        for (int i = 0; i < 20 && failed.isEmpty(); ++i)
        {
            wait(250);
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
            {
                failed = box->text().simplified().left(300);
                box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
            }
        }
        QStringList row;
        if (failed.isEmpty())
        {
            sheet->editor()->setText(read);
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 10000 && row != wanted && !toQuestion::open())
            {
                wait(250);
                const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                if (grid.problem.isEmpty() && !grid.rows.isEmpty())
                    row = grid.rows.first();
            }
        }
        step(m_pg ? "Run Script: SET, a DO block with semicolons in dollar quotes and COMMIT, each run whole"
                  : "Run Script: SET, DELIMITER around a statement with a semicolon and a # comment, each run whole",
             failed.isEmpty() && row == wanted, !failed.isEmpty() ? "the script stopped: " + failed : "the query read: " + row.join(", "));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // Run Script ends on a query: its rows are in the grid, as Execute
    // would show them, and the query ran once
    if (alive && sheet)
    {
        m_doing = "Run Script: the rows of its last query";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        const QString marker = QString("tora_f5_%1").arg(QDateTime::currentSecsSinceEpoch());
        const QString dual = m_oracle ? " from dual" : "";
        const QString last = QString("select '%1' as marker, 7 as seven%2").arg(marker, dual);
        sheet->editor()->setText(QString("select 'tora_out_one' as name, 12 as n%1\nunion all select 'tora_out_longer', 3%1;\n%2;\n").arg(dual, last));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        QPlainTextEdit *output = sheet->findChild<QPlainTextEdit*>("scriptOutput");
        QTabWidget *tabs = nullptr;
        for (QWidget *up = output ? output->parentWidget() : nullptr; up && !tabs; up = up->parentWidget())
            tabs = qobject_cast<QTabWidget*>(up);
        QString written;
        waitUntil([&] { written = output ? output->toPlainText() : QString(); return written.contains(marker) || toQuestion::open(); }, 15);
        const bool inFront = tabs && tabs->currentWidget() == output;
        QStringList row;
        const bool shown = waitUntil([&]
        {
            if (toQuestion::open())
                return true;
            frontTab(sheet, "Result");
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            if (grid.problem.isEmpty() && !grid.rows.isEmpty())
                row = grid.rows.first();
            return row.value(0) == marker;
        }, 15);
        QString asked;
        if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
        {
            asked = box->text().simplified().left(200);
            box->reject();
        }
        // on Oracle the shared pool says how often it ran
        const QString times = m_oracle ? otherSession(QString("select sum(executions) from v$sql where sql_text like 'select ''%1''%'").arg(marker)) : QString("1");
        step("Run Script: a query that ends the script shows its rows in the grid, and runs once",
             shown && asked.isEmpty() && row.value(0) == marker && row.value(1) == "7" && (times == "1" || times.startsWith("error")),
             QString("row %1, executions %2%3").arg(row.join(", "), times, asked.isEmpty() ? QString() : ", asked: " + asked));
        // Script Output: what each statement gave, as text, in front after the run
        const QStringList lines = written.split('\n');
        // the first query's table: heading, dashes, two rows with the number to the right
        const int head = lines.indexOf(QRegularExpression("^name\\s+n$", QRegularExpression::CaseInsensitiveOption));
        step("Run Script: Script Output holds what each statement gave, queries as a table of text, and is the tab in front",
             head >= 0 && lines.value(head + 1) == "--------------- --" && lines.value(head + 2) == "tora_out_one    12"
             && lines.value(head + 3) == "tora_out_longer  3" && written.contains("2 rows selected.") && written.contains("1 row selected.")
             && written.indexOf("tora_out_one") < written.indexOf(marker) && inFront,
             QString("in front: %1; text: %2").arg(inFront ? "yes" : "no", written.left(400).replace('\n', " | ")));
        waitIdle(sheet, 10);

        // a statement that fails is written there with its line
        // (the step's name is the one the watcher leaves the script's question to)
        m_doing = "Run Script: the progress window during the error question";
        sheet->editor()->setText(QString("select 5 as five%1;\nupdate tora_no_such_table set a = 1;\n").arg(dual));
        // the script runs inside the call below and asks from there: the
        // question is answered from a timer (stop the script)
        QString question;
        QTimer answer;
        connect(&answer, &QTimer::timeout, this, [&question]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top))
                    if (box->isVisible() && isScriptQuestion(box) && question.isEmpty())
                    {
                        question = box->text().simplified().left(100);
                        box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
                    }
        });
        answer.start(200);
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        answer.stop();
        wait(500);
        written = output ? output->toPlainText() : QString();
        step("Run Script: a statement that fails is in Script Output with its line and the error, after what ran before it",
             !question.isEmpty() && !written.contains(marker) && written.contains("1 row selected.") && written.contains("Error at line 2:")
             && written.indexOf("1 row selected.") < written.indexOf("Error at line 2:") && written.contains("tora_no_such_table", Qt::CaseInsensitive),
             QString("asked: %1; text: %2").arg(question, written.left(400).replace('\n', " | ")));
        // a script whose LAST statement is a query that fails: its error comes
        // after the run, and used to put Messages in front of Script Output
        sheet->editor()->setText(QString("select 'tora_tail_ok' as name%1;\nselect * from tora_no_such_table;\n").arg(m_oracle ? " from dual" : ""));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return output && output->toPlainText().contains("Error at line 2:"); }, 15);
        wait(500);
        if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
            box->reject();
        written = output ? output->toPlainText() : QString();
        step("Run Script: a query that ends the script and fails leaves Script Output in front, its error there",
             written.contains("tora_tail_ok") && written.contains("Error at line 2:") && tabs && tabs->currentWidget() == output,
             QString("in front: %1; text: %2").arg(tabs && tabs->currentWidget() ? tabs->tabText(tabs->currentIndex()) : QString("?"),
                                                 written.left(300).replace('\n', " | ")));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(300);
    }

    // The Assistant stays usable while Run Script runs and while its question
    // is open: a key typed in the Assistant's panel arrives, one typed in the
    // editor does not, and the main window does not close. (Both windows
    // were modal: the user could not tell the assistant what TOra asked.)
    if (alive && sheet && m_window)
    {
        m_doing = "Run Script: the Assistant stays usable";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        QWidget *dock = nullptr;
        for (QWidget *each : m_window->findChildren<QWidget*>())
            if (each->property(toQuestion::StaysUsable).toBool())
                dock = dock ? dock : each;
        QLineEdit *typed = dock ? new QLineEdit(dock) : nullptr;
        const QString sleep = m_pg ? QString("select pg_sleep(4);\n")
                              : (m_mysql ? QString("select sleep(4);\n")
                                 : QString("begin dbms_session.sleep(4); end;\n/\n"));
        sheet->editor()->setText(sleep + "update tora_no_such_table set a = 1;\n" + QString("select 1%1;\n").arg(m_oracle ? " from dual" : ""));
        const QString before = sheet->editor()->text();
        // what a key does, sent as the application delivers one
        const auto key = [](QWidget *to, int code, const QString &text)
        {
            QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, text), release(QEvent::KeyRelease, code, Qt::NoModifier, text);
            QApplication::sendEvent(to, &press);
            QApplication::sendEvent(to, &release);
        };
        QStringList problems, seen;
        bool running = false, asked = false;
        QTimer during;
        connect(&during, &QTimer::timeout, this, [&]()
        {
            QMessageBox *question = nullptr;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top))
                    if (box->isVisible() && isScriptQuestion(box))
                        question = box;
            if ((question && asked) || (!question && running) || !typed)
                return;
            const QString what = question ? "question" : "script";
            (question ? asked : running) = true;
            const int had = typed->text().size();
            key(typed, Qt::Key_A, "a");
            if (typed->text().size() != had + 1)
                problems << what + ": a key in the Assistant's panel did not arrive";
            key(sheet->editor(), Qt::Key_Z, "z");
            if (sheet->editor()->text() != before)
                problems << what + ": a key reached the editor";
            QCloseEvent close;
            QApplication::sendEvent(m_window, &close);
            if (!m_window->isVisible())
                problems << what + ": the main window closed";
            if (question && toQuestion::open() != question)
                problems << "the question is not the one to answer";
            if (question && question->isModal())
                problems << "the question is a modal window";
            seen << what;
            if (question)
                question->button(QMessageBox::Yes)->click();    // stop the script
        });
        during.start(700);
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        during.stop();
        wait(300);
        // and afterwards everything takes input again
        const QString afterText = sheet->editor()->text();
        key(sheet->editor(), Qt::Key_End, QString());
        const bool free = !toQuestion::waiting();
        step("Run Script: while it runs and while it asks, the Assistant's panel takes input and nothing else does",
             typed && running && asked && problems.isEmpty() && free && afterText == before,
             QString("seen: %1; %2%3").arg(seen.join(", "), problems.join("; "), free ? "" : "; input still held after the run"));
        delete typed;
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(300);
    }

    // Run Script's progress window keeps out of the way of the question
    // after a failed statement: when it was up before the failure, and when
    // the failure came before Qt would show it (it did so by a timer, during
    // the question). Checked for longer than Qt's 4 seconds
    if (alive && sheet)
    {
        m_doing = "Run Script: the progress window during the error question";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        const QString sleep = m_pg ? QString("select pg_sleep(5);\n")
                              : (m_mysql ? QString("select sleep(5);\n")
                                 : QString("begin dbms_session.sleep(5); end;\n/\n"));
        // (not a query: one that ends a script is run as Execute runs it, and asks nothing)
        const QString bad = QString("update tora_no_such_table set a = 1;\n");
        QStringList problems;
        for (const QString &script : { bad, sleep + bad })
        {
            sheet->editor()->setText(script);
            // Run Script runs inside this call, the question too: looked at from
            // a timer, which goes on in the question's loop, and answered after
            // more than Qt's 4 seconds
            bool asked = false, shown = false;
            int ticks = 0;
            QTimer look;
            look.setInterval(250);
            QObject::connect(&look, &QTimer::timeout, [&] {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box || !isScriptQuestion(box))
                    return;
                asked = true;
                for (QProgressDialog *progress : sheet->findChildren<QProgressDialog*>())
                    shown = shown || progress->isVisible();
                if (++ticks >= 24)
                    box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
            });
            look.start();
            QMetaObject::invokeMethod(sheet, "slotExecuteAll");
            for (int i = 0; i < 80 && !asked; ++i)
                wait(250);
            look.stop();
            if (!asked)
                problems << "no question after: " + script.simplified();
            else if (shown)
                problems << "shown during the question after: " + script.simplified();
            wait(500);
        }
        step(m_doing, problems.isEmpty(), problems.isEmpty() ? QString("hidden in both cases") : problems.join("; "));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // A connection the user named is shown by that name; what is kept under
    // its address stays there
    if (alive && sheet && m_connection)
    {
        m_doing = "connection name";
        const QString address = m_connection->description(false), type = QString::number(toAssistantPermissions::of(*m_connection).type);
        const QString unnamed = m_connection->label();
        m_connection->setName("  TORA smoke   name ");
        QString listed;
        toConnectionRegistry &registry = toConnectionRegistrySing::Instance();
        for (int row = 0; row < registry.rowCount(QModelIndex()); ++row)
            if (registry.connections().value(row) == m_connection)
                listed = registry.data(registry.index(row, 0), Qt::DisplayRole).toString();
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject context;
        bool answered = false;
        if (const toAssistantTool *tool = toAssistantTools::find("get_context"))
            tool->run(QJsonObject(), *session, [&](const QJsonObject &given) { context = given; answered = true; });
        for (int waited = 0; !answered && waited < 10000; waited += 100)
            wait(100);
        delete session.data();
        const bool kept = m_connection->description(false) == address
                          && QString::number(toAssistantPermissions::of(*m_connection).type) == type;
        const QString named = m_connection->label();
        m_connection->setName(QString());
        step("A connection the user named is shown by that name, and its address is still what things are kept under",
             unnamed == address && named == "TORA smoke name" && listed == named && kept
             && context.value("connection_name").toString() == named && context.value("connection").toString().startsWith(address)
             && m_connection->label() == address,
             QString("unnamed \"%1\"; named \"%2\"; listed \"%3\"; address kept %4; get_context name \"%5\", connection \"%6\"")
             .arg(unnamed, named, listed).arg(kept).arg(context.value("connection_name").toString(), context.value("connection").toString()));
    }

    // What the assistant's run_script ran in the user's session is listed in Messages
    if (alive && sheet && m_connection)
    {
        m_doing = "assistant: run_script is listed";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        const QString marked = m_oracle ? QString("select 4711 from dual") : QString("select 4711");
        if (const toAssistantTool *tool = toAssistantTools::find("run_script"))
            tool->run(QJsonObject { { "script", marked + ";\n" }, { "reason", "smoke test" } }, *session,
                      [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && waited < 20000; waited += 100)
            wait(100);
        delete session.data();
        QString listed;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                    if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                        for (int j = 0; j < list->topLevelItemCount(); ++j)
                            if (list->topLevelItem(j)->text(0).contains("4711"))
                                listed = list->topLevelItem(j)->text(1).simplified().left(90);
        step("Assistant, run_script: what it ran in the worksheet's session is listed in Messages as the assistant's",
             answered && listed.contains("run by the assistant"),
             QString("answered %1; listed \"%2\"; answer %3").arg(answered).arg(listed)
             .arg(QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(120)));
    }

    // On a connection marked Production the assistant's statement is shown
    // to the user first, who decides (the testing assistant saw an INSERT
    // run without it)
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "assistant: the Production gate";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        toAssistantPermissions production;
        production.type = toAssistantContext::Production;
        // what the user has said of their connections, put back as it was afterwards, exactly
        QHash<QString, QVariant> said;
        {
            QSettings settings;
            settings.beginGroup("Assistant");
            for (const QString &key : settings.allKeys())
                if (key.endsWith("/type") || key.endsWith("/database"))
                    said.insert(key, settings.value(key));
        }
        production.store(*m_connection);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        m_seen.clear();
        toAssistantContext::Outcome got;
        bool answered = false;
        session->runWithConsent(QString("lock table %1 in row exclusive mode").arg(editTable), toAssistantTools::Change, "smoke test",
                                [&](const toAssistantContext::Outcome &outcome) { got = outcome; answered = true; });
        for (int waited = 0; !answered && waited < 10000; waited += 100)
            wait(100);
        const QString shown = m_seen;
        // the type is the login's to this server: not kept under the user and
        // the database name alone, which another server's login may share
        QString sharedName = m_connection->user().toUpper() + "@" + m_connection->database();
        sharedName.replace('/', '_').replace('\\', '_');
        bool sharedWritten = false, ownWritten = false;
        int readBack = -1;
        {
            QSettings settings;
            settings.beginGroup("Assistant");
            sharedWritten = settings.contains(sharedName + "/type") && !said.contains(sharedName + "/type");
            for (const QString &key : settings.allKeys())
                if (key.endsWith("/type") && key.contains(m_connection->provider() + ":")
                        && settings.value(key).toInt() == int(toAssistantContext::Production))
                    ownWritten = true;
            // an entry of the earlier form is still read where the login has none of its own
            // (those that were there come back at the end)
            for (const QString &key : settings.allKeys())
                if (key.endsWith("/type") || key.endsWith("/database"))
                    settings.remove(key);
            settings.setValue(sharedName + "/type", int(toAssistantContext::Test));
            settings.endGroup();
            settings.sync();
            readBack = toAssistantPermissions::of(*m_connection).type;
        }
        step("Assistant: a connection's type is kept for the login to this server, and an entry of the earlier form is read, not written",
             !sharedWritten && ownWritten && readBack >= int(toAssistantContext::Test),
             QString("shared entry written: %1; own entry written: %2; read back from the earlier form: %3")
             .arg(sharedWritten ? "yes" : "no", ownWritten ? "yes" : "no").arg(readBack));
        // On a Test connection code made by a statement is the user's to allow,
        // as a compile is there
        {
            toAssistantPermissions test;
            test.type = toAssistantContext::Test;
            test.store(*m_connection);
            m_seen.clear();
            toAssistantContext::Outcome code;
            bool codeAnswered = false;
            session->runWithConsent("create or replace view TORA_SMOKE_GATE_V as select 1 as x", toAssistantTools::Change, "smoke test",
                                    [&](const toAssistantContext::Outcome &outcome) { code = outcome; codeAnswered = true; });
            for (int waited = 0; !codeAnswered && waited < 10000; waited += 100)
                wait(100);
            step("Assistant on a Test connection: code made by a statement is asked of the user first, and a no is a no",
                 // macOS message boxes have no title: the text names it there
                 (m_seen.contains("create code") || m_seen.contains("wants to create")) && code.askedUser && code.declined && !code.ran,
                 QString("dialog \"%1\"; asked %2, declined %3, ran %4%5").arg(m_seen).arg(code.askedUser).arg(code.declined).arg(code.ran)
                 .arg(codeAnswered ? QString() : QString("; no answer came")));
        }
        {
            QSettings settings;
            settings.beginGroup("Assistant");
            for (const QString &key : settings.allKeys())
                if ((key.endsWith("/type") || key.endsWith("/database")) && !said.contains(key))
                    settings.remove(key);
            for (auto each = said.cbegin(); each != said.cend(); ++each)
                settings.setValue(each.key(), each.value());
        }
        delete session.data();
        if (sheet->hasTransaction())
            rollBack(sheet);
        step("Assistant on a Production connection: the statement is shown to the user first, and a no is a no",
             !shown.isEmpty() && got.declined && !got.ran,
             shown.isEmpty() ? QString("no dialog came; the statement %1%2").arg(got.ran ? "ran" : "did not run",
                     !answered ? QString(" and no answer came") : got.message.isEmpty() ? QString() : ": " + got.message)
             : QString("dialog \"%1\"; %2").arg(shown, got.declined ? QString("declined") : QString("not declined")));
    }

    // PostgreSQL: run_script gives a DO block's RAISE NOTICE as its output
    // (as DBMS_OUTPUT on Oracle), and names the psql command it did not send
    if (alive && sheet && m_connection && m_pg)
    {
        m_doing = "assistant: run_script with RAISE NOTICE and a psql command";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        if (const toAssistantTool *tool = toAssistantTools::find("run_script"))
            tool->run(QJsonObject { { "script", "\\echo starting\ndo $$ begin raise notice 'tora notice %', 42; end $$;\n" },
                                    { "reason", "smoke test" } },
                      *session, [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && waited < 20000; waited += 100)
            wait(100);
        delete session.data();
        const QJsonArray statements = result.value("statements").toArray(), notSent = result.value("not_sent").toArray();
        const QString output = statements.isEmpty() ? QString() : statements.last().toObject().value("dbms_output").toString();
        const QString skipped = notSent.isEmpty() ? QString() : notSent.first().toObject().value("database_said").toString();
        step("Assistant: run_script gives RAISE NOTICE as output and names a psql command",
             output.contains("tora notice 42") && skipped == "Ignoring psql command",
             !answered ? QString("no answer")
             : QString("output \"%1\"; not sent: %2").arg(output, skipped.isEmpty() ? QJsonDocument(result).toJson(QJsonDocument::Compact).left(300)
                                                                                     : skipped));
    }

    // write_editor: replace with nothing empties the tab; nothing to append is refused
    if (alive && sheet && m_connection)
    {
        m_doing = "assistant: write_editor with no text";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText("select 1 from dual");
        // (the keyboard is elsewhere: a text the user is typing in is not replaced)
        m_window->setFocus();
        QApplication::processEvents();
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        auto call = [&](const QString &mode) {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *tool = toAssistantTools::find("write_editor"))
                tool->run(QJsonObject { { "sql", "" }, { "mode", mode } }, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 5000; waited += 100)
                wait(100);
            return result;
        };
        const QJsonObject appended = call("append");
        const bool keptByAppend = sheet->editor()->text() == "select 1 from dual";
        const QJsonObject replaced = call("replace");
        const bool emptied = sheet->editor()->text().isEmpty();
        delete session.data();
        step("Assistant: write_editor replace with no text empties the tab; nothing to append is refused",
             appended.contains("error") && keptByAppend && !replaced.contains("error") && emptied,
             QString("append: %1; replace: %2; editor now \"%3\"").arg(QString(QJsonDocument(appended).toJson(QJsonDocument::Compact)).left(120),
                                                                    QString(QJsonDocument(replaced).toJson(QJsonDocument::Compact)).left(120),
                                                                    sheet->editor()->text().left(40)));
        sheet->editor()->setModified(false);
    }

    // Two new SQL Editors of one connection are told apart by their titles
    if (alive && sheet && m_connection)
    {
        QPointer<toWorksheet> second;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                second = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        const QString first = sheet->windowTitle(), other = second ? second->windowTitle() : QString();
        step("SQL Editor: a second new editor of the same connection has a title of its own",
             second && !other.isEmpty() && first != other && other.contains("Untitled"),
             QString("first \"%1\", second \"%2\"").arg(first, other));
        if (second)
        {
            second->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(second);
            waitQuiet(10);
            wait(200);
            step("SQL Editor: the second new editor closes again", second.isNull(),
                 second ? second->windowTitle() : QString());
        }
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    }

    // Oracle: run_script says what a block did as the worksheet says it, and
    // gives each statement back with its lines, so a "--" comment ends its line only
    if (alive && sheet && m_connection && m_oracle)
    {
        m_doing = "assistant: run_script with a block and a comment";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        if (const toAssistantTool *tool = toAssistantTools::find("run_script"))
            tool->run(QJsonObject { { "script", "begin\n  null;\nend;\n/\nselect 'e;f' -- inline comment ;\nas g from dual;\n" },
                                    { "reason", "smoke test" } },
                      *session, [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && waited < 20000; waited += 100)
            wait(100);
        delete session.data();
        const QJsonArray statements = result.value("statements").toArray();
        const QString blockSaid = statements.size() == 2 ? statements.at(0).toObject().value("database_said").toString() : QString();
        const QString echo = statements.size() == 2 ? statements.at(1).toObject().value("statement").toString() : QString();
        step("Assistant: run_script says a block completed, and gives a statement back with its line ends",
             blockSaid.startsWith("PL/SQL procedure successfully completed") && echo.contains("comment ;\nas g"),
             !answered ? QString("no answer") : QString("block: %1; statement: %2").arg(blockSaid, QString(echo).replace('\n', " / ")));
    }

    // Oracle: find_dependencies of a package names each object once, with the
    // parts that use it, and leaves out the body's use of its own spec
    if (alive && sheet && m_connection && m_oracle)
    {
        m_doing = "assistant: find_dependencies of a package";
        QString made;
        for (const QString &sql : { QString("create or replace package TORA_DEP_SMOKE as\n  function f return varchar2;\nend;"),
                                    QString("create or replace package body TORA_DEP_SMOKE as\n  function f return varchar2 is\n"
                                            "  begin\n    return to_char(sysdate);\n  end;\nend;") })
            if (const QString said = otherSession(sql); said.startsWith("error: "))
                made += said;
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        if (made.isEmpty())
            if (const toAssistantTool *tool = toAssistantTools::find("find_dependencies"))
                tool->run(QJsonObject { { "name", "TORA_DEP_SMOKE" } }, *session,
                          [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && made.isEmpty() && waited < 20000; waited += 100)
            wait(100);
        delete session.data();
        int standard = 0, itself = 0;
        QString standardFrom;
        for (const QJsonValue &row : result.value("uses").toArray())
        {
            const QJsonObject object = row.toObject();
            if (object.value("name").toString() == "STANDARD")
            {
                ++standard;
                standardFrom = object.value("used_from").toString();
            }
            if (object.value("name").toString() == "TORA_DEP_SMOKE")
                ++itself;
        }
        for (const QJsonValue &row : result.value("used_by").toArray())
            if (row.toObject().value("name").toString() == "TORA_DEP_SMOKE")
                ++itself;
        otherSession("drop package TORA_DEP_SMOKE");
        step("Assistant: find_dependencies of a package names each object once and not the package itself",
             made.isEmpty() && answered && standard == 1 && standardFrom == "PACKAGE, PACKAGE BODY" && itself == 0,
             !made.isEmpty() ? made
             : !answered ? QString("no answer")
             : QString("STANDARD %1 times (from \"%2\"), the package itself %3 times; %4")
                   .arg(standard).arg(standardFrom).arg(itself)
                   .arg(QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(250)));
    }

    // index_status names when the index was built, also of an index that a
    // refresh filled, or that is older than that note
    if (alive && sheet && m_connection)
    {
        m_doing = "assistant: index_status after a refresh";
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto call = [&](const char *name, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *tool = toAssistantTools::find(name))
                tool->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 120000; waited += 100)
                wait(100);
            return result;
        };
        QJsonObject refreshed = call("refresh_index", QJsonObject());
        for (int tries = 0; tries < 20 && refreshed.contains("error"); ++tries)
        {
            wait(1000); // the index is identified or read just now
            refreshed = call("refresh_index", QJsonObject());
        }
        if (toMetadataIndex *index = toMetadataIndexer::of(*m_connection).index())
            index->setNote("built", QString());
        const QJsonObject again = call("refresh_index", QJsonObject());
        const QJsonObject status = call("index_status", QJsonObject());
        // a schema the database lacks is refused and does not stay in the list
        const QString nowhere = m_oracle ? "TORA_NO_SUCH_SCHEMA" : "tora_no_such_schema";
        const QStringList listBefore = toMetadataIndexer::of(*m_connection).extraSchemas();
        const QJsonObject unknown = call("add_schema_to_index", QJsonObject { { "schema", nowhere } });
        const QStringList listAfter = toMetadataIndexer::of(*m_connection).extraSchemas();
        delete session.data();
        step("Assistant: add_schema_to_index refuses a schema the database does not have, and keeps it out of the list",
             unknown.contains("error") && listAfter == listBefore,
             QString("answer: %1; list before: %2, after: %3").arg(QString::fromUtf8(QJsonDocument(unknown).toJson(QJsonDocument::Compact)).left(160))
             .arg(listBefore.size()).arg(listAfter.size()));
        step("Assistant: index_status says when the index was built after a refresh that found no such date",
             !again.contains("error") && !status.value("built").toString().isEmpty(),
             QString("refresh: %1; status: %2").arg(QString::fromUtf8(QJsonDocument(again).toJson(QJsonDocument::Compact)).left(150),
                                                    QString::fromUtf8(QJsonDocument(status).toJson(QJsonDocument::Compact)).left(200)));
    }

    // list_actions finds the formatter by that word, with the SQL Editor in front
    if (alive && sheet && m_connection)
    {
        m_doing = "assistant: list_actions finds Format";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(200);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        if (const toAssistantTool *tool = toAssistantTools::find("list_actions"))
            tool->run(QJsonObject { { "words", "format" } }, *session, [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && waited < 10000; waited += 100)
            wait(100);
        delete session.data();
        QStringList texts;
        bool indent = false;
        for (const QJsonValue &each : result.value("actions").toArray())
        {
            texts << each.toObject().value("text").toString();
            // by what the entry itself says ("format" is also in "Information", a tab of its place)
            indent = indent || (each.toObject().value("text").toString() == "Indent" && !each.toObject().value("key").toString().isEmpty()
                                && each.toObject().value("tooltip").toString().contains("Format"));
        }
        step("Assistant: list_actions finds the formatter of the SQL Editor by the word \"format\"", indent,
             answered ? QString("found: %1").arg(texts.join(", ")) : QString("no answer"));
    }

    // Preferences names a database's page for people, not by its driver's
    // key, and the chat text's size reads as a difference
    if (alive)
    {
        m_doing = "preferences: page names and the chat text size";
        toPreferences preferences(m_window);
        QStringList pages, keys;
        for (int row = 0; row < preferences.TabSelection->count(); ++row)
        {
            const QString page = preferences.TabSelection->item(row)->text().trimmed();
            pages << page;
            if (QRegularExpression("^Q[A-Z0-9]+$").match(page).hasMatch())
                keys << page;
        }
        QString zero, less;
        if (QSpinBox *size = preferences.findChild<QSpinBox*>("AssistantFontSizeInt"))
        {
            const int was = size->value();
            size->setValue(0);
            zero = size->text();
            size->setValue(-2);
            less = size->text();
            size->setValue(was);
        }
        preferences.reject();
        step("Preferences: a database's page is named for the database, and the chat text's size says that it is relative",
             keys.isEmpty() && zero.contains("+0") && less.contains("-2") && !less.contains("+"),
             QString("pages: %1; size at 0 \"%2\", at -2 \"%3\"").arg(pages.join(", "), zero, less));
    }

    // The assistant's reading tools against the database, each as an agent
    // calls it: a result with what it is for, no error. Not being allowed
    // to read a view (V$SQL, performance_schema) is no failure of the tool,
    // nor an extension that is not installed (pg_stat_statements).
    if (alive && sheet && m_connection && !editTable.isEmpty())
    {
        m_doing = "assistant: its tools on the database";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("select * from %1 where id = 2").arg(editTable));
        sheet->editor()->setCursorPosition(0, 5);
        wait(300);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        struct Call
        {
            const char *tool;
            QJsonObject input;
            const char *wants;
        };
        const QList<Call> calls
        {
            { "list_objects", QJsonObject { { "name_like", editTable } }, "objects" },
            { "describe_table", QJsonObject { { "table", editTable } }, "columns" },
            { "get_ddl", QJsonObject { { "type", "TABLE" }, { "name", editTable } }, "ddl" },
            { "generate_ddl", QJsonObject { { "objects", QJsonArray { "TABLE " + editTable } } }, "ddl" },
            { "table_stats", QJsonObject { { "table", editTable } }, "table" },
            { "find_dependencies", QJsonObject { { "name", editTable } }, "used_by" },
            { "explain_plan", QJsonObject(), "plan" },
            { "run_query", QJsonObject { { "sql", "select count(*) from " + editTable } }, "rows" },
            { "top_sql", QJsonObject { { "limit", 3 } }, "statements" },
            { "sessions_and_locks", QJsonObject(), "sessions" },
        };
        QStringList failed, seen;
        for (const Call &each : calls)
        {
            const toAssistantTool *tool = toAssistantTools::find(each.tool);
            QJsonObject result;
            bool answered = false;
            if (tool)
                tool->run(each.input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            QStringList problems;
            for (auto it = result.constBegin(); it != result.constEnd(); ++it)
                if ((it.key() == "error" || it.key().endsWith("_error")) && !it.value().toString().startsWith("not permitted")
                        && !it.value().toString().startsWith("not available"))
                    problems << it.key() + ": " + it.value().toString().left(150);
            const bool denied = result.value(QString(each.wants) + "_error").toString().startsWith("not permitted")
                                || result.value(QString(each.wants) + "_error").toString().startsWith("not available");
            if (!answered || !problems.isEmpty() || (!result.contains(each.wants) && !denied))
                failed << QString("%1 (%2)").arg(each.tool, !answered ? QString("no answer") : problems.isEmpty()
                                                 ? QString("no %1 in %2").arg(each.wants, QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(150))
                                                 : problems.join("; "));
            else
                seen << QString(each.tool) + (!denied ? QString()
                                               : result.value(QString(each.wants) + "_error").toString().startsWith("not available")
                                               ? QString(" (not available)") : QString(" (not permitted)"));
        }
        // search_schema finds the table by its name (on PostgreSQL it found nothing)
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("search_schema")->run(QJsonObject { { "words", editTable.toLower() } }, *session,
                                                         [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            bool found = false;
            for (const QJsonValue &match : result.value("matches").toArray())
                found = found || match.toObject().value("name").toString().compare(editTable, Qt::CaseInsensitive) == 0;
            if (found)
                seen << "search_schema";
            else
                failed << "search_schema (" + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(200) + ")";
        }
        // the DDL of a table comes with the comments on it and on its columns
        if (m_oracle)
        {
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                }
                catch (const QString &)
                {
                }
            };
            run("drop table TORA_DDL_COMMENTS purge");
            run("create table TORA_DDL_COMMENTS (ID number, NAME varchar2(20))");
            run("comment on table TORA_DDL_COMMENTS is 'a table of the smoke test'");
            run("comment on column TORA_DDL_COMMENTS.NAME is 'what it is called'");
            // as the Schema Browser's DDL tab asks for it
            QString ddl;
            try
            {
                toExtract extract(*m_connection, nullptr);
                extract.setHeading(false);
                extract.setPrompt(false);
                QList<QPair<QString, toCache::ObjectRef> > objects;
                const QString owner = m_connection->user().toUpper();
                objects.append(QPair<QString, toCache::ObjectRef>("TABLE", toCache::ObjectRef(owner, "TORA_DDL_COMMENTS", owner)));
                ddl = extract.create(objects);
            }
            catch (const QString &thrown)
            {
                ddl = thrown;
            }
            // and as the assistant's get_ddl and generate_ddl give it
            QString told;
            for (const char *name : { "get_ddl", "generate_ddl" })
            {
                QJsonObject result;
                bool answered = false;
                const QJsonObject input = QString(name) == "get_ddl"
                    ? QJsonObject { { "type", "TABLE" }, { "name", "TORA_DDL_COMMENTS" } }
                    : QJsonObject { { "objects", QJsonArray { "TABLE TORA_DDL_COMMENTS" } } };
                toAssistantTools::find(name)->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 30000; waited += 100)
                    wait(100);
                const QString all = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                // each statement ends with its terminator, so the text runs as a script
                static const QRegularExpression ended(";(\\s|\\\\n)*COMMENT ON TABLE");
                if (all.contains("CREATE TABLE") && all.contains("COMMENT ON TABLE") && all.contains("what it is called")
                        && all.contains(ended))
                    seen << QString("%1 with a table's comments, each statement ended").arg(name);
                else
                    failed << QString("%1 without a table's comments (%2)").arg(name, all.right(300));
                // one without comments still comes
            }
            run("drop table TORA_DDL_COMMENTS purge");
            // a foreign key of two columns: one row, the columns in the key's order
            {
                run("drop table TORA_REF_CHILD purge");
                run("drop table TORA_REF_PARENT purge");
                run("create table TORA_REF_PARENT (A number, B number, constraint TORA_REF_PARENT_PK primary key (A, B))");
                run("create table TORA_REF_CHILD (X number, Y number, constraint TORA_REF_CHILD_FK foreign key (X, Y) references TORA_REF_PARENT (A, B))");
                QStringList conditions;
                try
                {
                    toConnectionSubLoan loan(*m_connection);
                    toQuery refs(loan, toSQL::string("toBrowser:TableReferences", *m_connection),
                                 toQueryParams() << m_connection->user().toUpper() << QString("TORA_REF_PARENT"));
                    const int width = refs.columns();
                    while (!refs.eof())
                    {
                        QStringList row;
                        for (int c = 0; c < width; ++c)
                            row << (QString)refs.readValue();
                        if (row.value(2) == "TORA_REF_CHILD_FK")
                            conditions << row.value(3);
                    }
                }
                catch (const QString &thrown)
                {
                    conditions << thrown;
                }
                conditions.sort();
                step("Schema Browser, References: a foreign key of two columns is one row that names both, in the key's order",
                     conditions.size() == 1 && conditions.at(0).contains("(X, Y)") && conditions.at(0).contains("(A, B)"),
                     conditions.join(" | ").left(280));
                run("drop table TORA_REF_CHILD purge");
                run("drop table TORA_REF_PARENT purge");
            }
            // a partitioned index, described as the comparison of schemas reads it
            {
                run("drop table TORA_PART_DESC purge");
                run("create table TORA_PART_DESC (ID number, NAME varchar2(20)) partition by range (ID) "
                    "(partition P_LOW values less than (100), partition P_HIGH values less than (maxvalue))");
                run("create index TORA_PART_DESC_IX on TORA_PART_DESC (NAME) local");
                QStringList described;
                try
                {
                    toExtract extract(*m_connection, nullptr);
                    extract.setHeading(false);
                    extract.setPrompt(false);
                    extract.setPartition(true);
                    QList<QPair<QString, toCache::ObjectRef> > objects;
                    const QString owner = m_connection->user().toUpper();
                    objects.append(QPair<QString, toCache::ObjectRef>("INDEX", toCache::ObjectRef(owner, "TORA_PART_DESC_IX", owner)));
                    for (const QString &line : extract.describe(objects))
                        described << line;
                }
                catch (const QString &thrown)
                {
                    described << thrown;
                }
                const QString all = described.join(" | ");
                const bool made = !otherSession("select count(*) from user_indexes where index_name = 'TORA_PART_DESC_IX'").startsWith("0");
                step("DB Extraction: the description of a partitioned index names its partitions",
                     !made || (all.contains("P_LOW") && all.contains("P_HIGH")),
                     made ? all.right(280) : QString("no partitioned index could be made here"));
                run("drop table TORA_PART_DESC purge");
            }
            if (ddl.contains("CREATE TABLE") && ddl.contains("COMMENT ON TABLE") && ddl.contains("a table of the smoke test")
                    && ddl.contains("COMMENT ON COLUMN") && ddl.contains("what it is called"))
                seen << "the DDL of a table with its comments";
            else
                failed << "the DDL of a table without its comments (" + ddl.simplified().right(300) + ")";
        }
        // PostgreSQL: a query may change rows (WITH ... DELETE ... RETURNING),
        // and no check of its text stops it: the read-only transaction does
        QString writeRefused;
        if (m_pg)
        {
            const QString before = otherSession("select count(*) from " + editTable);
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", QString("with d as (delete from %1 returning *) select count(*) from d").arg(editTable) } },
                                                     *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            const QString after = otherSession("select count(*) from " + editTable);
            const QString said = result.value("error").toString();
            if (!said.contains("read-only", Qt::CaseInsensitive) || before != after || before.isEmpty())
                failed << QString("run_query of a WITH ... DELETE: %1; rows before %2, after %3").arg(said.isEmpty() ? QString("no error") : said.left(120), before, after);
            else
                seen << "run_query refuses a WITH ... DELETE (read-only transaction)";
        }
        // Without its read-only transaction a query of the assistant's is
        // not sent. The test has the transaction's start fail, and asks for
        // a query whose trace no rollback takes away: a number of a
        // sequence (Oracle), a lock of the session (MySQL). PostgreSQL: a
        // session lock is refused before anything is tried, so a plain query,
        // whose text another session reads as the last one of its session.
        {
            if (m_oracle)
            {
                otherSession("drop sequence TORA_SMOKE_C2");
                otherSession("create sequence TORA_SMOKE_C2 nocache");
            }
            const QString leaves = m_oracle ? "select TORA_SMOKE_C2.nextval from dual"
                                   : m_pg ? "select 471100 as tora_smoke_c2" : "select get_lock('tora_smoke_c2', 0)";
            const QString trace = m_oracle ? "select last_number from user_sequences where sequence_name = 'TORA_SMOKE_C2'"
                                  : m_pg ? "select count(*) from pg_stat_activity where pid <> pg_backend_pid() and query like '%471100 as tora_smoke_c2%'"
                                         : "select case when is_used_lock('tora_smoke_c2') is null then 0 else 1 end";
            const QString before = otherSession(trace);
            QJsonObject result;
            bool answered = false;
            qputenv("TORA_TEST_ASSISTANT_READONLY_FAILS", "1");
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", leaves } }, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            qunsetenv("TORA_TEST_ASSISTANT_READONLY_FAILS");
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            const QString after = otherSession(trace);
            const QString said = result.value("error").toString();
            if (m_oracle)
                otherSession("drop sequence TORA_SMOKE_C2");
            if (!said.contains("read-only transaction could not be started") || before != after || before.isEmpty() || before.startsWith("error"))
                failed << QString("run_query without its read-only transaction: %1; trace of the query before %2, after %3")
                              .arg(said.isEmpty() ? QString("no error") : said.left(160), before, after);
            else
                seen << "run_query sends nothing when its read-only transaction cannot be started";
        }
        delete session.data();
        sheet->editor()->setModified(false);
        step("Assistant: its reading tools on the database", failed.isEmpty(),
             failed.isEmpty() ? seen.join(", ") : failed.join(" | "));
        // a query with an inline function and binds: Oracle 19.3 without patches ends its
        // describe with ORA-00600 [15216] when that is asked before the binds are there
        // (each bind once: the same server ends the session over a bind used twice here)
        if (m_oracle)
        {
            QString got, problem;
            int width = 0;
            try
            {
                toConnectionSubLoan loan(*m_connection);
                toQuery bound(loan, QString("with function tora_smoke_f(n varchar2) return varchar2 is begin return n || '!'; end;\n"
                                            "select tora_smoke_f(:a<char[100]>) as first, :b<char[100]> as second from dual"),
                              toQueryParams() << QString("one") << QString("two"));
                width = bound.columns();
                QStringList row;
                while (!bound.eof())
                    row << (QString)bound.readValue();
                got = row.join(",");
            }
            catch (const QString &said)
            {
                problem = said;
            }
            step("Oracle: a query with an inline function and bind variables runs, its columns known after the binds",
                 problem.isEmpty() && width == 2 && got == "one!,two", QString("%1 columns, row [%2] %3").arg(width).arg(got, problem.left(160)));
        }
        alive = look("assistant tools");
    }

}
