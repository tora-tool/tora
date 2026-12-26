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
#include <QToolButton>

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
            if (box->windowTitle() == "End traced session?")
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
        const bool closed = workspace.closeToolWidget(sheet);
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


    // Hold the worker at the database boundary until AFTER the tab
    // disappears. Neither path may touch its loan in the GUI thread.
    for (bool read : {false, true})
    {
        const QString point = read ? "trace.read" : "trace.disable";
        if (!start(point))
            return;
        const QWeakPointer<toConnectionSubLoan> pending = sheet->LockedConnection;
        QPointer<toWorksheet> tab = sheet;
        toTestBarrier::arm(point);
        page->bannerStop->click();
        const bool waiting = waitUntil([&] { return toTestBarrier::reached(point); }, 15);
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


    if (!start("disconnect"))
        return;
    const QWeakPointer<toConnectionSubLoan> lost = sheet->LockedConnection;
    (*sheet->LockedConnection)->setBroken();
    const bool removed = waitUntil([&] { return page->state == State::Ready && lost.isNull(); }, 15);
    step("SQL Trace simulated disconnect retires broken loan and reports unconfirmed Stop",
         removed && page->status->text().contains("Stop unconfirmed") && !sheet->LockedConnection
         && !page->bannerStop->isVisible() && !page->stop->isEnabled());
    if (!removed || !start("close after disconnect"))
        return;
    QPointer<toWorksheet> tab = sheet;
    const QWeakPointer<toConnectionSubLoan> last = sheet->LockedConnection;
    toTestBarrier::arm("trace.read");
    const bool deferred = !toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    const bool closed = waitUntil([&] { return (!tab && last.isNull()) || toTestBarrier::reached("trace.read"); }, 45)
        && !tab && last.isNull();
    toTestBarrier::open("trace.read");
    step("SQL Trace close waits for Stop, closes the tab and releases its session", deferred && closed);
}
