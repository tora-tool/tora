// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: the agent is stopped while TOra asks the user
// something for it. See tosmoketest.cpp.

#include "main/tosmoketestparts.h"
#include "assistant/toassistantchat.h"
#include "assistant/toassistantlaunch.h"
#include "core/toglobalevent.h"
#include "widgets/toterminal.h"

// The panel runs a program in its terminal, as an agent; its calls come
// through the bridge an agent starts (tora --assistant-mcp). Each question of
// TOra's is stopped once with New chat, one of them in every other way.
void toSmokeTest::assistantStopTest()
{
    m_doing = "the agent stopped while TOra asks";
    // (the agent of this test runs in the panel's terminal: a build without it opens a window of the system)
    if (!toTerminal::available())
    {
        step("Assistant stopped while TOra asks: skipped", true, "this build has no terminal widget");
        return;
    }
    m_answersOwn = true;
    QDockWidget *dock = nullptr;
    for (QDockWidget *one : m_window->findChildren<QDockWidget*>())
        if (one->objectName() == "Assistant Docklet")
            dock = one;
    QToolButton *agents = dock ? dock->findChild<QToolButton*>("assistantAgent") : nullptr;
    QAbstractButton *start = dock ? dock->findChild<QAbstractButton*>("assistantStart") : nullptr;
    QAbstractButton *fresh = dock ? dock->findChild<QAbstractButton*>("assistantNew") : nullptr;
    QAbstractButton *reload = dock ? dock->findChild<QAbstractButton*>("assistantReload") : nullptr;
    QToolButton *more = dock ? dock->findChild<QToolButton*>("assistantMore") : nullptr;
    toWorksheet *sheet = nullptr;
    toBrowser *browser = nullptr;
    toImportData *import = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!tool->menuItem() || !tool->canHandle(*m_connection))
            continue;
        const QString name = QString::fromLatin1(tool->menuItem());
        if (name == "Schema Browser")
            browser = qobject_cast<toBrowser*>(tool->createWindow());
        else if (name == "Import Table Data")
            import = qobject_cast<toImportData*>(tool->createWindow());
        else if (name == "SQL Editor")
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    }
    if (!agents || !agents->menu() || !start || !fresh || !reload || !more || !more->menu() || !sheet || !browser || !import)
    {
        step("Assistant stopped: the panel, an editor, the browser and the import window are there", false);
        m_answersOwn = false;
        return;
    }
    waitQuiet(15);

    // what the settings hold, put back at the end
    QHash<QString, QVariant> before;
    const auto ours = [](const QString &key)
    {
        return key == "Assistant/Agent" || key == "Assistant/CustomCommand" || key == "Assistant/Mode"
               || (key.startsWith("Assistant/") && (key.endsWith("/type") || key.endsWith("/database") || key.endsWith("/asked")));
    };
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (ours(key))
                before.insert(key, settings.value(key));
    }
    const auto setType = [](toConnection &connection, int type)
    {
        toAssistantPermissions given;
        given.type = type;
        given.store(connection);
    };
    const auto choose = [&](const QString &id)
    {
        for (QAction *action : agents->menu()->actions())
            if (action->text().startsWith(toAssistantAgent::find(id).name))
                action->trigger();
    };
    const bool shown = dock->isVisible();
    dock->show();
#ifdef Q_OS_WIN
    const QString lasting = "cmd.exe /k echo agent";
#else
    const QString lasting = "/bin/sh -c \"sleep 600\"";
#endif
    QSettings().setValue("Assistant/Mode", 0);
    QSettings().setValue("Assistant/CustomCommand", lasting);
    choose("custom");

    const QString table = m_oracle ? "TORA_SMOKE_STOP" : "tora_smoke_stop";
    const QString function = "tora_smoke_stop_f";
    const QString from = m_oracle ? " from dual" : "";
    const auto drop = [&]()
    {
        otherSession("drop table " + table + (m_oracle ? " purge" : ""));
        otherSession("drop function " + function + (m_pg ? "()" : ""));
    };
    drop();
    otherSession("create table " + table + " (id int primary key, name varchar(20))");
    {
        toConnectionSubLoan loan(*m_connection);
        toQuery one(loan, "insert into " + table + " values (1, 'one')", toQueryParams());
        one.eof();
        loan->commit();
    }
    const auto holds = [&]()
    {
        const QString made = m_oracle ? "select count(*) from user_objects where object_name = 'TORA_SMOKE_STOP_F'"
                             : m_pg ? "select count(*) from pg_proc where proname = 'tora_smoke_stop_f'"
                                    : "select count(*) from information_schema.routines where routine_name = 'tora_smoke_stop_f'";
        return otherSession("select count(*) from " + table) + " " + otherSession("select name from " + table) + ", functions " + otherSession(made);
    };

    // The questions, and what is done while one is open
    int asked = 0;
    QString last;
    std::function<void(QMessageBox*)> meanwhile;
    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool() && meanwhile)
            {
                const std::function<void(QMessageBox*)> once = meanwhile;
                meanwhile = nullptr;
                ++asked;
                last = box->windowTitle();
                once(box);
                return;
            }
    });
    answers.start(50);
    // what is deleted later goes when the main loop comes round, which inside a step is never
    const auto gone = [](const QPointer<toAssistantSession> &session)
    {
        if (session)
            QCoreApplication::sendPostedEvents(session, QEvent::DeferredDelete);
        return !session;
    };
    const auto current = [&]() { return dock->findChild<toAssistantSession*>(); };

    // One call of the agent's through its bridge
    QStringList wrong;
    std::unique_ptr<QProcess> bridge;
    const auto send = [&](const QString &tool, const QJsonObject &input)
    {
        toAssistantSession *session = current();
        bridge = std::make_unique<QProcess>();
        bridge->start(QCoreApplication::applicationFilePath(), { "--assistant-mcp", session ? session->socketName() : QString() });
        const QJsonObject call { { "jsonrpc", "2.0" }, { "id", 7 }, { "method", "tools/call" },
                                 { "params", QJsonObject { { "name", tool }, { "arguments", input } } } };
        bridge->write(QJsonDocument(call).toJson(QJsonDocument::Compact) + '\n');
    };
    // The call is sent, its question comes, "act" is done, and all of it is over without a trace
    const auto stopped = [&](const QString &what, const QString &tool, const QJsonObject &input, const std::function<void(QMessageBox*)> &act, bool ends)
    {
        if (!current())
            start->click();
        waitUntil([&] { return current() != nullptr; }, 15);
        const QPointer<toAssistantSession> session = current();
        // a terminal the panel has let go is deleted later, which inside a
        // step is never: done here, as the main loop does it, so that the
        // one found while the question is open is the panel's own
        for (toTerminal *one : dock->findChildren<toTerminal*>())
            QCoreApplication::sendPostedEvents(one, QEvent::DeferredDelete);
        const QString was = holds();
        asked = 0;
        last.clear();
        QPointer<QMessageBox> question;
        meanwhile = [&](QMessageBox *box) { question = box; act(box); };
        send(tool, input);
        QByteArray answer;
        waitUntil([&] { answer += bridge->readAllStandardOutput(); return (asked && !question) || (!asked && answer.contains('\n')); }, 20);
        wait(300);
        meanwhile = nullptr;
        const bool over = !ends || waitUntil([&] { return gone(session); }, 10);
        const QString now = holds();
        const QString told = QString::fromUtf8(answer + bridge->readAllStandardOutput()).simplified();
        const QString said = QString("%1: %2 asked (%3), question %4, session %5, %6 then %7, told [%8]").arg(what).arg(asked).arg(last,
                             question || toQuestion::open() ? "open" : "gone", session ? "there" : "gone", was, now, told.left(200));
        if (asked != 1 || question || toQuestion::open() || !over || (!ends && !session) || was != now)
            wrong << said;
        printf("      %s\n", qPrintable(said));
        fflush(stdout);
    };
    const auto newChat = [&](QMessageBox*) { fresh->click(); };

    const QJsonObject insert { { "sql", "insert into " + table + " values (2, 'two')" }, { "reason", "a test" } };
    const auto front = [](toToolWidget *tool) { toWorkSpaceSingle::Instance().setCurrentTool(tool); };

    const QString self = m_oracle ? "select sid || ',' || serial# from v$session where sid = sys_context('userenv', 'sid')"
                         : m_pg ? "select pg_backend_pid()" : "select connection_id()";

    // ---- each question once, New chat pressed while it is open
    const int production = toAssistantContext::Production, test = toAssistantContext::Test;
    front(sheet);
    setType(*m_connection, production);
    stopped("a statement", "execute_statement", insert, newChat, true);
    stopped("a script", "run_script", { { "sql", insert.value("sql").toString() + ";" }, { "reason", "a test" } }, newChat, true);
    {
        QString id;
        if (toAssistantSession *session = current())
            for (const toAssistantContext::GuiAction &action : session->guiActions())
                if (id.isEmpty() && action.enabled && action.path.startsWith("Edit"))
                    id = action.id;
        stopped("an action, " + id, "trigger_action", { { "id", id } }, newChat, true);
    }
    {
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        front(browser);
        browser->refresh();
        waitQuiet(15);
        // its page of the data, chosen by the user as a rule
        toAssistantGui::setControl(browser, "browserObjectType", "Tables");
        waitQuiet(15);
        for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                    tabs->setCurrentIndex(i);
        if (openData(browser, table, data, grid))
        {
            waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1 && grid->editModel()->columnCount() > 1; }, 10);
            stopped("a row of the grid", "edit_grid_row", { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "name", "changed" } } } }, newChat, true);
            if (data->hasPending() || data->hasUncommitted())
                wrong << "the row was changed in the grid";
        }
        front(sheet);
    }
    setType(*m_connection, test);
    {
        toConnectionSubLoan other(*m_connection);
        const auto ask = [&](const QString &sql)
        {
            toQuery query(other, sql, toQueryParams());
            return query.eof() ? QString() : (QString)query.readValue();
        };
        const QString id = ask(self);
        stopped("a session", "end_session", { { "id", id } }, newChat, true);
        if (ask(self) != id)
            wrong << "the session was ended";
    }
    const QString body = m_oracle ? " return number is begin return %1; end;" : m_pg ? "() returns int language sql as 'select %1'" : "() returns int deterministic return %1";
    const QString make = "create " + QString(m_oracle || m_pg ? "or replace " : "") + "function " + function + body;
    stopped("code on Test", m_oracle ? "compile_object" : "execute_statement", m_oracle ? QJsonObject { { "sql", make.arg(1) } } : QJsonObject { { "sql", make.arg(1) }, { "reason", "a test" } }, newChat, true);
    {
        import->setTable(table);
        wait(300);
        waitUntil([&] { return import->idle() && import->hasTable(); }, 30);
        stopped("a load", "import_load", QJsonObject(), newChat, true);
        front(sheet);
    }
    if (m_oracle)
    {
        setType(*m_connection, production);
        stopped("a compile", "compile_object", { { "sql", make.arg(1) } }, newChat, true);
        // Undo last compile, which the user asks for
        setType(*m_connection, toAssistantContext::Development);
        otherSession(make.arg(1));
        toAssistantSession *session = current();
        QJsonObject told;
        toAssistantTools::find("compile_object")->run({ { "sql", make.arg(2) } }, *session, [&](const QJsonObject &given) { told = given; });
        waitUntil([&] { return !told.isEmpty(); }, 20);
        const QPointer<toAssistantSession> there = session;
        QAction *undo = nullptr;
        for (QAction *action : more->menu()->actions())
            if (action->text().remove('&') == "Undo last compile" && action->isVisible())
                undo = action;
        asked = 0;
        meanwhile = newChat;
        if (undo)
            undo->trigger();
        const bool over = waitUntil([&] { return gone(there); }, 10);
        const QString line = otherSession("select text from user_source where name = 'TORA_SMOKE_STOP_F'");
        const QString said = QString("undo: in the menu %1, %2 asked, session %3, question %4, source %5").arg(undo ? "yes" : "no").arg(asked)
                             .arg(over ? "gone" : "there", toQuestion::open() ? "open" : "gone", line.trimmed());
        if (!undo || asked != 1 || !over || toQuestion::open() || !line.contains("return 2"))
            wrong << said;
        printf("      %s\n", qPrintable(said));
        otherSession("drop function " + function);
    }
    step("Assistant: New chat pressed while TOra asks for the agent: every question goes, nothing is done, and the next chat starts",
         wrong.isEmpty(), wrong.join(" || "));

    // ---- one question, every other way
    wrong.clear();
    setType(*m_connection, production);
    stopped("Reload", "execute_statement", insert, [&](QMessageBox*) { reload->click(); }, true);
    stopped("the agent's program ends", "execute_statement", insert, [&](QMessageBox*)
    {
        if (toTerminal *terminal = dock->findChild<toTerminal*>())
            QMetaObject::invokeMethod(terminal, "finished", Qt::DirectConnection);
    }, true);
    stopped("the agent's bridge is killed, then the user says no", "execute_statement", insert, [&](QMessageBox *box)
    {
        bridge->kill();
        bridge->waitForFinished(5000);
        // the socket's end arrives while the question is open
        QTimer::singleShot(700, box, &QDialog::reject);
    }, false);
    {
        // and it can go on: the next call of the same session is answered
        send("get_context", QJsonObject());
        QByteArray answer;
        waitUntil([&] { answer += bridge->readAllStandardOutput(); return answer.contains('\n'); }, 20);
        if (!answer.contains("\"id\":7"))
            wrong << "after the killed bridge the session answers [" + QString::fromUtf8(answer.left(200)) + "]";
    }
    {
        toConnection *other = nullptr;
        QString why;
        try
        {
            toConnectionOptions same = m_connection->connectionOptions();
            if (m_oracle)
                same.schema = same.schema.isEmpty() ? m_connection->user().toUpper() : QString();
            else
                same.options.insert("smoke");
            other = new toConnection(same);
            toConnectionRegistrySing::Instance().addConnection(other);
        }
        catch (const QString &error)
        {
            why = error;
        }
        if (other)
        {
            // (with an editor of its own open it cannot be closed while a
            // question stands: this question needs none)
            waitQuiet(15);
            toConnectionRegistrySing::Instance().changeConnection(*m_connection);
            fresh->click();
            wait(500);
            setType(*other, test);
            toConnectionRegistrySing::Instance().changeConnection(*other);
            waitUntil([&] { return current() && &current()->connection() == other; }, 10);
            if (toAssistantSession *session = current(); session && &session->connection() == other)
            {
                // the agent learns of the other connection first
                session->intercept("get_context");
                toConnectionSubLoan victim(*m_connection);
                toQuery own(victim, self, toQueryParams());
                const QString id = own.eof() ? QString() : (QString)own.readValue();
                const QPointer<toConnection> alive(other);
                stopped("the connection is closed", "end_session", { { "id", id } }, [&](QMessageBox*)
                {
                    toConnectionRegistrySing::Instance().removeConnection(other);
                }, true);
                if (!waitUntil([&] { return !alive; }, 20))
                    wrong << "the closed connection is still there";
            }
            else
                wrong << "the agent did not follow to the second connection";
        }
        else
            wrong << "a second connection: " + why;
        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
        front(sheet);
    }
    step("Assistant: Reload, the agent's end, its bridge killed and its connection closed while TOra asks: nothing is done, and TOra goes on",
         wrong.isEmpty(), wrong.join(" || "));

    // ---- the question of the start itself is in the panel and holds nothing:
    // Start pressed again meanwhile starts the agent again, once
    {
        QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && (key.endsWith("/type") || key.endsWith("/database") || key.endsWith("/asked")))
                settings.remove(key);
        settings.sync();
        asked = 0;
        meanwhile = nullptr;
        QWidget *strip = dock->findChild<QWidget*>("assistantTypeAsk");
        start->click();
        waitUntil([&] { return current() != nullptr; }, 15);
        const bool first = strip && strip->isVisible() && current() != nullptr;
        start->click();
        waitUntil([&] { return current() != nullptr; }, 15);
        wait(500);
        const qsizetype sessions = dock->findChildren<toAssistantSession*>().size();
        const bool second = strip && strip->isVisible();
        step("Assistant's start with the connection's type not said: no window asks, the question is in the panel, and Start pressed again starts one agent",
             asked == 0 && first && second && sessions == 1 && !toQuestion::open() && !QApplication::activeModalWidget(),
             QString("%1 windows asked, the question in the panel after the first start %2 and after the second %3, %4 sessions")
                 .arg(asked).arg(first ? "yes" : "no", second ? "yes" : "no").arg(sessions));
    }

#ifndef Q_OS_WIN
    // ---- the chat window's Stop: the turn ends, the session stays. A script
    // stands in for Claude Code; it works until it is interrupted.
    wrong.clear();
    setType(*m_connection, production);
    {
        QTemporaryDir folder;
        const QString program = folder.filePath("claude");
        QFile file(program);
        if (file.open(QIODevice::WriteOnly))
            file.write("#!/bin/sh\n"
                       "[ \"$1\" = auth ] && { echo '{\"loggedIn\":true,\"authMethod\":\"claude.ai\"}'; exit 0; }\n"
                       "while read -r line; do\n"
                       "  case \"$line\" in *interrupt*) echo '{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true}';; esac\n"
                       "done\n");
        file.close();
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", folder.path().toLocal8Bit() + ':' + path);
        QSettings().setValue("Assistant/Mode", 1);
        // the panel reads its form at its start only: over by its own menu
        const auto toggle = [&](const QString &text)
        {
            for (QAction *action : more->menu()->actions())
                if (action->text().remove('&') == text)
                    action->trigger();
        };
        QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
        choose("claude");
        toggle("Switch to the chat window");
        if (!current())
            start->click();
        toAssistantChat *chat = nullptr;
        waitUntil([&] { return (chat = dock->findChild<toAssistantChat*>()) != nullptr && current(); }, 20);
        const auto button = [&](const QString &text) -> QToolButton*
        {
            for (QToolButton *one : chat ? chat->findChildren<QToolButton*>() : QList<QToolButton*>())
                if (one->text() == text && one->isEnabled())
                    return one;
            return nullptr;
        };
        if (chat)
        {
            chat->compose("insert a row");
            waitUntil([&] { return button("Send") != nullptr; }, 10);
            if (button("Send"))
                button("Send")->click();
        }
        const bool working = waitUntil([&] { return button("Stop") != nullptr; }, 10);
        if (!working)
            wrong << QString("no turn runs in the chat window (%1)").arg(chat ? "chat there" : "no chat");
        else
        {
            stopped("the chat's Stop", "execute_statement", insert, [&](QMessageBox*) { button("Stop")->click(); }, false);
            if (!waitUntil([&] { return button("Send") != nullptr; }, 10))
                wrong << "the chat still works on its turn";
        }
        QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
        toggle("Switch to the terminal");
        qputenv("PATH", path);
    }
    step("Assistant, chat window: Stop pressed while TOra asks takes the question back and nothing is done", wrong.isEmpty(), wrong.join(" || "));
#endif

    answers.stop();
    bridge.reset();
    QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
    sheet->editor()->setModified(false);
    // one gone before the next: a debug build counts tools against the connection's widgets
    for (const QPointer<toToolWidget> &tool : QList<QPointer<toToolWidget>> { import, browser, sheet })
    {
        toWorkSpaceSingle::Instance().closeToolWidget(tool);
        waitUntil([&]
        {
            if (tool)
                QCoreApplication::sendPostedEvents(tool, QEvent::DeferredDelete);
            return !tool;
        }, 15);
    }
    waitQuiet(15);
    drop();
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (ours(key))
                settings.remove(key);
        for (auto each = before.cbegin(); each != before.cend(); ++each)
            settings.setValue(each.key(), each.value());
        settings.sync();
    }
    choose(before.value("Assistant/Agent", "claude").toString());
    toGlobalEventSingle::Instance().connectionTypeChanged();
    dock->setVisible(shown);
    m_answersOwn = false;
}
