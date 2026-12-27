// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "main/tosmoketestparts.h"
#include "core/toconnectionsubloan.h"
#include "tools/toworksheettrace.h"
#include "tools/toresulttableview.h"
#include "widgets/totabwidget.h"
#include "widgets/toresultmodel.h"
#include <QThreadPool>
#include <QUuid>
#include <QToolButton>
#include <QTabBar>
#include <QContextMenuEvent>
#include <QWindow>

// Mouse input as Qt's own test library sends it.
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state,
                                      Qt::MouseButton button, QEvent::Type type, Qt::KeyboardModifiers modifiers, int timestamp);

// Which of the trace's questions a message box is. macOS shows no title on
// one: there its text says it.
static bool asks(const QMessageBox *box, const char *title)
{
    if (!box->windowTitle().isEmpty())
        return box->windowTitle() == QLatin1String(title);
    const QString text = box->text();
    return QLatin1String(title) == QLatin1String("Uncommitted changes")
           ? text.startsWith("This session has uncommitted changes")
           : text.contains("end its session") || text.contains("End this session");
}

// Only the dedicated SQL Trace smoke mode calls this. Each case starts
// with an idle tab and no other owner of its physical session.
void toSmokeTest::sqlTraceEdges(toWorksheet *sheet)
{
    using State = toWorksheetTrace::State;
    auto *page = sheet->Trace;
    const auto start = [&](const QString &what) {
        page->pageAction->trigger();
        if (!page->reportPane->isHidden())
            page->start->click();
        if (sheet->LockedConnection || page->state != State::Ready)
        {
            step("SQL Trace idle before " + what, false);
            return false;
        }
        page->start->click();
        waitUntil([&] { return !page->busy(); }, 90);
        const bool tracing = page->state == State::Recording && sheet->LockedConnection
            && sheet->work().session.size() >= 2 && page->bannerStop->isVisible();
        step("SQL Trace start for " + what, tracing,
             QRegularExpression("ORA-[0-9]+").match(page->status->text()).captured());
        return tracing;
    };
    const auto stop = [&] {
        page->pageAction->trigger();
        page->bannerStop->click();
        return waitUntil([&] { return page->state == State::Ready || page->state == State::Unconfirmed; }, 45);
    };
    if (!start("assistant and Stop retry"))
        return;
    {
        const auto schemaLoan = sheet->assistantLoan();
        step("SQL Trace assistant schema lookup gets the traced session",
             schemaLoan && schemaLoan.data() == sheet->LockedConnection.data() && page->occupied());
    }
    for (auto *action : {sheet->commitAct, sheet->rollbackAct})
    {
        sheet->setNeedCommit(true);
        action->trigger();
        step("SQL Trace clears transaction controls after " + action->text(),
             !sheet->commitAct->isEnabled() && !sheet->rollbackAct->isEnabled()
             && sheet->LockedConnection && page->state == State::Recording);
    }
    toTestBarrier::arm("ping.done");
    QMetaObject::invokeMethod(m_connection, "keepAliveNow");
    const bool ping = waitUntil([] { return toTestBarrier::reached("ping.done"); }, 15);
    page->bannerStop->click();
    const bool pendingPing = page->state == State::Pending;
    toTestBarrier::open("ping.done");
    step("SQL Trace Stop waits for Firewall Mode on the recording session",
         ping && pendingPing && waitUntil([&] { return page->state == State::Ready; }, 45));
    if (!start("assistant after ping"))
        return;
    const QStringList ids = sheet->work().session;
    const auto original = toAssistantPermissions::of(*m_connection);
    {
        toAssistantSession session(*m_connection, nullptr);
        const auto assistant = [&](const QString &marker, bool confirm, bool accept)
        {
            toAssistantPermissions permissions;
            permissions.type = confirm ? toAssistantContext::Production : toAssistantContext::Development;
            permissions.store(*m_connection);
            const QString sql = "begin /* " + marker + " */ null; end;";
            QTimer answers;
            int asked = 0;
            bool exact = false;
            connect(&answers, &QTimer::timeout, this, [&] {
                auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
                if (!box || !box->isVisible() || !box->property("assistantGate").toBool())
                    return;
                ++asked;
                exact = box->informativeText().contains(sql) && page->state == State::Recording
                    && sheet->work().session == ids;
                const QString choice = confirm && exact && accept ? "Run it" : "Don't run";
                for (auto *button : box->buttons())
                    if (button->text().remove('&') == choice)
                        return button->click();
                box->reject();
            });
            struct Reply { bool done = false; QJsonObject result; };
            auto reply = std::make_shared<Reply>();
            m_answersOwn = true;
            answers.start(30);
            toAssistantTools::find("execute_statement")->run(
                {{"sql", sql}, {"reason", "Verify the SQL Trace session with an empty block."}}, session,
                [reply](const QJsonObject &result) { reply->result = result; reply->done = true; });
            const bool answered = waitUntil([&] { return reply->done && !sheet->working(); }, 30);
            answers.stop();
            m_answersOwn = false;
            const auto &result = reply->result;
            const bool consent = confirm ? asked == 1 && exact : !asked;
            step("SQL Trace assistant " + marker, answered && consent && !result.contains("error")
                 && result.value("ran").toBool() == accept && result.value("user_was_asked").toBool() == confirm
                 && result.value("declined_by_user").toBool() == !accept && sheet->work().session == ids
                 && page->state == State::Recording,
                 QString("asked %1, ran %2, declined %3").arg(asked).arg(result.value("ran").toBool())
                     .arg(result.value("declined_by_user").toBool()));
        };
        assistant("tora_trace_direct", false, true);
        assistant("tora_trace_declined", true, false);
        assistant("tora_trace_confirmed", true, true);
    }
    original.store(*m_connection);
    sheet->editor()->setModified(false);

    // Fail just before disable reaches Oracle. The session is still live
    // and the trace must be stopped on the same loan by Retry.
    const QWeakPointer<toConnectionSubLoan> first = sheet->LockedConnection;
    toTestBarrier::failNext("trace.stop");
    const bool failed = stop() && page->state == State::Unconfirmed
        && page->status->text().contains("trace.stop") && page->bannerStop->isEnabled()
        && sheet->LockedConnection == first.toStrongRef() && sheet->work().session == ids;
    step("SQL Trace failed Stop retains original session and offers retry", failed);
    if (!failed || !stop() || page->state != State::Ready)
    {
        step("SQL Trace retry", false);
        return;
    }
    const auto executed = [page](const QString &marker) {
        for (const auto &statement : page->report.statements)
            if (statement.sql.contains(marker))
                return statement.calls[toSqlTrace::Execute].count;
        return qint64(0);
    };
    step("SQL Trace retry returned both accepted assistant statements and no declined statement",
         page->reportPane->isVisible() && executed("tora_trace_direct") == 1
         && executed("tora_trace_confirmed") == 1 && !executed("tora_trace_declined"));
    if (sheet->LockedConnection)
        QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, false));
    step("SQL Trace retry released the loan", waitUntil([&] { return first.isNull(); }, 10));

    {
        auto one = sheet->assistantLoan();
        auto two = sheet->assistantLoan();
        const bool same = one && two && one.data() == two.data();
        one.clear();
        const bool queued = page->occupied();
        two.clear();
        step("SQL Trace tracks both queued assistant leases without a trace", same && queued && !page->occupied());
        QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, false));
    }
    auto &workspace = toWorkSpaceSingle::Instance();
    const auto newSheet = [&]() -> toWorksheet * {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
                return qobject_cast<toWorksheet *>(tool->createWindow());
        return nullptr;
    };
    const auto nextTab = [&] {
        sheet = newSheet();
        if (!sheet)
        {
            step("SQL Trace opens another tab", false);
            return false;
        }
        workspace.setCurrentTool(sheet);
        waitQuiet(10);
        page = sheet->Trace;
        return true;
    };
    const auto closeWith = [&](bool end) {
        int prompts = 0;
        QTimer answers;
        connect(&answers, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box || !box->isVisible())
                return;
            if (asks(box, "End traced session?"))
            {
                ++prompts;
                for (auto *button : box->buttons())
                    if (button->text().remove('&') == (end ? "End session" : "Cancel"))
                        return button->click();
            }
            box->reject();
        });
        m_answersOwn = true;
        answers.start(20);
        QPointer<toWorksheet> current = sheet;
        bool closed = workspace.closeToolWidget(sheet);
        if (!closed && current && page->closingTab())
        {
            waitUntil([&] { return !current || !page->closingTab(); }, 20);
            closed = !current;
        }
        answers.stop();
        m_answersOwn = false;
        return prompts == 1 && closed == end;
    };

    if (!start("persistent Stop failure"))
        return;
    const QWeakPointer<toConnectionSubLoan> stuck = sheet->LockedConnection;
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        toTestBarrier::failNext("trace.stop");
        if (!stop() || page->state != State::Unconfirmed || sheet->LockedConnection != stuck.toStrongRef())
        {
            step("SQL Trace repeat failure keeps the original session", false);
            return;
        }
    }
    QPointer<toWorksheet> failedTab = sheet;
    const bool canceled = closeWith(false) && failedTab && page->state == State::Unconfirmed
        && page->bannerStop->isEnabled() && sheet->LockedConnection == stuck.toStrongRef();
    step("SQL Trace cancel leaves Retry available after two failed Stops", canceled);
    const bool retired = canceled && closeWith(true) && !failedTab && waitUntil([&] { return stuck.isNull(); }, 10);
    step("SQL Trace explicit end closes after two failed Stops", retired);
    if (!retired || !nextTab())
        return;


    if (!start("blocked transaction check"))
        return;
    toTestBarrier::arm("trace.check");
    QPointer<toWorksheet> checking = sheet;
    const bool blocked = !workspace.closeToolWidget(sheet)
        && waitUntil([] { return toTestBarrier::reached("trace.check"); }, 10);
    const bool detachedCheck = blocked && closeWith(true) && !checking;
    toTestBarrier::open("trace.check");
    step("SQL Trace can close during a blocked transaction check", detachedCheck);
    if (!detachedCheck || !nextTab())
        return;

    // Hold the worker at the database boundary until AFTER the tab
    // disappears. Neither path may touch its loan in the GUI thread.
    for (bool read : {false, true})
    {
        const QString point = read ? "trace.read" : "trace.disable";
        if (!start(point))
            return;
        sheet->editor()->setText("select to_clob('trace sample') from dual");
        sheet->editor()->selectAll();
        QMetaObject::invokeMethod(sheet, "slotExecute");
        sheet->editor()->setModified(false);
        waitRan(sheet, 20);
        page->pageAction->trigger();
        const QWeakPointer<toConnectionSubLoan> pending = sheet->LockedConnection;
        QPointer<toWorksheet> tab = sheet;
        toTestBarrier::arm(point);
        page->bannerStop->click();
        const bool waiting = waitUntil([&] { return toTestBarrier::reached(point); }, 15);
        const auto cell = sheet->Result->model() ? sheet->Result->model()->index(0, 1) : QModelIndex();
        step("SQL Trace blocks LOB access during " + point, waiting && cell.isValid() && !sheet->Result->isEnabled()
             && !cell.data(Qt::EditRole).isValid() && cell.data().toString().contains("Waiting for SQL Trace"));
        step("SQL Trace reports why commands are blocked during " + point, page->blocksCommand());
        sheet->RefreshSeconds = 60;
        sheet->slotRefresh();
        step("SQL Trace keeps timed refresh scheduled during " + point, waiting && sheet->RefreshTimer.isActive());
        sheet->RefreshTimer.stop();
        sheet->RefreshSeconds = 0;
        const bool kept = waiting && (read || (closeWith(false) && tab && page->state == State::Stopping));
        const bool detached = kept && (read ? workspace.closeToolWidget(sheet) : closeWith(true))
            && !tab && !pending.isNull();
        toTestBarrier::open(point);
        step("SQL Trace closes while Oracle is held at " + point, detached);
        step("SQL Trace worker retires the session after " + point,
             waitUntil([&] { return pending.isNull(); }, 15));
        if (!detached || !nextTab())
            return;
    }


    // The other editor must run successfully without contributing SQL to
    // this capture, even when it becomes the foreground tab.
    if (!start("two tabs and incremental fetch"))
        return;
    const auto execute = [&](toWorksheet *tab, const QString &sql) {
        tab->editor()->setText(sql);
        tab->editor()->selectAll();
        QMetaObject::invokeMethod(tab, "slotExecute");
        tab->editor()->setModified(false);
    };
    const auto captureIds = sheet->work().session;
    auto *other = newSheet();
    if (other && other != sheet)
    {
        workspace.setCurrentTool(other);
        waitQuiet(10);
        QMetaObject::invokeMethod(other, "slotLockConnection", Q_ARG(bool, true));
        execute(other, "select 27 as tora_trace_outside from dual");
        bool done = waitRan(other, 20);
        step("SQL Trace second tab uses its own session", done && other->Result->model()
             && other->Result->model()->rowCount() == 1 && !other->work().session.isEmpty()
             && other->work().session != captureIds && !other->Trace->holds()
             && page->state == State::Recording && sheet->work().session == captureIds);
    }
    else
        step("SQL Trace opens a second worksheet", false);
    workspace.setCurrentTool(sheet);
    execute(sheet, "select level as tora_trace_inside from dual connect by level <= 5000");
    auto *grid = sheet->Result;
    const auto waiting = [&] {
        return grid->model() && grid->model()->rowCount() > 0 && grid->model()->rowCount() < 5000
            && grid->running() && !sheet->working();
    };
    waitUntil(waiting, 20);
    wait(300);
    const int received = grid->model() ? grid->model()->rowCount() : 0;
    const bool partial = waiting();
    page->pageAction->trigger();
    page->bannerStop->click();
    wait(800);
    step("SQL Trace Stop leaves the paused result intact", partial && page->state == State::Pending
         && !page->stop->isEnabled() && sheet->work().session == captureIds
         && grid->model() && grid->model()->rowCount() == received, QString("%1 of 5000 rows").arg(received));
    sheet->ResultTab->setCurrentWidget(grid);
    if (grid->model())
        grid->model()->readAll();
    const bool ready = waitUntil([&] { return page->state == State::Ready; }, 45);
    bool inside = false, outside = false;
    for (const auto &s : page->report.statements)
    {
        if (s.sql.contains("tora_trace_inside", Qt::CaseInsensitive))
            inside = s.calls[toSqlTrace::Fetch].rows == 5000;
        outside |= s.sql.contains("tora_trace_outside", Qt::CaseInsensitive);
    }
    step("SQL Trace Read All finishes the deferred Stop", ready && page->isVisible()
         && grid->model() && grid->model()->rowCount() == 5000 && inside && !sheet->LockedConnection);
    step("SQL Trace report excludes the other tab", ready && inside && !outside);
    if (other && other != sheet)
        workspace.closeToolWidget(other);
    workspace.setCurrentTool(sheet);
    if (!ready)
        return;

    if (!start("close with a half-read result"))
        return;
    execute(sheet, "select level from dual connect by level <= 5000");
    grid = sheet->Result;
    const bool paused = waitUntil(waiting, 20);
    QPointer<toWorksheet> halfRead = sheet;
    workspace.closeToolWidget(sheet);
    const bool closedPaused = paused && waitUntil([&] { return !halfRead; }, 15);
    step("SQL Trace close releases a half-read result", closedPaused);
    if (!closedPaused || !nextTab())
        return;

    if (!start("close with an open transaction"))
        return;
    execute(sheet, "declare id varchar2(128); begin id := dbms_transaction.local_transaction_id(true); end;");
    const bool active = waitRan(sheet, 20) && sheet->commitAct->isEnabled();
    sheet->editor()->setModified(false);
    QPointer<toWorksheet> transaction = sheet;
    const auto closeTransaction = [&](const QString &choice) {
        int prompts = 0;
        QTimer answers;
        connect(&answers, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box || !box->isVisible())
                return;
            if (asks(box, "Uncommitted changes"))
            {
                ++prompts;
                for (auto *button : box->buttons())
                    if (button->text().remove('&') == choice)
                        return button->click();
            }
            box->reject();
        });
        m_answersOwn = true;
        answers.start(20);
        workspace.closeToolWidget(sheet);
        const bool done = waitUntil([&] { return !transaction || !page->closingTab(); }, 20);
        answers.stop();
        m_answersOwn = false;
        return done && prompts == 1;
    };
    const bool retained = active && closeTransaction("Cancel") && transaction
        && page->state == State::Recording && sheet->commitAct->isEnabled();
    step("SQL Trace cancel keeps the open transaction and recording", retained);
    const bool rolledBack = retained && closeTransaction("Rollback") && !transaction;
    step("SQL Trace explicit Rollback completes the close", rolledBack);
    if (!rolledBack || !nextTab())
        return;


    if (!start("disconnect"))
        return;
    sheet->outputAct->setChecked(true);
    step("SQL Trace output enabled before session loss", sheet->outputAct->isChecked());
    const QWeakPointer<toConnectionSubLoan> lost = sheet->LockedConnection;
    const bool real = qEnvironmentVariable("TORA_TEST_TRACE_KILL_OWN") == "1";
    const auto lostIds = sheet->work().session;
    if (real)
    {
        // Only this fresh, purpose-created session can qualify. Match its
        // private marker, instance, audit ID and the original SID/serial
        // from the worksheet before issuing the numeric command.
        // Allocate a local transaction without changing any table.
        execute(sheet, "declare id varchar2(128); begin id := dbms_transaction.local_transaction_id(true); end;");
        const bool open = waitRan(sheet, 20) && sheet->commitAct->isEnabled();
        step("SQL Trace test transaction is open before disconnect", open);
        if (!open)
            return;
        page->pageAction->trigger();
        page->timer->stop();
        struct Outcome
        {
            std::atomic_bool marked{false}, done{false};
            QSemaphore stopping;
            bool ended = false;
            QString error;
        };
        auto result = std::make_shared<Outcome>();
        QThreadPool::globalInstance()->start([target = sheet->LockedConnection, db = m_connection, lostIds, result]() mutable {
            try
            {
                const QString mark = "TORA_" + QUuid::createUuid().toString(QUuid::Id128);
                target->execute(QStringLiteral("begin dbms_session.set_identifier('%1'); end;").arg(mark));
                QString instance, audit;
                {
                    toQuery self(*target, QStringLiteral(
                        "select sys_context('USERENV','INSTANCE'), sys_context('USERENV','SESSIONID') from dual"), {});
                    instance = static_cast<QString>(self.readValue());
                    audit = static_cast<QString>(self.readValue());
                }
                result->marked = true;
                if (!result->stopping.tryAcquire(1, 30000))
                    throw QStringLiteral("Stop was not reached.");
                toConnectionSubLoan observer(*db);
                toQuery verify(observer, QStringLiteral(
                    "select sid, serial# from v$session where client_identifier=:marker<char[64]> "
                    "and username=sys_context('USERENV','SESSION_USER') and sql_trace='ENABLED' "
                    "and sid<>to_number(sys_context('USERENV','SID')) "
                    "and sys_context('USERENV','INSTANCE')=:inst<char[32]> and audsid=to_number(:test_audsid<char[32]>)"),
                    toQueryParams() << mark << instance << audit);
                if (!verify.eof())
                {
                    const auto sid = static_cast<QString>(verify.readValue()).toUInt();
                    const auto serial = static_cast<QString>(verify.readValue()).toUInt();
                    if (sid && serial && verify.eof() && QString::number(sid) == lostIds.value(0)
                        && QString::number(serial) == lostIds.value(1))
                    {
                        observer.execute(QStringLiteral("alter system kill session '%1,%2' immediate").arg(sid).arg(serial));
                        result->ended = true;
                    }
                }
            }
            catch (const QString &e) { result->error = QRegularExpression("ORA-[0-9]+").match(e).captured(); }
            catch (...) {}
            target.clear();
            result->done = true;
        });
        const bool marked = waitUntil([&] { return result->marked || result->done; }, 30) && result->marked;
        toTestBarrier::arm("trace.disable");
        if (marked)
            page->bannerStop->click();
        const bool stopping = marked && waitUntil([] { return toTestBarrier::reached("trace.disable"); }, 15);
        if (stopping)
            result->stopping.release();
        const bool done = waitUntil([&] { return result->done.load(); }, 45);
        toTestBarrier::open("trace.disable");
        step("SQL Trace server ended only the marked test session", done && result->ended,
             done ? result->error : QString("timeout"));
        if (!done || !stopping || !result->ended)
            return;
    }
    else
        (*sheet->LockedConnection)->setBroken();
    const bool removed = waitUntil([&] { return page->state == State::Ready && lost.isNull(); }, 15);
    step(real ? "SQL Trace server disconnect retires the loan and reports unconfirmed Stop"
              : "SQL Trace simulated disconnect retires broken loan and reports unconfirmed Stop",
         removed && page->status->text().contains("Stop unconfirmed") && !sheet->LockedConnection
         && !page->bannerStop->isVisible() && !page->stop->isEnabled()
         && !sheet->outputAct->isChecked() && page->status->text().contains("uncommitted work")
         && !sheet->commitAct->isEnabled() && !sheet->rollbackAct->isEnabled());
    if (!removed || !start("close after disconnect"))
        return;
    step("SQL Trace restart uses a different session", sheet->work().session != lostIds);
    QPointer<toWorksheet> tab = sheet;
    const QWeakPointer<toConnectionSubLoan> last = sheet->LockedConnection;
    sheet->editor()->setText("select 1 from dual");
    sheet->editor()->setModified(true);
    QTimer discard;
    int questions = 0;
    connect(&discard, &QTimer::timeout, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            box = qobject_cast<QMessageBox *>(toQuestion::open());
        if (!box || !box->isVisible())
            return;
        if (auto *button = box->button(QMessageBox::Discard))
        {
            ++questions;
            button->click();
        }
        else
            box->reject();
    });
    m_answersOwn = true;
    discard.start(20);
    toTestBarrier::arm("trace.read");
    const bool deferred = !toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    const bool closed = waitUntil([&] { return (!tab && last.isNull()) || toTestBarrier::reached("trace.read"); }, 45)
        && !tab && last.isNull();
    toTestBarrier::open("trace.read");
    discard.stop();
    m_answersOwn = false;
    step("SQL Trace deferred close asks about unsaved text once", questions == 1, QString::number(questions));
    step("SQL Trace close waits for Stop, closes the tab and releases its session", deferred && closed);
}

// Run each close scenario in its own process. In particular, Exit must
// traverse the main window and return through the application's event loop.
void toSmokeTest::sqlTraceClose(toWorksheet *sheet, const QString &scenario)
{
    using State = toWorksheetTrace::State;
    auto &workspace = toWorkSpaceSingle::Instance();
    QPointer<toWorksheet> traced(sheet);
    QPointer<toConnection> database(m_connection);
    auto *page = sheet->Trace;
    const auto finish = [this] {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        leave(m_failed ? 1 : 0);
    };
    const auto execute = [&](toWorksheet *tab, const QString &sql) {
        workspace.setCurrentTool(tab);
        tab->editor()->setText(sql);
        tab->editor()->selectAll();
        QMetaObject::invokeMethod(tab, "slotExecute");
        const bool done = waitRan(tab, 30);
        tab->editor()->setModified(false);
        return done;
    };
    const auto transaction = [&](toWorksheet *tab) {
        return execute(tab, "declare id varchar2(128); begin id := dbms_transaction.local_transaction_id(true); end;")
            && tab->commitAct->isEnabled();
    };
    const auto answer = [](QMessageBox *box, const QString &choice) {
        for (auto *button : box->buttons())
            // macOS labels the standard Discard button "Don't Save"
            if (button->text().remove('&') == choice
                || (choice == "Discard" && box->standardButton(button) == QMessageBox::Discard))
            {
                button->click();
                return true;
            }
        box->reject();
        return false;
    };
    const bool neighbor = scenario == "save" || scenario == "transaction";
    QPointer<toWorksheet> right, last;
    if (neighbor)
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            {
                right = qobject_cast<toWorksheet *>(tool->createWindow());
                last = qobject_cast<toWorksheet *>(tool->createWindow());
                break;
            }
        if (!right || !last || (scenario == "transaction" && !transaction(right)))
        {
            step("SQL Trace prepare neighboring tabs", false);
            return finish();
        }
        if (scenario == "save")
        {
            right->editor()->setText("select 42 from dual");
            right->editor()->setModified(true);
        }
    }
    workspace.setCurrentTool(sheet);
    page->pageAction->trigger();
    auto returned = std::make_shared<std::atomic_bool>(false);
    const auto delay = [&](int seconds) {
        page->beforeTraceCall = [held = sheet->LockedConnection, seconds, returned] {
            held->execute(QStringLiteral("begin dbms_session.sleep(%1); end;").arg(seconds));
            *returned = true;
        };
    };
    const bool starting = scenario == "startbusy";
    if (starting)
    {
        QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, true));
        if (!sheet->LockedConnection)
        {
            step("SQL Trace retained session for Start", false);
            return finish();
        }
        delay(5);
    }
    page->start->click();
    const bool started = starting ? page->state == State::Starting
        : waitUntil([&] { return !page->busy(); }, 60) && page->state == State::Recording;
    const bool valid = started && sheet->work().session.size() >= 2;
    step("SQL Trace start " + scenario, valid);
    if (!valid)
        return finish();
    const QWeakPointer<toConnectionSubLoan> loan = sheet->LockedConnection;
    const auto ids = sheet->work().session;
    m_answersOwn = true;
    // Observe the actual server wait on this SID and serial, not just a
    // worker reaching the line before it sends its call.
    const auto sleeping = [&] {
        auto seen = std::make_shared<std::atomic_int>(0);
        QThreadPool::globalInstance()->start([db = m_connection, use = toConnectionUse::ifOpen(*m_connection), ids, seen, returned] {
            try
            {
                if (use.held())
                {
                    toConnectionSubLoan monitor(*db);
                    for (int n = 0; n < 50 && !returned->load(); ++n)
                    {
                        toQuery query(monitor, QStringLiteral(
                            "select 1 from v$session where sid=to_number(:s<char[32]>) and serial#=to_number(:n<char[32]>) "
                            "and username=sys_context('USERENV','SESSION_USER') "
                            "and event='PL/SQL lock timer' and state='WAITING'"), toQueryParams() << ids[0] << ids[1]);
                        if (!query.eof())
                        {
                            *seen = 1;
                            return;
                        }
                        QThread::msleep(30);
                    }
                }
            }
            catch (...) {}
            *seen = -1;
        });
        const bool waiting = waitUntil([&] { return seen->load() != 0; }, 15) && *seen == 1 && !returned->load();
        step("SQL Trace observed the session waiting in Oracle", waiting);
        return waiting;
    };

    if (neighbor)
    {
        auto *bar = workspace.findChild<QTabBar *>("ToolWidgetArea");
        const int count = bar ? bar->count() : 0;
        delay(3);
        const bool deferred = !workspace.closeToolWidget(sheet);
        step("SQL Trace first close is deferred", deferred);
        if (!deferred || !sleeping())
            return finish();
        bool overlapped = false, held = false, answered = false;
        QElapsedTimer elapsed;
        elapsed.start();
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box)
                return;
            if (!returned->load() && elapsed.elapsed() < 10000)
            {
                overlapped = true;
                return;
            }
            if (traced && page->busy() && elapsed.elapsed() < 4500)
                return;
            held = returned->load() && traced && right && last && workspace.currentTool() == right
                && bar && bar->count() == count;
            answered = answer(box, scenario == "save" ? "Discard" : "Cancel");
        });
        timer.start(25);
        // Exercise both entry points that remove tabs after a dialog.
        bool closedRight;
        if (scenario == "save" && bar)
        {
            workspace.setCurrentTool(right);
            bar->tabCloseRequested(bar->currentIndex());
            closedRight = !right;
        }
        else
            closedRight = workspace.closeToolWidget(right);
        timer.stop();
        const bool gone = waitUntil([&] { return traced.isNull() && loan.isNull(); }, 20);
        step("SQL Trace waits behind the neighboring question " + scenario, overlapped && held && answered);
        step("SQL Trace closes the correct tab after " + scenario,
             gone && last && closedRight == (scenario == "save") && right.isNull() == closedRight
             && bar && bar->count() == count - 1 - int(closedRight)
             && workspace.toolWindowList().contains(last)
             && (!right || (right->commitAct->isEnabled() && workspace.toolWindowList().contains(right))));
        if (right)
            right->rollbackChanges();
        return finish();
    }

    if (scenario == "twice" || scenario == "latecancel")
    {
        delay(3);
        const bool first = !workspace.closeToolWidget(sheet) && sleeping();
        bool canceled = false;
        QTimer timer;
        QElapsedTimer elapsed;
        elapsed.start();
        connect(&timer, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box)
                return;
            if (scenario == "latecancel" && elapsed.elapsed() < 3800)
                return;
            const bool timing = returned->load() == (scenario == "latecancel");
            canceled = answer(box, "Cancel") && timing;
        });
        timer.start(30);
        const bool second = first && !workspace.closeToolWidget(sheet);
        timer.stop();
        const bool gone = waitUntil([&] { return !traced && loan.isNull(); }, 15);
        step("SQL Trace Cancel on the second close preserves the first", second && canceled && gone);
        return finish();
    }

    const auto serverEnded = [&] {
        const bool ended = waitUntil([&] {
            toConnectionSubLoan monitor(*m_connection);
            toQuery query(monitor, QStringLiteral("select 1 from v$session where sid=to_number(:s<char[32]>) "
                                                  "and serial#=to_number(:n<char[32]>)"), toQueryParams() << ids[0] << ids[1]);
            return query.eof();
        }, 15);
        step("SQL Trace " + scenario + " ended the session on the server", ended);
    };

    if (scenario == "ping")
    {
        // Firewall Mode's check of the idle session has not come back.
        toTestBarrier::arm("ping.done");
        QMetaObject::invokeMethod(m_connection, "keepAliveNow");
        const bool out = waitUntil([] { return toTestBarrier::reached("ping.done"); }, 15);
        const auto closing = [&](const QString &choice) {
            int asked = 0;
            QTimer timer;
            connect(&timer, &QTimer::timeout, this, [&] {
                auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
                if (box && box->isVisible() && asks(box, "End traced session?"))
                    asked += answer(box, choice);
            });
            timer.start(30);
            workspace.closeToolWidget(sheet);
            timer.stop();
            return asked;
        };
        const bool deferred = !closing("Cancel") && traced;
        wait(1500);
        step("SQL Trace close waits for a session check", out && deferred && traced && page->state == State::Pending);
        const bool kept = traced && closing("Cancel") == 1 && traced && page->state == State::Pending;
        step("SQL Trace Cancel keeps waiting for the session check", kept);
        const bool ended = traced && closing("End session") == 1 && !traced;
        step("SQL Trace second close ends a session whose check is out", ended);
        toTestBarrier::open("ping.done");
        waitUntil([&] { return !traced && loan.isNull(); }, 15);
        serverEnded();
        return finish();
    }

    if (scenario == "records")
    {
        // What a report must keep: records that 19c gives one line number,
        // and SQL text longer than the 4000 bytes the server returns.
        const auto sql = [](const QString &mark, int bytes) {
            const QString head = "select /* " + mark + " ", tail = " */ 1 from dual";
            return head + QString(bytes - head.size() - tail.size(), 'x') + tail;
        };
        const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE");
        QString lines = "select /* tora_trace_lines */ 0";
        for (int n = 1; n <= 250; ++n)
            lines += QString("\n       + %1 -- line").arg(n);
        bool ran = execute(sheet, lines + "\n  from dual") && execute(sheet, "select /* tora_trace_lob */ to_clob('one') from dual")
            && execute(sheet, sql("tora_trace_4050", 4050)) && execute(sheet, sql("tora_trace_9000", 9000))
            && execute(sheet, "select /* tora_trace_marker\nEND OF STMT\n*/ 1 from dual");
        if (!table.isEmpty())
            ran = ran && execute(sheet, "delete /* tora_trace_delete */ from " + table + " where 1 = 0")
                && execute(sheet, "commit");
        page->pageAction->trigger();
        page->bannerStop->click();
        const bool stopped = waitUntil([&] { return page->state == State::Ready; }, 60);
        step("SQL Trace reads the report of long lines and equal line numbers",
             ran && stopped && page->report.error.isEmpty() && page->reportPane->isVisible(), page->status->text());
        const auto found = [page](const QString &mark) {
            for (const auto &statement : page->report.statements)
                if (statement.sql.contains(mark))
                    return statement;
            return toSqlTrace::Statement{};
        };
        for (const QString &mark : {QString("tora_trace_lines"), QString("tora_trace_lob"), QString("tora_trace_4050"), QString("tora_trace_9000"),
                                    QString(table.isEmpty() ? "" : "tora_trace_delete")})
            if (!mark.isEmpty())
            {
                const auto statement = found(mark);
                step("SQL Trace report has " + mark, statement.calls[toSqlTrace::Execute].count == 1
                     && !statement.plans.isEmpty());
            }
        const QString cut = found("tora_trace_lines").sql;
        step("SQL Trace says where the server cut long SQL text", cut.count(QChar(0x2026)) == 1 && cut.contains("+ 1 -- line\n")
             && cut.endsWith("from dual") && found("tora_trace_4050").sql.endsWith(QChar(0x2026))
             && found("tora_trace_9000").sql.count(QChar(0x2026)) == 2 && page->summary->text().contains("4,000"),
             page->summary->text());
        const auto marker = found("tora_trace_marker");
        step("SQL Trace keeps a line of the SQL text that reads as the end of it", !page->report.partial()
             && marker.sql.contains("\nEND OF STMT\n") && marker.sql.endsWith("1 from dual")
             && marker.calls[toSqlTrace::Execute].count == 1, marker.sql.right(60).replace('\n', " / "));
        sheet->editor()->setModified(false);
        return finish();
    }

    if (scenario == "stale")
    {
        // A Stop that failed at a close found no transaction. Work begun
        // since then is asked about by a close that comes before the
        // reader has looked again.
        int asked = 0;
        QTimer answers;
        connect(&answers, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box || !box->isVisible() || !asks(box, "End traced session?"))
                return;
            ++asked;
            answer(box, "Cancel");
        });
        m_answersOwn = true;
        toTestBarrier::failNext("trace.stop");
        const bool deferred = !workspace.closeToolWidget(sheet);
        const bool unconfirmed = waitUntil([&] { return page->state == State::Unconfirmed; }, 30);
        const bool worked = traced && unconfirmed && transaction(sheet);
        toTestBarrier::arm("trace.reading");
        if (worked)
        {
            page->pageAction->trigger();
            page->bannerStop->click();
        }
        const bool reading = worked && waitUntil([] { return toTestBarrier::reached("trace.reading"); }, 30)
            && page->state == State::Reading;
        answers.start(20);
        const bool closed = reading && workspace.closeToolWidget(sheet);
        answers.stop();
        const bool kept = !traced.isNull();
        toTestBarrier::open("trace.reading");
        const bool read = kept && waitUntil([&] { return !traced || page->state == State::Ready; }, 60) && traced;
        m_answersOwn = false;
        step("SQL Trace asks at a close during the read about work begun after a failed Stop",
             deferred && reading && asked == 1 && !closed && kept && read && sheet->LockedConnection && sheet->commitAct->isEnabled(),
             QString("first close deferred %1, unconfirmed %2, work begun %3, held before the look for a transaction %4, questions %5, "
                     "close returned %6, tab kept %7, read %8")
             .arg(deferred).arg(unconfirmed).arg(worked).arg(reading).arg(asked).arg(closed).arg(kept).arg(read));
        if (traced)
            sheet->editor()->setModified(false);
        return finish();
    }

    if (scenario == "long")
    {
        // A capture of more than 32 MB: one cursor read a row at a time,
        // about 125 bytes of records for each row. It leaves a file of that
        // size in the server's trace folder, so only this scenario makes one.
        const int rows = 600000;
        sheet->editor()->setText(QString("declare cursor c is select level from dual connect by level <= %1; n number; "
                                         "begin open c; loop fetch c into n; exit when c%notfound; end loop; close c; end;").arg(rows));
        sheet->editor()->selectAll();
        QMetaObject::invokeMethod(sheet, "slotExecute");
        const bool ran = waitRan(sheet, 240);
        sheet->editor()->setModified(false);
        page->pageAction->trigger();
        page->bannerStop->click();
        QElapsedTimer reading;
        reading.start();
        const bool stopped = waitUntil([&] { return page->state == State::Ready; }, 600);
        qint64 fetches = 0, lines = 0;
        for (const auto &s : page->report.statements)
        {
            lines = std::max(lines, s.lastLine);
            if (s.sql.contains(QString::number(rows)) && s.depth == 1)
                fetches += s.calls[toSqlTrace::Fetch].count;
        }
        step("SQL Trace reads a capture of more than 32 MB whole", ran && stopped && page->reportPane->isVisible()
             && !page->report.partial() && fetches >= rows,
             QString("%1 fetches of the inner cursor counted for %2 rows, %3 lines, read in %4 s; %5")
             .arg(fetches).arg(rows).arg(lines).arg(reading.elapsed() / 1000).arg(page->reportPane->isVisible() ? page->summary->text() : page->status->text()));
        return finish();
    }

    if (scenario == "loop")
    {
        // A cursor the session keeps is run again without its SQL in the
        // trace, and SQL the session does not keep is given to the server
        // anew. Either way a statement is one line with its runs and its
        // parses: one run in a loop, and each of more statements than the
        // session keeps.
        const int times = 100000, kinds = 120, rounds = 6;
        sheet->editor()->setText(QString(
            "declare n number; begin "
            "for i in 1 .. %1 loop execute immediate 'select /* tora_trace_loop */ count(*) from dual' into n; end loop; "
            "for i in 1 .. %1 loop select count(*) into n from dual where 'tora_trace_static' is not null; end loop; "
            "for r in 1 .. %3 loop for i in 1 .. %2 loop "
            "execute immediate 'select /* tora_trace_kind_' || i || '_ */ count(*) from dual' into n; end loop; end loop; end;")
            .arg(times).arg(kinds).arg(rounds));
        sheet->editor()->selectAll();
        QMetaObject::invokeMethod(sheet, "slotExecute");
        const bool ran = waitRan(sheet, 300);
        sheet->editor()->setModified(false);
        page->pageAction->trigger();
        page->bannerStop->click();
        const bool stopped = waitUntil([&] { return page->state == State::Ready; }, 600);
        const auto runs = [&](const QString &mark, toSqlTrace::Phase phase = toSqlTrace::Execute) {
            QList<qint64> counts;
            for (const auto &s : page->report.statements)
                if (s.depth == 1 && s.sql.contains(mark))
                    counts << s.calls[phase].count;
            return counts;
        };
        int nameless = 0, wrong = 0, lines = 0;
        for (const auto &s : page->report.statements)
            nameless += s.sql.isEmpty();
        for (int kind = 1; kind <= kinds; ++kind)
        {
            const QString mark = QString("tora_trace_kind_%1_").arg(kind);
            lines += runs(mark).size();
            wrong += runs(mark) != QList<qint64>{rounds} || runs(mark, toSqlTrace::Parse) != QList<qint64>{rounds};
        }
        const QList<qint64> dynamic = runs("tora_trace_loop"), fixed = runs("'tora_trace_static'");
        const auto said = [](const QList<qint64> &counts) {
            QStringList words;
            for (qint64 count : counts)
                words << QString::number(count);
            return QString("%1 lines [%2]").arg(counts.size()).arg(words.mid(0, 5).join(", "));
        };
        step("SQL Trace lists a statement run in a loop once, with its SQL and its count",
             ran && stopped && page->reportPane->isVisible() && !page->report.partial()
             && dynamic == QList<qint64>{times} && fixed == QList<qint64>{times} && !wrong && !nameless,
             QString("dynamic SQL %1 with parses %2, static SQL %3 with parses %4, of %5 other statements %6 without one line of "
                     "%7 runs and %7 parses (%8 lines), %9 lines without SQL, %10 statements; %11")
             .arg(said(dynamic), said(runs("tora_trace_loop", toSqlTrace::Parse)), said(fixed), said(runs("'tora_trace_static'", toSqlTrace::Parse)))
             .arg(kinds).arg(wrong).arg(rounds).arg(lines).arg(nameless).arg(page->report.statements.size())
             .arg(page->reportPane->isVisible() ? page->summary->text() : page->status->text()));
        return finish();
    }

    if (scenario == "plans")
    {
        // The same SQL with another plan: its index goes out of the
        // optimizer's sight between the runs. One SQL ID, a line for each
        // plan, each with its own runs.
        const QString table = "TORA_SMOKE_TRACE_PLAN";
        otherSession("drop table " + table + " purge");
        otherSession("create table " + table + " (id number, pad varchar2(20))");
        otherSession("insert into " + table + " select level, 'x' from dual connect by level <= 1000");
        otherSession("create unique index " + table + "_I on " + table + " (id)");
        const QString sql = "select /* tora_trace_plan */ count(pad) from " + table + " where id = 7";
        const auto run = [&](int times) {
            bool all = true;
            for (int i = 0; i < times; ++i)
                all = execute(sheet, sql) && all;
            return all;
        };
        const bool first = run(2);
        otherSession("alter index " + table + "_I invisible");
        const bool second = run(3);
        page->pageAction->trigger();
        page->bannerStop->click();
        const bool stopped = waitUntil([&] { return page->state == State::Ready; }, 120);
        QStringList ids, said;
        QList<qint64> plans, counts;
        int told = 0;
        for (int row = 0; row < page->report.statements.size(); ++row)
        {
            const auto &s = page->report.statements.at(row);
            if (s.depth || !s.sql.contains("tora_trace_plan"))
                continue;
            ids << s.sqlId;
            plans << s.plan;
            counts << s.calls[toSqlTrace::Execute].count;
            told += s.plan && page->statements->model()->index(row, 1).data(Qt::ToolTipRole).toString().contains(QString::number(s.plan));
            said << QString("%1 plan %2: %3 runs, %4 parses").arg(s.sqlId).arg(s.plan).arg(counts.last()).arg(s.calls[toSqlTrace::Parse].count);
        }
        std::sort(counts.begin(), counts.end());
        otherSession("drop table " + table + " purge");
        step("SQL Trace lists the same SQL once for each plan it ran with",
             first && second && stopped && page->reportPane->isVisible() && !page->report.partial()
             && ids.size() == 2 && !ids.at(0).isEmpty() && ids.at(0) == ids.at(1) && plans.at(0) && plans.at(1) && plans.at(0) != plans.at(1)
             && counts == QList<qint64>{2, 3} && told == 2,
             QString("%1 lines: %2; plan in the tooltip of %3; %4").arg(ids.size()).arg(said.join(" | ")).arg(told)
             .arg(page->reportPane->isVisible() ? page->summary->text() : page->status->text()));
        return finish();
    }

    if (scenario == "whole")
    {
        // Nothing is missing from these traces: statements that fail, LOB
        // calls, a commit, and a cursor opened before the trace began.
        const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE");
        page->bannerStop->click();
        waitUntil([&] { return page->state == State::Ready; }, 60);
        QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, true));
        const bool before = execute(sheet, "declare n number; begin for i in 1 .. 3 loop execute immediate "
                                           "'select /* tora_trace_before */ 1 from dual' into n; end loop; end;");
        page->start->click();   // from the report to the options
        page->start->click();
        const bool again = waitUntil([&] { return !page->busy(); }, 60) && page->state == State::Recording;
        bool ran = execute(sheet, "declare n number; begin for i in 1 .. 3 loop execute immediate "
                                  "'select /* tora_trace_before */ 1 from dual' into n; end loop; end;");
        execute(sheet, "select /* tora_trace_missing */ 1\n  from tora_no_such_table");
        execute(sheet, "select /* tora_trace_syntax */ 'caf\u00e9'\n  frm dual");
        execute(sheet, "begin execute immediate 'select /* tora_trace_inner */ 1 from tora_no_such_table'; "
                       "exception when others then null; end;");
        ran = ran && execute(sheet, "select /* tora_trace_lob */ to_clob('one') from dual");
        if (!table.isEmpty())
        {
            ran = ran && execute(sheet, "delete from " + table + " where 1 = 0")
                && execute(sheet, "declare id varchar2(128); begin id := dbms_transaction.local_transaction_id(true); end;");
            sheet->commitAct->trigger();
        }
        page->pageAction->trigger();
        page->bannerStop->click();
        const bool stopped = waitUntil([&] { return page->state == State::Ready; }, 60);
        step("SQL Trace report of a whole trace is not partial", before && again && ran && stopped
             && page->reportPane->isVisible() && !page->report.partial(), page->summary->text());
        const auto failed = [page](const QString &mark, const QString &end, int error) {
            for (int i = 0; i < page->report.statements.size(); ++i)
                if (const auto &s = page->report.statements.at(i); s.sql.contains(mark) && s.error)
                    return s.error == error && s.sql.endsWith(end)
                        && page->statements->model()->index(i, 0).data().toString().startsWith(QString("ORA-%1").arg(error, 5, 10, QChar('0')));
            return false;
        };
        step("SQL Trace lists the statements that failed", failed("tora_trace_missing", "from tora_no_such_table", 942)
             && failed("tora_trace_syntax", "frm dual", 923) && failed("tora_trace_inner", "from tora_no_such_table", 942));
        if (const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES"); !folder.isEmpty())
        {
            page->statements->setCurrentIndex(page->statements->model()->index(page->report.statements.size() - 1, 0));
            wait(300);
            m_window->grab().save(folder + "/sqltrace-whole.png");
        }
        const bool lob = std::any_of(page->report.outside.keyBegin(), page->report.outside.keyEnd(),
                                     [](const QString &name) { return name.startsWith("LOB"); });
        step("SQL Trace lists LOB calls outside the statements", lob, QStringList(page->report.outside.keys()).join(", "));
        sheet->editor()->setModified(false);
        return finish();
    }

    if (scenario == "menu" || scenario == "drag")
    {
        // Oracle answers while the event loop of a context menu, or a mouse
        // button that can hold a drag, still uses a widget of this tab.
        toTestBarrier::arm("trace.disable");
        const bool deferred = !workspace.closeToolWidget(sheet)
            && waitUntil([] { return toTestBarrier::reached("trace.disable"); }, 15);
        QPointer<QWidget> view = sheet->editor()->viewport();
        const QPoint at(20, 20), global = view->mapToGlobal(at);
        const auto mouse = [&](Qt::MouseButtons held, QEvent::Type type) {
            qt_handleMouseEvent(m_window->windowHandle(), m_window->mapFromGlobal(global), global, held, Qt::LeftButton, type, Qt::NoModifier, 0);
        };
        bool inUse = false, kept = false;
        const auto used = [&] { return QApplication::activePopupWidget() || QApplication::mouseButtons() != Qt::NoButton; };
        QTimer::singleShot(300, this, [&] {
            inUse = used();
            toTestBarrier::open("trace.disable");
        });
        QTimer::singleShot(2300, this, [&] {
            kept = traced && used();
            if (auto *menu = QApplication::activePopupWidget())
                menu->close();
        });
        if (scenario == "menu")
        {
            QContextMenuEvent event(QContextMenuEvent::Mouse, at, global);
            QCoreApplication::sendEvent(view, &event);
        }
        else
        {
            mouse(Qt::LeftButton, QEvent::MouseButtonPress);
            waitUntil([&] { return kept || !traced; }, 5);
            wait(300);
            mouse(Qt::NoButton, QEvent::MouseButtonRelease);
        }
        step("SQL Trace close waits for the " + scenario, deferred && inUse && kept);
        step("SQL Trace close finishes after the " + scenario,
             waitUntil([&] { return !traced && loan.isNull(); }, 15));
        return finish();
    }

    if (scenario == "commitloss")
    {
        if (!transaction(sheet))
        {
            step("SQL Trace prepare Commit", false);
            return finish();
        }
        bool choseCommit = false;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (!box || !asks(box, "Uncommitted changes"))
                return;
            // Simulate losing the reply to Commit. The real disconnect
            // case covers the provider's handling of a server-ended session.
            page->beforeTraceCall = [held = sheet->LockedConnection] {
                (*held)->setBroken();
                throw QStringLiteral("Commit reply unavailable.");
            };
            choseCommit = answer(box, "Commit");
        });
        timer.start(30);
        workspace.closeToolWidget(sheet);
        const bool settled = waitUntil([&] { return !traced || (page->state == State::Ready && loan.isNull()); }, 30);
        timer.stop();
        step("SQL Trace lost Commit reports an unknown outcome",
             settled && traced && choseCommit && page->status->text().contains("outcome is unknown")
             && !page->status->text().contains("uncommitted work in it was lost"));
        return finish();
    }
    // the statement of the tab itself has not come back
    const bool own = scenario == "statement" || scenario == "exitstatement";
    const bool tabOnly = starting || scenario == "clob" || scenario == "statement";
    const bool disconnect = scenario == "disconnect";
    const bool slowExit = scenario == "exitbusy" || scenario == "exitstatement";
    const bool dirtyExit = scenario == "exitwork";
    const bool stalled = tabOnly || disconnect || slowExit;
    if (!stalled && !dirtyExit && scenario != "exit")
    {
        step("SQL Trace known close scenario", false);
        return finish();
    }
    if (dirtyExit)
    {
        const bool working = transaction(sheet);
        step("SQL Trace uncommitted work before Exit", working);
        if (!working)
            return finish();
    }
    if (starting && !sleeping())
        return finish();
    if (own)
    {
        const bool working = transaction(sheet);
        sheet->editor()->setText("begin dbms_session.sleep(20); end;");
        sheet->editor()->selectAll();
        QMetaObject::invokeMethod(sheet, "slotExecute");
        sheet->editor()->setModified(false);
        if (!sleeping())
            return finish();
        int asked = 0;
        QTimer cancel;
        connect(&cancel, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
            if (box && box->isVisible() && asks(box, "End traced session?"))
                asked += answer(box, "Cancel");
        });
        cancel.start(30);
        const bool kept = !workspace.closeToolWidget(sheet) && traced;
        cancel.stop();
        step("SQL Trace Cancel leaves the running statement alone", working && kept && asked == 1
             && sheet->working() && page->state == State::Recording && !loan.isNull());
        if (!kept)
            return finish();
    }
    else if (stalled && !starting)
    {
        const bool result = execute(sheet, "select to_clob('one') from dual") && sheet->Result->model()
            && sheet->Result->model()->rowCount() == 1
            && sheet->Result->model()->columnCount() > 1
            && sheet->Result->model()->getRawData().first().at(1).isComplexType();
        step("SQL Trace temporary CLOB in grid", result);
        if (!result)
            return finish();
        page->pageAction->trigger();
        delay(slowExit ? 13 : disconnect ? 8 : 5);
        page->bannerStop->click();
        if (!sleeping())
            return finish();
        m_window->statusBar()->clearMessage();
        QMetaObject::invokeMethod(sheet, "slotReexecute");
        const bool explained = waitUntil([&] {
            return m_window->statusBar()->currentMessage().contains("SQL Trace is using this session");
        }, 1);
        step("SQL Trace explains blocked Re-execute", explained && !returned->load());
    }
    int prompts = 0;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(toQuestion::open());
        if (!box || !box->isVisible())
            return;
        if (stalled && asks(box, "End traced session?"))
            prompts += answer(box, "End session");
        else if (dirtyExit && asks(box, "Uncommitted changes"))
            prompts += answer(box, "Rollback");
        else
            box->reject();
    });
    timer.start(30);
    QElapsedTimer spent;
    spent.start();
    // The longest time the interface answered nothing meanwhile: a timer
    // goes on in a question's own loop, and stands still in a wait.
    QElapsedTimer beat;
    qint64 pause = 0;
    QTimer pulse;
    connect(&pulse, &QTimer::timeout, this, [&] { pause = std::max(pause, beat.restart()); });
    beat.start();
    pulse.start(10);
    // The close waits for no call of Oracle's. What it may wait for has an
    // end of its own: a connection that closes gives its sessions three
    // seconds to come back, and Stop gives the tab's own statement one
    // second, then the server the time to act on the break.
    const qint64 limit = 500 + (disconnect || slowExit ? 3000 : 0) + (own ? 5000 : 0);
    const auto paused = [&] {
        pulse.stop();
        pause = std::max(pause, beat.elapsed());
        return QString("%1 ms, the interface silent for %2 ms at most, %3 allowed").arg(spent.elapsed()).arg(pause).arg(limit);
    };
    if (tabOnly || disconnect)
    {
        bool closed = false;
        if (disconnect)
            QMetaObject::invokeMethod(m_window, "delCurrentConnection", Q_RETURN_ARG(bool, closed));
        else
            closed = workspace.closeToolWidget(sheet);
        timer.stop();
        const QString took = paused();
        step("SQL Trace " + scenario + " returns during Oracle wait",
             closed && !traced && prompts == 1 && !returned->load() && !loan.isNull() && pause <= limit,
             took);
        const bool released = waitUntil([&] { return loan.isNull() && (!disconnect || !database); }, 30);
        step("SQL Trace " + scenario + " drains the worker and session", released && (own || returned->load()));
        if (own)
            serverEnded();
        return finish();
    }

    // A normal deferred close explicitly asks the user to retry Exit.
    // A forced close instead lets the main window watch outstanding work.
    const bool immediate = m_window->close();
    const QString took = paused();
    if (slowExit)
        step("SQL Trace Exit stays responsive during Oracle wait",
             !immediate && !traced && prompts == 1 && !returned->load() && !loan.isNull() && pause <= limit,
             took);
    else
    {
        const bool gone = waitUntil([&] { return !traced; }, 40);
        step("SQL Trace first Exit finishes the tab " + scenario,
             !immediate && gone && prompts == int(dirtyExit));
        if (!gone)
            return finish();
    }
    timer.stop();
    auto waiting = std::make_shared<bool>(false);
    auto *watch = new QTimer(this);
    connect(watch, &QTimer::timeout, this, [returned, waiting] {
        for (auto *window : QApplication::topLevelWidgets())
            if (!returned->load() && window->isVisible() && window->objectName() == "exitWaitQuestion")
                *waiting = true;
    });
    watch->start(100);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this, database, loan, returned, waiting, slowExit, own] {
        if (slowExit && !own)
            step("SQL Trace Exit showed the waiting question before Oracle returned", *waiting && returned->load());
        step("SQL Trace aboutToQuit after session release", !database && loan.isNull());
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        if (m_failed)
            leave(1);
    });
    QTimer::singleShot(45000, this, [this] {
        step("SQL Trace Exit completed", false);
        leave(1);
    });
    if (!slowExit)
        QTimer::singleShot(0, m_window, &QWidget::close);
}
