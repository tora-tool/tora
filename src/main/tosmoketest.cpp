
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

#include "main/tosmoketest.h"

#include "assistant/toassistantgui.h"
#include "core/toconnection.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionregistry.h"
#include "core/tooracleconst.h"
#include "core/totool.h"
#include "editor/toworksheettext.h"
#include "main/tomessage.h"
#include "tools/tobrowser.h"
#include "tools/toworksheet.h"
#include "widgets/toworkspace.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableView>

#include <cstdio>
#include <cstdlib>

namespace
{
    QString fromEnvironment(const char *own, const char *shared)
    {
        const QByteArray value = qgetenv(own);
        return QString::fromLocal8Bit(value.isEmpty() ? qgetenv(shared) : value);
    }
}

toSmokeTest::toSmokeTest(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
}

void toSmokeTest::step(const QString &what, bool ok, const QString &detail)
{
    ++m_steps;
    if (!ok)
        ++m_failed;
    printf("%s  %s%s\n", ok ? "ok  " : "FAIL", qPrintable(what), detail.isEmpty() ? "" : qPrintable("  - " + detail.simplified().left(300)));
    fflush(stdout);
}

void toSmokeTest::wait(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

// A dialog runs a loop of its own, inside whatever the test is waiting in:
// so dialogs are seen to from a timer, which goes on in that loop. One that
// asks or tells something is noted against the step under way and backed
// out of.
void toSmokeTest::watch()
{
    QWidget *dialog = QApplication::activeModalWidget();
    if (!dialog || dialog->property("smokeSeen").toBool())
        return;
    dialog->setProperty("smokeSeen", true);
    QString says = dialog->windowTitle();
    if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
        says += ": " + box->text();
    if (says.contains("exception", Qt::CaseInsensitive))
    {
        m_thrown = true;
        step(m_doing + ": TOra threw", false, says);
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        std::_Exit(1);
    }
    // the offer to build the local index of a database seen for the first time is TOra's way
    if (says.contains("index", Qt::CaseInsensitive) && m_doing == "connect")
        step("connect: the local index is offered", true, says);
    // a tool that needs tables of its own asks before it makes them; the test says no
    else if (says.contains("tables doesn't exist", Qt::CaseInsensitive) || says.contains("table doesn't exist", Qt::CaseInsensitive))
        step(m_doing + ": asks to create its tables (answered no)", true, says);
    else
        step(m_doing + ": a dialog opened", false, says);
    if (QDialog *asked = qobject_cast<QDialog*>(dialog))
        asked->reject();
    else
        dialog->close();
}

bool toSmokeTest::look(const QString &after)
{
    m_doing = after;
    watch();
    if (m_thrown)
        return false;
    // TOra's window of warnings
    for (QWidget *top : QApplication::topLevelWidgets())
        if (toMessage *message = qobject_cast<toMessage*>(top))
            if (message->isVisible())
            {
                step(after + ": a warning", false, message->Message->text());
                message->Message->clear();
                message->hide();
            }
    return true;
}

// Choose an action of the tool as the user would, by what it says
bool toSmokeTest::trigger(toToolWidget *tool, const QString &text)
{
    for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, tool))
        if (found.described.text.compare(text, Qt::CaseInsensitive) == 0 || found.described.tooltip.compare(text, Qt::CaseInsensitive) == 0)
        {
            if (!found.action->isEnabled())
                return false;
            found.action->trigger();
            return true;
        }
    return false;
}

bool toSmokeTest::waitForRows(toToolWidget *tool, int seconds, QStringList *firstRow)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < seconds * 1000)
    {
        wait(250);
        if (QApplication::activeModalWidget())
            return false;
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(tool, 5);
        if (grid.problem.isEmpty() && !grid.rows.isEmpty())
        {
            if (firstRow)
                *firstRow = grid.rows.first();
            return true;
        }
    }
    return false;
}

void toSmokeTest::run()
{
    const QString user = fromEnvironment("TORA_SMOKE_USER", "OUAF_ORA_USER");
    const QString password = fromEnvironment("TORA_SMOKE_PASS", "OUAF_ORA_PASS");
    QString dsn = fromEnvironment("TORA_SMOKE_DSN", "OUAF_ORA_DSN");
    if (user.isEmpty() || password.isEmpty() || dsn.isEmpty())
    {
        printf("FAIL  no login: set TORA_SMOKE_USER, TORA_SMOKE_PASS and TORA_SMOKE_DSN (host:port/service), or the OUAF_ORA_ ones\n");
        std::_Exit(2);
    }
    if (!dsn.startsWith("//"))
        dsn.prepend("//");
    printf("smoke test as %s on %s\n", qPrintable(user), qPrintable(dsn));
    fflush(stdout);

    QTimer *watcher = new QTimer(this);
    connect(watcher, &QTimer::timeout, this, &toSmokeTest::watch);
    watcher->start(300);
    m_doing = "connect";

    // ---- connect, as the New Connection dialog does for the Instant Client
    try
    {
        const toConnectionOptions options(QString::fromLatin1(ORACLE_PROVIDER), QString(), dsn, user, password, QString(), QString(), 0, QSet<QString>());
        m_connection = new toConnection(options);
        toConnectionRegistrySing::Instance().addConnection(m_connection);
        step("connect", true, m_connection->version());
    }
    catch (const QString &problem)
    {
        step("connect", false, problem);
    }
    catch (...)
    {
        step("connect", false, "an exception");
    }
    if (!m_connection)
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        std::_Exit(1);
    }
    wait(1500);
    bool alive = look("connect");

    // ---- every tool that has a menu entry and takes this connection
    toWorksheet *sheet = nullptr;
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!alive)
            break;
        if (!tool->menuItem() || !tool->canHandle(*m_connection) || !tool->offered())
            continue;
        const QString name = QString::fromLatin1(tool->menuItem());
        m_doing = "open " + name;
        const qsizetype before = toWorkSpaceSingle::Instance().toolWindowList().size();
        QString problem;
        try
        {
            tool->createWindow();
        }
        catch (const QString &thrown)
        {
            problem = thrown;
        }
        catch (...)
        {
            problem = "an exception";
        }
        wait(2000);
        const QList<toToolWidget*> windows = toWorkSpaceSingle::Instance().toolWindowList();
        // a tool may be a panel at the side and not a window: no window is no failure
        step("open " + name, problem.isEmpty(), problem.isEmpty() && windows.size() == before ? QString("no window: a panel, or it was open") : problem);
        alive = look("open " + name);
        for (toToolWidget *window : windows)
        {
            if (toWorksheet *found = qobject_cast<toWorksheet*>(window))
                sheet = found;
            if (toBrowser *found = qobject_cast<toBrowser*>(window))
                browser = found;
        }
    }

    // ---- a query in the SQL Editor, and its plan
    if (alive && sheet)
    {
        m_doing = "SQL Editor";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(500);
        sheet->editor()->setText("select sysdate, user from dual");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(1000);
        QStringList row;
        const bool triggered = trigger(sheet, "Execute current statement");
        const bool rows = triggered && waitForRows(sheet, 20, &row);
        const toAssistantContext::Grid seen = toAssistantGui::readGrid(sheet, 5);
        step("SQL Editor: execute a query", rows, !triggered ? QString("the action \"Execute current statement\" was not found or is disabled")
             : rows ? row.join(" | ") : QString("no row came (%1)").arg(seen.problem.isEmpty() ? QString("the grid has %1 rows").arg(seen.rows.size()) : seen.problem));
        alive = look("execute a query");
        if (alive)
        {
            const bool explained = trigger(sheet, "Explain plan of current statement") || trigger(sheet, "Explain plan");
            wait(3000);
            alive = look("explain plan");
            const toAssistantContext::Grid plan = toAssistantGui::readGrid(sheet, 20);
            QString text;
            for (const QStringList &line : plan.rows)
                text += line.join(" ") + " / ";
            step("SQL Editor: explain plan", explained && text.contains("SELECT STATEMENT", Qt::CaseInsensitive),
                 !explained ? QString("the action was not found or is disabled") : text.isEmpty() ? QString("the plan is empty") : text);
        }
    }
    else if (alive)
        step("SQL Editor: execute a query", false, "no SQL Editor window was opened");

    // ---- the Schema Browser: the list of tables, one table, its data
    if (alive && browser)
    {
        m_doing = "Schema Browser";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        const bool listed = waitForRows(browser, 30);
        step("Schema Browser: the list of tables", listed, listed ? QString() : QString("no table was listed in 30 seconds"));
        alive = look("the list of tables");
        if (alive && listed)
        {
            // the list is the first visible table view with rows; choose its first row
            QTableView *list = nullptr;
            for (QTableView *view : browser->findChildren<QTableView*>())
                if (view->isVisible() && view->model() && view->model()->rowCount() > 0 && !list)
                    list = view;
            if (list)
            {
                list->setCurrentIndex(list->model()->index(0, 1));
                list->selectRow(0);
                wait(3000);
                alive = look("choose a table");
                step("Schema Browser: choose a table", alive, list->model()->index(0, 1).data().toString());
                // its Data tab
                bool shown = false;
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count() && !shown; ++i)
                        if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                        {
                            tabs->setCurrentIndex(i);
                            shown = true;
                        }
                wait(4000);
                if (alive)
                    alive = look("the Data tab");
                step("Schema Browser: the Data tab", shown && alive, shown ? QString() : QString("no tab named Data"));
            }
            else
                step("Schema Browser: choose a table", false, "no list of tables shows");
        }
    }
    else if (alive)
        step("Schema Browser: the list of tables", false, "no Schema Browser window was opened");

    printf("%d of %d steps failed\n", m_failed, m_steps);
    fflush(stdout);
    // without the questions of a program that is closed with work open
    std::_Exit(m_failed ? 1 : 0);
}
