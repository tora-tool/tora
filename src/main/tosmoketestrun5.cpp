// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "main/tosmoketestparts.h"
#include "core/toresultstore.h"
#include "widgets/todatabasesetting.h"
#include "widgets/toresultmodel.h"

#include <QtCore/QLocale>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlQuery>

namespace
{
    // The line under a whole result: "N rows"; Flow adds the time and that
    // every row is in ("N rows · 0:00.01 · all rows read"). The count is
    // the same in every look.
    bool wholeLine(const QString &line, const QString &rows)
    {
        if (line == rows)
            return true;
        return toLook::theme() == toLook::Theme::Flow && line.startsWith(rows + QStringLiteral(" · "))
               && line.endsWith(QStringLiteral(" · all rows read"));
    }
}

void toSmokeTest::runPart5()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    // Preferences, Database: the limits for result rows are saved as the
    // store reads them; a total below the space for one result is raised to
    // it and said, a value out of range is pulled into it
    if (m_pg)
    {
        m_doing = "Preferences: result rows";
        auto &conf = toConfigurationNewSingle::Instance();
        using D = ToConfiguration::Database;
        const D::OptionTypeEnum keys[] = {D::ResultMemoryInt, D::ResultDiskInt, D::AllResultsDiskInt, D::ResultReserveInt};
        QVariant before[4];
        for (int i = 0; i < 4; ++i)
            before[i] = conf.option(keys[i]);
        conf.setOption(D::ResultMemoryInt, 100000);     // as a hand-edited file might hold
        QString said, values;
        bool limitsRight = false;
        {
            toDatabaseSetting page;
            QSpinBox *memory = page.findChild<QSpinBox*>("ResultMemoryInt");
            QSpinBox *one = page.findChild<QSpinBox*>("ResultDiskInt");
            QSpinBox *all = page.findChild<QSpinBox*>("AllResultsDiskInt");
            QSpinBox *reserve = page.findChild<QSpinBox*>("ResultReserveInt");
            if (memory && one && all && reserve)
            {
                const int memoryShown = memory->value();
                one->setValue(2048);
                all->setValue(1024);
                reserve->setValue(0);
                m_answersOwn = true;
                QTimer answer;
                connect(&answer, &QTimer::timeout, this, [&]()
                {
                    QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                    if (!box || !said.isEmpty() || !box->text().contains("all results"))
                        return;
                    said = box->text();
                    if (!box->buttons().isEmpty())
                        box->buttons().first()->click();
                });
                answer.start(100);
                page.saveSetting();
                answer.stop();
                m_answersOwn = false;
                const toResultStore::Limits limits = toResultStore::fromSettings();
                limitsRight = memoryShown == D::ResultMemoryMax && all->value() == 2048
                              && limits.memory == qint64(D::ResultMemoryMax) << 20 && limits.result == 2048LL << 20
                              && limits.total == 2048LL << 20 && limits.reserve == 0;
                values = QString("memory shown %1 MiB; read as memory %2, one %3, all %4, reserve %5 MiB; all on the page %6")
                         .arg(memoryShown).arg(limits.memory >> 20).arg(limits.result >> 20).arg(limits.total >> 20)
                         .arg(limits.reserve >> 20).arg(all->value());
            }
            else
                values = "the four fields are not on the page";
        }
        for (int i = 0; i < 4; ++i)
            conf.setOption(keys[i], before[i]);
        toResultStore::setTotal(toResultStore::fromSettings().total);
        step("Preferences: the limits for result rows are saved and kept in range",
             limitsRight && said.contains("2048 MiB"),
             values + "; " + (said.isEmpty() ? QString("NOTHING SAID about the total") : said));
    }

    // PostgreSQL: a grid left on its first page holds no transaction. Its
    // rows are read to the end in the background and kept by TOra, in
    // memory for a small result and on disk past 16 MiB, so another
    // session can change the table at once, and the grid still scrolls to
    // its last row unchanged.
    if (alive && sheet && m_pg)
    {
        m_doing = "SQL Editor: a PostgreSQL result is read to its end in the background";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        const QString t = "public.tora_smoke_kept";
        QStringList wrong;
        otherSession("drop table if exists " + t);
        otherSession("create table " + t + " (id int, txt text)");
        // 256 characters a row: 200,000 rows are some 50 MiB
        otherSession("insert into " + t + " select g, repeat(md5(g::text), 8) from generate_series(1, 200000) g");
        const auto grid = [&]() -> toResultTableView *
        {
            for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
                if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                    return view;
            return nullptr;
        };
        // what the server says the sessions reading the table do
        const QString busy = "select count(*) from pg_stat_activity where pid <> pg_backend_pid() and query like '%from " + t
                             + " where id <=%' and state <> 'idle'";
        for (const int rows : {2000, 200000})
        {
            const QString sql = QString("select id, txt from %1 where id <= %2 order by id").arg(t).arg(rows);
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            QStringList first;
            if (!trigger(sheet, "Execute current statement") || !waitForRows(sheet, 30, &first))
            {
                wrong << QString("%1 rows: no rows shown").arg(rows);
                continue;
            }
            // the fetch ends on its own, with the grid on its first page
            const bool ended = waitUntil([&] { return otherSession(busy) == "0"; }, 60);
            toResultTableView *view = grid();
            const int shown = view && view->model() ? view->model()->rowCount() : -1;
            if (!ended)
                wrong << QString("%1 rows: the session reading them is still %2").arg(rows)
                         .arg(otherSession("select string_agg(state, ',') from pg_stat_activity where pid <> pg_backend_pid() and query like '%from "
                                           + t + " where id <=%'"));
            if (shown <= 0 || shown >= rows)
                wrong << QString("%1 rows: the grid holds %2 rows, not its first page").arg(rows).arg(shown);
            // the line under the rows says the result is whole and how much is shown
            const auto lineSays = [&](const QString &want)
            {
                waitUntil([&] { toResultTableView *v = grid(); return v && wholeLine(v->fetchLineText(), want); }, 10);
                toResultTableView *v = grid();
                const QString line = v ? v->fetchLineText() : QString();
                if (!wholeLine(line, want))
                    wrong << QString("%1 rows: the line under the result says \"%2\", not \"%3\"").arg(rows).arg(line, want);
            };
            lineSays(QString("%1 rows; %2 shown").arg(QLocale().toString(rows), QLocale().toString(shown)));
            // the statement is over though the grid has not read every row:
            // nothing is left to stop
            for (QAction *action : sheet->findChildren<QAction*>())
                if (action->text() == "Stop execution" && action->isEnabled())
                    wrong << QString("%1 rows: Stop is still enabled with the reading over").arg(rows);
            // another session changes the table, and does not wait
            QElapsedTimer altered;
            altered.start();
            const QString alter = otherSession("do $$ begin perform set_config('lock_timeout', '5s', true); "
                                               "execute 'alter table " + t + " add column extra int'; end $$");
            if (alter.startsWith("error") || altered.elapsed() > 4000)
                wrong << QString("%1 rows: ALTER TABLE from another session took %2 ms: %3").arg(rows).arg(altered.elapsed()).arg(alter.left(150));
            otherSession("alter table " + t + " drop column if exists extra");
            // Read All takes the rest from what TOra kept
            view = grid();
            if (view && view->model())
                view->model()->readAll();
            waitUntil([&] { toResultTableView *v = grid(); return v && v->model() && v->model()->rowCount() >= rows; }, 60);
            view = grid();
            const int all = view && view->model() ? view->model()->rowCount() : -1;
            const QString last = all > 0 ? view->model()->index(all - 1, 1).data().toString() : QString();
            if (all != rows || last != QString::number(rows))
                wrong << QString("%1 rows: the grid read to its end holds %2 rows, the last with id %3").arg(rows).arg(all).arg(last);
            lineSays(QString("%1 rows").arg(QLocale().toString(rows)));
            if (sheet->hasTransaction())
                wrong << QString("%1 rows: the worksheet says a transaction is open").arg(rows);
        }
        // one row is "1 row"
        {
            sheet->editor()->setText("select 1 as one;");
            sheet->editor()->setCursorPosition(0, 2);
            trigger(sheet, "Execute current statement");
            waitForRows(sheet, 20, nullptr);
            waitUntil([&] { toResultTableView *v = grid(); return v && wholeLine(v->fetchLineText(), "1 row"); }, 10);
            toResultTableView *v = grid();
            if (!v || !wholeLine(v->fetchLineText(), "1 row"))
                wrong << QString("one row: the line says \"%1\"").arg(v ? v->fetchLineText() : QString());
            sheet->editor()->setModified(false);
        }
        step("SQL Editor (PostgreSQL): a result's rows are read to the end in the background; no transaction waits for the grid",
             wrong.isEmpty(), wrong.join(" | "));

        // Stop while the rows still come: the line says how many were
        // received, and the session is left with nothing running
        {
            m_doing = "SQL Editor: Stop while a PostgreSQL result is read in the background";
            wrong.clear();
            // rows the server makes slowly, so that the reading is still on when Stop comes
            sheet->editor()->setText("select g, md5(g::text) as m from generate_series(1, 100000) g, lateral (select pg_sleep(0.0002 + 0 * g)) s");
            sheet->editor()->setCursorPosition(0, 3);
            QCoreApplication::processEvents();
            const QString slowBusy = "select count(*) from pg_stat_activity where pid <> pg_backend_pid() "
                                     "and query like '%generate_series(1, 100000) g, lateral%' and state <> 'idle'";
            // (pg_sleep refers to g so that it is run for each row, not once)
            QString reading;
            if (!trigger(sheet, "Execute current statement") || !waitForRows(sheet, 30))
                wrong << "no rows shown";
            else
            {
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().contains("still reading"); }, 20);
                reading = grid() ? grid()->fetchLineText() : QString();
                if (!reading.contains("still reading"))
                    wrong << QString("while the rows come the line says \"%1\"").arg(reading);
                trigger(sheet, "Stop execution");
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith("Stopped: "); }, 20);
                const QString stopped = grid() ? grid()->fetchLineText() : QString();
                if (!stopped.startsWith("Stopped: ") || !stopped.contains("rows received; not complete"))
                    wrong << QString("after Stop the line says \"%1\"").arg(stopped);
                if (!waitUntil([&] { return otherSession(slowBusy) == "0"; }, 20))
                    wrong << "after Stop the session still runs the statement";
                if (sheet->hasTransaction())
                    wrong << "after Stop the worksheet says a transaction is open";
                reading += " | then: " + stopped;
                // the rows received before the Stop can be read to the last
                toResultTableView *view = grid();
                auto *model = view ? qobject_cast<toResultModel*>(view->model()) : nullptr;
                const qint64 received = model ? model->fetchInfo().received : -1;
                if (model && received > model->rowCount())
                {
                    model->readAll();
                    waitUntil([&] { toResultTableView *v = grid(); return v && v->model() && v->model()->rowCount() >= received; }, 30);
                }
                view = grid();
                const int all = view && view->model() ? view->model()->rowCount() : -1;
                const QString last = all > 0 ? view->model()->index(all - 1, 1).data().toString() : QString();
                if (received <= 0 || all != received || last != QString::number(received))
                    wrong << QString("of %1 rows received before Stop the grid reads %2, the last %3").arg(received).arg(all).arg(last);
                else
                    reading += QString(" | all %1 read after Stop").arg(received);
            }
            step("SQL Editor (PostgreSQL): Stop while the rows are read in the background ends the statement and says how many rows came",
                 wrong.isEmpty(), wrong.isEmpty() ? reading : wrong.join(" | "));
        }

        // At the limit for one result a query that only read is stopped;
        // the rows it kept can still be read to the last
        {
            m_doing = "SQL Editor: a PostgreSQL result meets the limit for one result";
            wrong.clear();
            qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
            sheet->editor()->setText(QString("select id, txt from %1 order by id").arg(t));
            sheet->editor()->setCursorPosition(0, 3);
            QCoreApplication::processEvents();
            QString line;
            qint64 received = -1;
            if (!trigger(sheet, "Execute current statement") || !waitForRows(sheet, 30))
                wrong << "no rows shown";
            else
            {
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith("Stopped at "); }, 60);
                toResultTableView *view = grid();
                line = view ? view->fetchLineText() : QString();
                if (!line.startsWith("Stopped at ") || !line.contains("Disk space for one result") || !line.contains("undone"))
                    wrong << QString("the line says \"%1\"").arg(line);
                if (auto *model = view ? qobject_cast<toResultModel*>(view->model()) : nullptr)
                    received = model->fetchInfo().received;
                if (received <= 0 || received >= 200000)
                    wrong << QString("%1 rows received").arg(received);
                else if (!line.contains(QLocale().toString(received) + " rows received"))
                    wrong << QString("the line does not name the %1 rows kept").arg(received);
                // the rows after those shown are kept, not lost
                const QString status = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                // a short summary there; the whole story stays on the line
                if (status != QString("Stopped · %1 received · Result incomplete").arg(Utils::toRows(received)))
                    wrong << QString("the status line says \"%1\"").arg(status.left(200));
                if (!waitUntil([&] { return otherSession(busy.section(" where id <=", 0, 0) + " order by id%' and state <> 'idle'") == "0"; }, 20))
                    wrong << "the session still runs the statement";
                if (sheet->hasTransaction())
                    wrong << "the worksheet says a transaction is open";
                if (view && view->model() && received > 0)
                {
                    view->model()->readAll();
                    waitUntil([&] { toResultTableView *v = grid(); return v && v->model() && v->model()->rowCount() >= received; }, 60);
                    view = grid();
                    const int all = view && view->model() ? view->model()->rowCount() : -1;
                    const QString last = all > 0 ? view->model()->index(all - 1, 1).data().toString() : QString();
                    if (all != received || last != QString::number(received))
                        wrong << QString("of %1 rows received the grid reads %2, the last with id %3").arg(received).arg(all).arg(last);
                }
            }
            qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
            step("SQL Editor (PostgreSQL): a query that meets the limit for one result is stopped, and the rows it kept can be read",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("%L1 rows kept; %2").arg(received).arg(line) : wrong.join(" | "));
        }

        // A statement that may have written is never canceled at a limit
        // without the user: the reading pauses, and the line offers Read
        // Remaining Rows and Cancel and Undo. Its text (INSERT ... RETURNING),
        // its transaction id (a SELECT that calls a function that inserts)
        // and earlier work in the transaction each count as a write; what is
        // undone or kept is read in the worksheet's own session.
        {
            m_doing = "SQL Editor: a PostgreSQL statement that may have written meets a limit";
            wrong.clear();
            QStringList said;
            const QString copy = "public.tora_smoke_kept_copy";
            otherSession("drop table if exists " + copy);
            otherSession("create table " + copy + " (id int, txt text)");
            otherSession("create or replace function public.tora_smoke_note() returns int language sql volatile as $$ insert into "
                         + copy + " values (0, 'noted') returning 1 $$");
            qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
            const auto runSql = [&](const QString &sql)
            {
                sheet->editor()->setText(sql);
                sheet->editor()->setCursorPosition(0, 3);
                QCoreApplication::processEvents();
                return trigger(sheet, "Execute current statement");
            };
            // what the worksheet's own session reads
            const auto own = [&](const QString &sql)
            {
                QStringList row;
                return runSql(sql) && waitForRows(sheet, 20, &row) ? row.value(0) : QString("(nothing read)");
            };
            const auto button = [&](const char *name) -> QPushButton *
            {
                toResultTableView *v = grid();
                QPushButton *b = v ? v->findChild<QPushButton*>(name) : nullptr;
                return b && b->isVisible() ? b : nullptr;
            };
            // the Result column of the worksheet's Messages, one per row
            const auto messages = [&](const QString &sql = QString())
            {
                QStringList texts;
                auto *tabs = grid() ? qobject_cast<QTabWidget*>(grid()->parentWidget()->parentWidget()) : nullptr;
                for (int i = 0; tabs && i < tabs->count(); ++i)
                    if (auto *log = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                        if (tabs->tabText(i).remove('&') == "Messages")
                            for (int row = 0; row < log->topLevelItemCount(); ++row)
                                if (sql.isEmpty() || log->topLevelItem(row)->text(0) == sql)
                                    texts << log->topLevelItem(row)->text(1);
                return texts;
            };
            const auto statusLine = [&]()
            {
                return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            };
            // While the statement waits, the status line and its Messages row
            // say so: what it changed is not known before its end.
            const auto waitsSaid = [&](const QString &what, const QString &sql, const QString &words)
            {
                // (the line follows the pause by a turn of the event loop, and comes back when another message left it)
                waitUntil([&] { return statusLine().startsWith(words + " paused · Awaiting your choice"); }, 4);
                const QString status = statusLine();
                const QStringList log = messages(sql);
                if (!status.startsWith(words + " paused · Awaiting your choice"))
                    wrong << QString("%1: while paused the status line says \"%2\"").arg(what, status.left(120));
                if (log.filter(words + " paused · Awaiting your choice").size() != 1)
                    wrong << QString("%1: while paused, Messages has %2 rows saying it waits").arg(what)
                                 .arg(log.filter(words + " paused · Awaiting your choice").size());
                for (const QString &text : log)
                    if (text.startsWith("0 rows "))
                        wrong << QString("%1: Messages says \"%2\" before the statement ended").arg(what, text);
            };
            // The choices are below the text, whole and inside the line: at
            // the window's width, a narrow one and with a larger font.
            bool layoutChecked = false;
            const auto choicesFit = [&](const QString &when)
            {
                toResultTableView *v = grid();
                QWidget *line = v ? v->findChild<QWidget*>("resultFetchLine") : nullptr;
                QLabel *text = v ? v->findChild<QLabel*>("resultFetchText") : nullptr;
                if (!line || !text)
                {
                    wrong << when + ": no line under the rows";
                    return;
                }
                QStringList bad;
                int shown = 0;
                for (const char *name : { "resultFetchRead", "resultFetchSkip", "resultFetchUndo" })
                {
                    QPushButton *b = v->findChild<QPushButton*>(name);
                    if (!b || b->isHidden())
                        continue;
                    ++shown;
                    const QRect at(b->mapTo(line, QPoint(0, 0)), b->size());
                    if (!line->rect().contains(at) || b->width() < b->sizeHint().width() || b->height() < b->sizeHint().height()
                            || at.top() < text->mapTo(line, QPoint(0, 0)).y() + text->height())
                        bad << QString("%1 at %2,%3 %4x%5 (wants %6x%7)").arg(name).arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height())
                               .arg(b->sizeHint().width()).arg(b->sizeHint().height());
                }
                const QRect whole(line->mapTo(v, QPoint(0, 0)), line->size());
                if (!QRect(QPoint(0, 0), v->size()).contains(whole))
                    bad << QString("the line itself at %1,%2 %3x%4 in a grid of %5x%6").arg(whole.x()).arg(whole.y())
                               .arg(whole.width()).arg(whole.height()).arg(v->width()).arg(v->height());
                if (shown != 3 || !bad.isEmpty())
                    wrong << QString("%1: %2 choices shown, cut or beside the text: %3 (line %4x%5, text at y %6, %7 high)")
                             .arg(when).arg(shown).arg(bad.join(", ")).arg(line->width()).arg(line->height())
                             .arg(text->mapTo(line, QPoint(0, 0)).y()).arg(text->height());
            };
            const auto checkLayout = [&]()
            {
                if (std::exchange(layoutChecked, true))
                    return;
                choicesFit("at the window's width");
                const QSize before = m_window->size();
                m_window->resize(720, before.height());
                wait(300);
                choicesFit("at 720 pixels");
                QWidget *line = grid() ? grid()->findChild<QWidget*>("resultFetchLine") : nullptr;
                const QFont font = line ? line->font() : QFont();
                if (line)
                {
                    QFont larger = font;
                    larger.setPointSizeF(font.pointSizeF() * 1.5);
                    line->setFont(larger);
                    grid()->updateGeometry();
                    m_window->resize(721, before.height());
                    wait(300);
                    choicesFit("at 720 pixels with a font half as large again");
                    // a font twice as large: a choice wider than the line goes over two lines
                    QFont largest = font;
                    largest.setPointSizeF(font.pointSizeF() * 2);
                    line->setFont(largest);
                    grid()->updateGeometry();
                    // (the paused text alone is some 300 pixels high then: a taller window)
                    m_window->resize(720, std::max(before.height(), 1100));
                    wait(300);
                    QPushButton *skip = grid()->findChild<QPushButton*>("resultFetchSkip");
                    choicesFit(QString("at 720 pixels with a font twice as large (a line %1 wide, Keep Changes on %2 lines)")
                               .arg(line->width()).arg(skip ? skip->text().count('\n') + 1 : 0));
                    line->setFont(font);
                }
                m_window->resize(before);
                wait(300);
            };
            // runs it, waits for the pause, checks its reason and its choices
            const auto paused = [&](const QString &what, const QString &sql, const QString &reason) -> bool
            {
                if (!runSql(sql) || !waitForRows(sheet, 30))
                {
                    wrong << what + ": no rows shown";
                    return false;
                }
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith("Paused at "); }, 60);
                const QString line = grid() ? grid()->fetchLineText() : QString();
                if (!line.startsWith("Paused at ") || !line.contains("(" + reason + ")"))
                {
                    wrong << QString("%1: the line says \"%2\"").arg(what, line.left(250));
                    return false;
                }
                if (!button("resultFetchRead") || !button("resultFetchUndo") || !button("resultFetchSkip"))
                    wrong << what + ": the line does not offer Read Remaining Rows, Keep Changes, Skip Remaining Rows and Cancel and Undo";
                waitsSaid(what, sql, sql.startsWith("insert") ? "INSERT" : "Statement");
                checkLayout();
                said << what + ": " + reason;
                return true;
            };
            const auto undo = [&](const QString &what)
            {
                const int undoneBefore = messages().filter("· Changes undone").size();
                if (QPushButton *b = button("resultFetchUndo"))
                    b->click();
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith("Canceled and undone"); }, 30);
                const QString line = grid() ? grid()->fetchLineText() : QString();
                if (!line.startsWith("Canceled and undone at your choice: "))
                    wrong << QString("%1: after Cancel and Undo the line says \"%2\"").arg(what, line.left(200));
                // its Messages row says what it came to, as the status line
                waitUntil([&] { return messages().filter("· Changes undone").size() > undoneBefore; }, 10);
                // (the status line gets its words a turn of the event loop after the row)
                waitUntil([&] { return statusLine().contains("· Changes undone"); }, 10);
                const QStringList log = messages();
                if (log.filter(" paused · Awaiting your choice").size() != 0 || log.filter("· Changes undone").size() != undoneBefore + 1
                        || !statusLine().contains("· Changes undone"))
                    wrong << QString("%1: after Cancel and Undo Messages says \"%2\", the status line \"%3\"")
                             .arg(what, log.join(" | ").right(200), statusLine().left(120));
            };

            // its text: INSERT ... RETURNING, undone
            if (paused("INSERT ... RETURNING", QString("insert into %1 select id, txt from %2 order by id returning id, txt").arg(copy, t),
                       "the statement changes data"))
            {
                undo("INSERT ... RETURNING");
                const QString count = own("select count(*) from " + copy);
                if (count != "0")
                    wrong << "INSERT ... RETURNING: after Cancel and Undo the worksheet counts " + count + " rows inserted";
                if (sheet->hasTransaction())
                    wrong << "INSERT ... RETURNING: after Cancel and Undo a transaction is open";
            }
            // the same, read on past the limit to the last row
            if (paused("Read Remaining Rows", QString("insert into %1 select id, txt from %2 order by id returning id, txt").arg(copy, t),
                       "the statement changes data"))
            {
                if (QPushButton *b = button("resultFetchRead"))
                    b->click();
                const QString whole = QString("%L1 rows").arg(200000);  // as the line writes it, in any locale
                waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith(whole); }, 60);
                const QString line = grid() ? grid()->fetchLineText() : QString();
                if (!line.startsWith(whole))
                    wrong << QString("Read Remaining Rows: the line says \"%1\"").arg(line.left(200));
                // the count of the statement itself, once it has ended
                waitUntil([&] { return messages().contains("200000 rows inserted."); }, 10);
                if (!messages().contains("200000 rows inserted.") || messages().filter(" paused · Awaiting your choice").size() != 0)
                    wrong << QString("Read Remaining Rows: Messages says \"%1\"").arg(messages().join(" | ").right(200));
                const QString count = own("select count(*) from " + copy);
                if (count != "200000")
                    wrong << "Read Remaining Rows: the worksheet counts " + count + " rows inserted, not 200000";
                if (!sheet->hasTransaction())
                    wrong << "Read Remaining Rows: the insert waits for no commit";
                rollBack(sheet);
            }
            // a query that writes through a function: its transaction has an id
            if (paused("SELECT calling a function that inserts", QString("select id, txt, public.tora_smoke_note() from %1 order by id").arg(t),
                       "its transaction holds a change"))
            {
                undo("SELECT calling a function that inserts");
                const QString count = own("select count(*) from " + copy);
                if (count != "0")
                    wrong << "SELECT calling a function that inserts: after Cancel and Undo the worksheet counts " + count + " rows";
            }
            // earlier work in the transaction: the query alone is undone
            if (runSql(QString("insert into %1 values (-1, 'earlier')").arg(copy)) && waitRan(sheet, 30)
                    && paused("a query after an insert", QString("select id, txt from %1 order by id").arg(t), "earlier changes wait in this transaction"))
            {
                undo("a query after an insert");
                const QString count = own("select count(*) from " + copy);
                if (count != "1")
                    wrong << "a query after an insert: after Cancel and Undo the worksheet counts " + count + " rows, not the 1 inserted before";
                if (!sheet->hasTransaction())
                    wrong << "a query after an insert: the earlier insert waits for no commit";
                rollBack(sheet);
            }
            // the row that meets the limit is the last: the statement has
            // ended on the server before the choice. Cancel and Undo undoes
            // it all the same (with earlier work: that stays); Keep Changes
            // ends Partial with both rows inserted; Read Remaining Rows ends
            // Complete. Three rows, one left unread, is the plain case.
            {
                const QString probe = "public.tora_smoke_undo_probe";
                otherSession("drop table if exists " + probe);
                otherSession("create table " + probe + " (id int)");
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8");
                const auto last = [&](int rows)
                {
                    return QString("insert into %1 select g from generate_series(1, %2) g order by g "
                                   "returning id, repeat('x', case when id = 2 then 12000 else 10 end)").arg(probe).arg(rows);
                };
                const auto ids = [&]() { return own("select coalesce(string_agg(id::text, ',' order by id), '-') from " + probe); };
                const auto stateOf = [&]() -> toEventQuery::Fetch
                {
                    toResultTableView *v = grid();
                    auto *model = v ? qobject_cast<toResultModel*>(v->model()) : nullptr;
                    return model ? model->fetchInfo().state : toEventQuery::Fetch::None;
                };
                struct Case { QString what; bool earlier; int rows; QString choice; QString want; toEventQuery::Fetch end; };
                const QList<Case> cases = {
                    { "last row, Cancel and Undo", false, 2, "resultFetchUndo", "-", toEventQuery::Fetch::Stopped },
                    { "last row after earlier work, Cancel and Undo", true, 2, "resultFetchUndo", "0", toEventQuery::Fetch::Stopped },
                    { "a row left unread, Cancel and Undo", false, 3, "resultFetchUndo", "-", toEventQuery::Fetch::Stopped },
                    { "a row left unread after earlier work, Cancel and Undo", true, 3, "resultFetchUndo", "0", toEventQuery::Fetch::Stopped },
                    { "last row, Keep Changes, Skip Remaining Rows", false, 2, "resultFetchSkip", "1,2", toEventQuery::Fetch::Partial },
                    { "last row, Read Remaining Rows", false, 2, "resultFetchRead", "1,2", toEventQuery::Fetch::Complete },
                };
                for (const Case &c : cases)
                {
                    if (c.earlier && !(runSql("insert into " + probe + " values (0)") && waitRan(sheet, 30)))
                    {
                        wrong << c.what + ": the insert before did not run";
                        continue;
                    }
                    if (!paused(c.what, last(c.rows), c.earlier ? "earlier changes wait in this transaction" : "the statement changes data"))
                    {
                        rollBack(sheet);
                        continue;
                    }
                    // one row in: said in the singular
                    const QString pausedLine = grid() ? grid()->fetchLineText() : QString();
                    if (c.rows == 2 && !pausedLine.contains(" · 1 row received\n"))
                        wrong << c.what + ": the paused line does not say \"1 row received\": " + pausedLine.left(120);
                    if (QPushButton *b = button(c.choice.toLatin1().constData()))
                        b->click();
                    waitUntil([&] { const toEventQuery::Fetch f = stateOf(); return f != toEventQuery::Fetch::Paused && f != toEventQuery::Fetch::Reading
                                                                                  && f != toEventQuery::Fetch::Skipping; }, 30);
                    const toEventQuery::Fetch end = stateOf();
                    const QString endLine = grid() ? grid()->fetchLineText() : QString();
                    if (c.rows == 2 && c.choice == "resultFetchUndo" && !endLine.contains("at your choice: 1 row received;"))
                        wrong << c.what + ": the line after the undo does not say \"1 row received\": " + endLine.left(120);
                    const QString have = ids();
                    if (end != c.end || have != c.want)
                        wrong << QString("%1: ended %2 (%3 wanted); the session holds ids %4 (%5 wanted)")
                                 .arg(c.what).arg(int(end)).arg(int(c.end)).arg(have, c.want);
                    rollBack(sheet);
                }

                // Commit with Cancel and Undo runs only after a confirmed
                // undo: with the undo refused, nothing is committed and the
                // changes wait, said
                const auto answerEnd = [&](const char *button)
                {
                    QTimer::singleShot(300, this, [this, button]()
                    {
                        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                        if (box && box->objectName() == "worksheetEndQuestion")
                            if (QPushButton *b = box->findChild<QPushButton*>(button))
                                b->click();
                    });
                };
                const auto messagesHave = [&](const QString &start)
                {
                    for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                        for (int i = 0; i < tabs->count(); ++i)
                            if (tabs->tabText(i).remove('&') == "Messages")
                                if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                    for (int j = 0; j < list->topLevelItemCount(); ++j)
                                        if (list->topLevelItem(j)->text(1).startsWith(start))
                                            return true;
                    return false;
                };
                const QString othersSee = "select coalesce(string_agg(id::text, ',' order by id), '-') from " + probe;
                if (runSql("insert into " + probe + " values (0)") && waitRan(sheet, 30)
                        && paused("Cancel and Undo, Then Commit, the undo refused", last(2), "earlier changes wait in this transaction"))
                {
                    qputenv("TORA_TEST_UNDO_FAILS", "1");
                    answerEnd("endUndo");
                    trigger(sheet, "Commit");
                    waitUntil([&] { return stateOf() == toEventQuery::Fetch::Failed; }, 30);
                    waitUntil([&] { return messagesHave("Commit was not run: the statement could not be undone"); }, 10);
                    qunsetenv("TORA_TEST_UNDO_FAILS");
                    // (read before ids(), which runs in this SQL Editor)
                    const toEventQuery::Fetch end = stateOf();
                    const QString line = grid() ? grid()->fetchLineText() : QString();
                    const bool told = messagesHave("Commit was not run: the statement could not be undone");
                    const QString others = otherSession(othersSee);
                    const QString have = ids();
                    if (end != toEventQuery::Fetch::Failed || others != "-" || have != "0,1,2" || !told || !line.contains("could not be undone"))
                        wrong << QString("Cancel and Undo, Then Commit, the undo refused: ended %1; another session sees %2 (none wanted); "
                                         "the session holds %3 (0,1,2 wanted); Messages says so: %4; the line says \"%5\"")
                                 .arg(int(end)).arg(others, have).arg(told).arg(line.left(160));
                    else
                        said << "Cancel and Undo, Then Commit: with the undo refused nothing was committed, said";
                }
                qunsetenv("TORA_TEST_UNDO_FAILS");
                rollBack(sheet);
                // the same with the undo confirmed: the earlier work is committed alone
                if (runSql("insert into " + probe + " values (0)") && waitRan(sheet, 30)
                        && paused("Cancel and Undo, Then Commit", last(2), "earlier changes wait in this transaction"))
                {
                    answerEnd("endUndo");
                    trigger(sheet, "Commit");
                    waitUntil([&] { return otherSession(othersSee) != "-"; }, 30);
                    const QString others = otherSession(othersSee);
                    if (others != "0" || sheet->hasTransaction())
                        wrong << QString("Cancel and Undo, Then Commit: another session sees %1 (0 wanted); a transaction is open: %2")
                                 .arg(others).arg(sheet->hasTransaction());
                    else
                        said << "Cancel and Undo, Then Commit: the earlier work committed alone";
                }
                rollBack(sheet);
                otherSession("delete from " + probe);

                // closing the SQL Editor while a choice waits undoes the
                // statement, confirmed, before it asks about earlier work
                // (Cancel there: the tab and its session stay to be looked at)
                for (const bool refused : { false, true })
                {
                    const QString what = refused ? "closing the SQL Editor at a pause, the undo refused" : "closing the SQL Editor at a pause";
                    if (!(runSql("insert into " + probe + " values (0)") && waitRan(sheet, 30)
                            && paused(what, last(2), "earlier changes wait in this transaction")))
                    {
                        rollBack(sheet);
                        continue;
                    }
                    if (refused)
                        qputenv("TORA_TEST_UNDO_FAILS", "1");
                    QString asked;
                    m_answersOwn = true;
                    QTimer answer;
                    connect(&answer, &QTimer::timeout, this, [&]()
                    {
                        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                        if (!box || !asked.isEmpty() || !box->text().contains("uncommitted changes"))
                            return;
                        asked = box->text();
                        for (QAbstractButton *b : box->buttons())
                            if (b->text().remove('&') == "Cancel")
                                b->click();
                    });
                    answer.start(100);
                    sheet->editor()->setModified(false);
                    const bool closed = sheet->slotClose();
                    answer.stop();
                    m_answersOwn = false;
                    qunsetenv("TORA_TEST_UNDO_FAILS");
                    const toEventQuery::Fetch end = stateOf();
                    const QString have = closed ? QString("(closed)") : ids();
                    const bool warned = asked.contains("could not be undone");
                    if (closed || end != (refused ? toEventQuery::Fetch::Failed : toEventQuery::Fetch::Stopped)
                            || have != (refused ? "0,1,2" : "0") || asked.isEmpty() || warned != refused)
                        wrong << QString("%1: closed %2; ended %3; the session holds %4; asked \"%5\"")
                                 .arg(what).arg(closed).arg(int(end)).arg(have, asked.left(160).replace('\n', ' '));
                    else
                        said << what + (refused ? ": not undone, said in the question" : ": undone before the question");
                    rollBack(sheet);
                }

                // the assistant may not run in the worksheet's session while
                // its result waits for a choice or skips rows: refused at
                // once, nothing left behind for the next statement to answer
                {
                    QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                    QList<std::shared_ptr<int>> lateAnswers;
                    const auto callTool = [&](const char *name, const QJsonObject &input) -> QString
                    {
                        // (kept past this call: an answer that comes late must not land in a frame gone)
                        auto result = std::make_shared<QJsonObject>();
                        auto answered = std::make_shared<int>(0);
                        if (const toAssistantTool *tool = toAssistantTools::find(name))
                            tool->run(input, *session, [result, answered](const QJsonObject &given) { *result = given; ++*answered; });
                        for (int waited = 0; !*answered && waited < 5000; waited += 50)
                            wait(50);
                        lateAnswers << answered;
                        return *answered ? QString::fromUtf8(QJsonDocument(*result).toJson(QJsonDocument::Compact)) : QString("(no answer)");
                    };
                    const auto assistantRefused = [&](const QString &what)
                    {
                        const QString script = callTool("run_script", QJsonObject { { "script", "select count(*) from " + probe + ";\n" },
                                                                                  { "reason", "smoke test" } });
                        const QString execute = callTool("execute_statement", QJsonObject { { "sql", "update " + probe + " set id = id where 1 = 0" },
                                                                                          { "reason", "smoke test" } });
                        if (!script.contains("wait for the user's choice") || !execute.contains("wait for the user's choice"))
                            wrong << QString("the assistant while %1: run_script gave %2; execute_statement gave %3")
                                     .arg(what, script.left(160), execute.left(160));
                    };
                    if (runSql("insert into " + probe + " values (0)") && waitRan(sheet, 30)
                            && paused("the assistant at a pause", last(2), "earlier changes wait in this transaction"))
                    {
                        assistantRefused("a choice waits");
                        if (QPushButton *b = button("resultFetchUndo"))
                            b->click();
                        waitUntil([&] { return stateOf() == toEventQuery::Fetch::Stopped; }, 30);
                        const toEventQuery::Fetch end = stateOf();
                        const QString have = ids();
                        // the next statement of the user's is answered as its own
                        const QString next = own("select 123");
                        // each tool answered once, at once, and nothing later
                        int answers = 0;
                        for (const auto &count : lateAnswers)
                            answers += *count;
                        if (end != toEventQuery::Fetch::Stopped || have != "0" || next != "123" || answers != lateAnswers.size())
                            wrong << QString("the assistant at a pause, then Cancel and Undo: ended %1; the session holds %2 (0 wanted); "
                                             "the next statement read %3; %4 answers to %5 calls").arg(int(end)).arg(have, next)
                                     .arg(answers).arg(lateAnswers.size());
                        else
                            said << "the assistant refused at a pause; Cancel and Undo undid the statement alone";
                    }
                    rollBack(sheet);
                    if (session)
                        delete session;
                }
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
                otherSession("drop table if exists " + probe);
            }

            // with "auto commit": the commit waits for the end of the
            // reading; after Cancel and Undo it does not run, and says so
            {
                auto &conf = toConfigurationNewSingle::Instance();
                const QVariant autoBefore = conf.option(ToConfiguration::Database::AutoCommitBool);
                conf.setOption(ToConfiguration::Database::AutoCommitBool, true);
                const QString insert = QString("insert into %1 select id, txt from %2 order by id returning id, txt").arg(copy, t);
                const QString counted = "select count(*) from " + copy;
                if (paused("auto commit, Read Remaining Rows", insert, "the statement changes data"))
                {
                    const QString early = otherSession(counted);
                    if (QPushButton *b = button("resultFetchRead"))
                        b->click();
                    const QString whole = QString("%L1 rows").arg(200000);  // as the line writes it, in any locale
                    waitUntil([&] { toResultTableView *v = grid(); return v && v->fetchLineText().startsWith(whole); }, 60);
                    waitUntil([&] { return otherSession(counted) == "200000"; }, 15);
                    const QString after = otherSession(counted);
                    if (early != "0" || after != "200000" || sheet->hasTransaction())
                        wrong << QString("auto commit, Read Remaining Rows: another session counts %1 while paused, %2 after the last row; "
                                         "a transaction is open after it: %3").arg(early, after).arg(sheet->hasTransaction());
                    otherSession("delete from " + copy);
                }
                if (paused("auto commit, Cancel and Undo", insert, "the statement changes data"))
                {
                    undo("auto commit, Cancel and Undo");
                    // Messages names the commit that did not run
                    bool noted = false;
                    for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                        for (int i = 0; i < tabs->count(); ++i)
                            if (tabs->tabText(i).remove('&') == "Messages")
                                if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                    for (int j = 0; j < list->topLevelItemCount(); ++j)
                                        noted = noted || list->topLevelItem(j)->text(1).startsWith("Auto commit did not run");
                    const QString after = otherSession(counted);
                    if (after != "0" || !noted)
                        wrong << QString("auto commit, Cancel and Undo: another session counts %1; Messages says the commit did not run: %2").arg(after).arg(noted);
                }
                conf.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
                rollBack(sheet);
            }
            step("SQL Editor (PostgreSQL): a statement that may have written pauses at a limit; Cancel and Undo undoes it alone, Read Remaining Rows reads on",
                 wrong.isEmpty(), wrong.isEmpty() ? said.join("; ") : wrong.join(" | "));

            // Keep Changes, Skip Remaining Rows: the statement runs to its end
            // and its changes stand; the rows still to come are read and not
            // kept. Stop while skipping pauses TOra's reading and cancels
            // nothing; meanwhile nothing else runs in the worksheet.
            m_doing = "SQL Editor: a PostgreSQL statement that may have written skips its remaining rows";
            wrong.clear();
            said.clear();
            const QString insert = QString("insert into %1 select id, txt from %2 order by id returning id, txt").arg(copy, t);
            const QString counted = "select count(*) from " + copy;
            const auto fetchOf = [&]() -> toResultModel::FetchInfo
            {
                toResultTableView *v = grid();
                auto *model = v ? qobject_cast<toResultModel*>(v->model()) : nullptr;
                return model ? model->fetchInfo() : toResultModel::FetchInfo();
            };
            const auto skip = [&](const QString &what) -> bool
            {
                QPushButton *b = button("resultFetchSkip");
                if (!b || b->text() != "Keep Changes, Skip Remaining Rows")
                {
                    wrong << what + ": no Keep Changes, Skip Remaining Rows on the line";
                    return false;
                }
                b->click();
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Partial; }, 60);
                const toResultModel::FetchInfo fetch = fetchOf();
                const QString line = grid() ? grid()->fetchLineText() : QString();
                if (fetch.state != toEventQuery::Fetch::Partial || fetch.received + fetch.skipped != 200000
                        || !line.contains("rows read and not kept") || !line.contains("its changes stand"))
                {
                    wrong << QString("%1: after the skip %2 rows kept, %3 skipped; the line says \"%4\"")
                             .arg(what).arg(fetch.received).arg(fetch.skipped).arg(line.left(200));
                    return false;
                }
                said << QString("%1: %L2 kept, %L3 skipped").arg(what).arg(fetch.received).arg(fetch.skipped);
                return true;
            };
            // to its end: every row inserted, uncommitted; the result short
            if (paused("skip to the end", insert, "the statement changes data") && skip("skip to the end"))
            {
                toResultTableView *v = grid();
                auto *model = v ? qobject_cast<toResultModel*>(v->model()) : nullptr;
                if (!model || model->failure().isEmpty())
                    wrong << "skip to the end: the result is not marked incomplete, so \"all rows\" would export it";
                const QString other = otherSession(counted);
                if (other != "0")
                    wrong << "skip to the end: another session counts " + other + " rows before a commit";
                const QString count = own(counted);
                if (count != "200000")
                    wrong << "skip to the end: the worksheet counts " + count + " rows inserted, not 200000";
                if (!sheet->hasTransaction())
                    wrong << "skip to the end: the insert waits for no commit";
                rollBack(sheet);
            }
            // a slow source: Stop during the skip pauses it, a new statement
            // is refused, and Cancel and Undo then undoes the statement
            otherSession("create or replace function public.tora_smoke_slow_note() returns int language plpgsql volatile as "
                         "$$ begin perform pg_sleep(0.0002); insert into " + copy + " values (0, 'noted'); return 1; end $$");
            if (paused("Stop while skipping", QString("select id, txt, public.tora_smoke_slow_note() from %1 where id <= 70000").arg(t),
                       "its transaction holds a change"))
            {
                if (QPushButton *b = button("resultFetchSkip"))
                    b->click();
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Skipping && fetchOf().skipped > 1000; }, 20);
                // the assistant is refused while rows are skipped, and the skip goes on
                {
                    QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                    QJsonObject result;
                    bool answered = false;
                    toAssistantTools::find("run_script")->run(QJsonObject { { "script", "select 1;\n" }, { "reason", "smoke test" } }, *session,
                            [&](const QJsonObject &given) { result = given; answered = true; });
                    for (int waited = 0; !answered && waited < 5000; waited += 50)
                        wait(50);
                    const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                    if (!text.contains("wait for the user's choice") || fetchOf().state != toEventQuery::Fetch::Skipping)
                        wrong << QString("the assistant while rows are skipped: run_script gave %1; state %2").arg(text.left(160)).arg(int(fetchOf().state));
                    if (session)
                        delete session;
                }
                const qint64 before = fetchOf().skipped;
                const bool stopped = trigger(sheet, "Stop execution");
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Paused; }, 20);
                // paused means paused: no row is read meanwhile
                const qint64 atPause = fetchOf().skipped;
                QElapsedTimer still;
                still.start();
                while (still.elapsed() < 1500)
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                if (fetchOf().skipped != atPause)
                    wrong << QString("Stop while skipping: %1 rows skipped at the pause, %2 a moment later").arg(atPause).arg(fetchOf().skipped);
                const toResultModel::FetchInfo fetch = fetchOf();
                const QString line = grid() ? grid()->fetchLineText() : QString();
                if (!stopped || fetch.state != toEventQuery::Fetch::Paused || !line.startsWith("Skipping paused · ") || before <= 1000)
                    wrong << QString("Stop while skipping: Stop pressed %1, %2 rows skipped before it; the line says \"%3\"")
                             .arg(stopped).arg(before).arg(line.left(200));
                if (!button("resultFetchSkip") || button("resultFetchSkip")->text() != "Continue Skipping" || !button("resultFetchUndo")
                        || button("resultFetchRead"))
                    wrong << "Stop while skipping: the line does not offer Continue Skipping and Cancel and Undo alone";
                // the statement still runs on the server: no cancel was sent
                const QString running = otherSession("select count(*) from pg_stat_activity where query like 'select id, txt, public.tora_smoke_slow_note()%' "
                                                     "and state <> 'idle'");
                if (running != "1")
                    wrong << "Stop while skipping: " + running + " sessions still run the statement, not 1";
                // nothing else runs in the worksheet meanwhile
                runSql("select 'not run'");
                QCoreApplication::processEvents();
                const QString status = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                if (!status.startsWith("The last statement waits for your choice") || fetchOf().state != toEventQuery::Fetch::Paused)
                    wrong << QString("Stop while skipping: a new statement was not refused; the status line says \"%1\"").arg(status.left(150));
                if (QPushButton *b = button("resultFetchUndo"))
                    b->click();
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Stopped; }, 30);
                const QString count = own(counted);
                if (count != "0")
                    wrong << "Stop while skipping: after Cancel and Undo the worksheet counts " + count + " rows the function inserted";
                said << QString("Stop paused the skip after %L1 rows").arg(before);
            }
            // a server error after the skip began: the end is Failed, the
            // rows kept stay, and the statement is undone (the slow function
            // keeps the server from reaching the error before the pause)
            if (paused("an error while skipping", QString("select id, txt, public.tora_smoke_slow_note(), 1 / (id - 60000) as d from %1 where id <= 70000").arg(t),
                       "its transaction holds a change"))
            {
                if (QPushButton *b = button("resultFetchSkip"))
                    b->click();
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Failed; }, 60);
                const toResultModel::FetchInfo fetch = fetchOf();
                const QString line = grid() ? grid()->fetchLineText() : QString();
                waitUntil([&] { return !sheet->hasTransaction(); }, 10);
                const QString count = otherSession(counted);
                const QString mine = own(counted);
                if (fetch.state != toEventQuery::Fetch::Failed || !line.contains("division by zero") || count != "0" || mine != "0"
                        || sheet->hasTransaction())
                    wrong << QString("an error while skipping: state %1, the line says \"%2\"; another session counts %3, the worksheet %4; a transaction is open: %5")
                             .arg(int(fetch.state)).arg(line.left(150), count, mine).arg(sheet->hasTransaction());
                else
                    said << QString("an error while skipping: failed after %L1 rows kept, undone").arg(fetch.received);
            }
            rollBack(sheet);
            // the server ends the session while rows are skipped
            if (paused("the session ended while skipping", QString("select id, txt, public.tora_smoke_slow_note() from %1 where id <= 70000").arg(t),
                       "its transaction holds a change"))
            {
                if (QPushButton *b = button("resultFetchSkip"))
                    b->click();
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Skipping && fetchOf().skipped > 1000; }, 20);
                const QString ended = otherSession("select count(pg_terminate_backend(pid)) from pg_stat_activity "
                                                   "where query like 'select id, txt, public.tora_smoke_slow_note()%' and pid <> pg_backend_pid()");
                waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Failed; }, 30);
                const toResultModel::FetchInfo fetch = fetchOf();
                const QString count = otherSession(counted);
                // the SQL Editor goes on with another session
                const QString next = own("select 'next'");
                if (ended != "1" || fetch.state != toEventQuery::Fetch::Failed || count != "0" || next != "next")
                    wrong << QString("the session ended while skipping: %1 sessions ended; state %2; another session counts %3; the next statement read \"%4\"")
                             .arg(ended).arg(int(fetch.state)).arg(count, next);
                else
                    said << "the session ended while skipping: failed, nothing kept, the next statement runs";
            }
            rollBack(sheet);
            otherSession("delete from " + copy);
            // with "auto commit" the commit runs after a skip: the statement worked
            {
                auto &conf = toConfigurationNewSingle::Instance();
                const QVariant autoBefore = conf.option(ToConfiguration::Database::AutoCommitBool);
                conf.setOption(ToConfiguration::Database::AutoCommitBool, true);
                if (paused("auto commit, skip", insert, "the statement changes data") && skip("auto commit, skip"))
                {
                    waitUntil([&] { return otherSession(counted) == "200000"; }, 15);
                    const QString after = otherSession(counted);
                    if (after != "200000" || sheet->hasTransaction())
                        wrong << QString("auto commit, skip: another session counts %1; a transaction is open: %2").arg(after).arg(sheet->hasTransaction());
                    otherSession("delete from " + copy);
                }
                conf.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
                rollBack(sheet);
            }
            step("SQL Editor (PostgreSQL): Keep Changes, Skip Remaining Rows lets the statement finish; Stop pauses the skip and cancels nothing",
                 wrong.isEmpty(), wrong.isEmpty() ? said.join("; ") : wrong.join(" | "));

            // Commit or Rollback while the rows are read: nothing is sent to
            // the busy session; the request waits on the line, runs once at
            // the statement's end (a Rollback before auto commit), and is
            // dropped, and said, when the statement does not complete
            m_doing = "SQL Editor: Commit or Rollback while a PostgreSQL result is read";
            wrong.clear();
            said.clear();
            otherSession("delete from " + copy);
            const QString slow = QString("select id, txt, public.tora_smoke_slow_note() from %1 where id <= 12000").arg(t);
            const auto messagesHave = [&](const QString &start)
            {
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = 0; j < list->topLevelItemCount(); ++j)
                                    if (list->topLevelItem(j)->text(1).startsWith(start))
                                        return true;
                return false;
            };
            const auto requestShown = [&]() -> QString
            {
                toResultTableView *v = grid();
                QLabel *l = v ? v->findChild<QLabel*>("resultFetchRequest") : nullptr;
                return l && l->isVisible() ? l->text() : QString();
            };
            // starts the slow query and presses the action while its rows are read
            // earlier work waits, so Commit and Rollback are lit
            const auto pressWhileReading = [&](const QString &what, const QString &action) -> bool
            {
                if (!runSql(QString("insert into %1 values (-1, 'earlier')").arg(copy)) || !waitRan(sheet, 30))
                {
                    wrong << what + ": the insert before did not run";
                    return false;
                }
                const bool before = sheet->hasTransaction();
                if (!runSql(slow) || !waitForRows(sheet, 30))
                {
                    wrong << what + ": no rows shown";
                    return false;
                }
                const toEventQuery::Fetch state = fetchOf().state;
                if (state != toEventQuery::Fetch::Reading || !trigger(sheet, action))
                {
                    wrong << QString("%1: %2 could not be pressed while the rows were read (fetch state %3; a transaction before: %4, now: %5)")
                             .arg(what, action).arg(int(state)).arg(before).arg(sheet->hasTransaction());
                    return false;
                }
                QCoreApplication::processEvents();
                if (!requestShown().startsWith(action + " waits for"))
                    wrong << QString("%1: the line says \"%2\" about the %3").arg(what, requestShown(), action);
                return true;
            };
            const auto ended = [&]()
            {
                waitUntil([&] { return fetchOf().state != toEventQuery::Fetch::Reading; }, 60);
                waitUntil([&] { return requestShown().isEmpty(); }, 10);
            };
            {
                auto &conf = toConfigurationNewSingle::Instance();
                const QVariant autoBefore = conf.option(ToConfiguration::Database::AutoCommitBool);
                conf.setOption(ToConfiguration::Database::AutoCommitBool, false);
                // Commit: runs once, after the last row
                if (pressWhileReading("Commit", "Commit"))
                {
                    const QString early = otherSession(counted);
                    ended();
                    waitUntil([&] { return otherSession(counted) == "12001"; }, 15);
                    const QString after = otherSession(counted);
                    if (early != "0" || after != "12001" || !messagesHave("Committed: the Commit that waited") || sheet->hasTransaction())
                        wrong << QString("Commit: another session counts %1 while read, %2 after; Messages says it ran: %3; a transaction is open: %4")
                                 .arg(early, after).arg(messagesHave("Committed: the Commit that waited")).arg(sheet->hasTransaction());
                    otherSession("delete from " + copy);
                }
                // Cancel beside it: nothing is committed
                if (pressWhileReading("Cancel the Commit", "Commit"))
                {
                    toResultTableView *v = grid();
                    if (QPushButton *b = v ? v->findChild<QPushButton*>("resultFetchRequestCancel") : nullptr)
                        b->click();
                    ended();
                    const QString after = otherSession(counted);
                    if (after != "0" || !sheet->hasTransaction() || !messagesHave("The Commit that waited was canceled"))
                        wrong << QString("Cancel the Commit: another session counts %1; a transaction is open: %2").arg(after).arg(sheet->hasTransaction());
                    rollBack(sheet);
                }
                // Stop: the statement is undone, and the Commit is not run
                if (pressWhileReading("Stop with a Commit waiting", "Commit"))
                {
                    trigger(sheet, "Stop execution");
                    ended();
                    const QString after = otherSession(counted);
                    if (after != "0" || !messagesHave("Commit was not run: the statement did not complete"))
                        wrong << QString("Stop with a Commit waiting: another session counts %1; Messages says the Commit was not run: %2")
                                 .arg(after).arg(messagesHave("Commit was not run"));
                    rollBack(sheet);
                }
                // Rollback with auto commit on, while an INSERT ... RETURNING's
                // rows are read (held between two slices): the rollback goes first
                conf.setOption(ToConfiguration::Database::AutoCommitBool, true);
                qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
                otherSession("delete from " + copy);
                toTestBarrier::arm("fetch.slice");
                const bool held = runSql(insert) && waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, 30)
                                  && waitForRows(sheet, 10);
                const bool pressed = held && fetchOf().state == toEventQuery::Fetch::Reading && trigger(sheet, "Rollback");
                QCoreApplication::processEvents();
                const QString request = requestShown();
                toTestBarrier::open("fetch.slice");
                if (!pressed || !request.startsWith("Rollback waits for"))
                    wrong << QString("Rollback before auto commit: held %1, pressed %2 while the rows were read; the line says \"%3\"")
                             .arg(held).arg(pressed).arg(request);
                else
                {
                    ended();
                    waitUntil([&] { return !sheet->hasTransaction(); }, 10);
                    const QString after = otherSession(counted);
                    if (after != "0" || !messagesHave("Rolled back: the Rollback that waited") || sheet->hasTransaction())
                        wrong << QString("Rollback before auto commit: another session counts %1; a transaction is open: %2").arg(after).arg(sheet->hasTransaction());
                }
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
                conf.setOption(ToConfiguration::Database::AutoCommitBool, false);
                otherSession("delete from " + copy);
                // a statement that changes rows, read: a new one is refused,
                // and the first runs to its end, not undone
                qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
                toTestBarrier::arm("fetch.slice");
                if (runSql(insert) && waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, 30) && waitForRows(sheet, 10))
                {
                    runSql("select 'not run'");
                    QCoreApplication::processEvents();
                    const QString status = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                    const bool stillReading = fetchOf().state == toEventQuery::Fetch::Reading;
                    toTestBarrier::open("fetch.slice");
                    waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Complete; }, 60);
                    const QString count = own(counted);
                    if (!status.startsWith("The last statement changes data and its rows are still being read") || !stillReading
                            || count != "200000")
                        wrong << QString("a new statement while an insert's rows were read: the status line says \"%1\"; still read after it: %2; "
                                         "the worksheet counts %3 rows inserted").arg(status.left(120)).arg(stillReading).arg(count);
                }
                else
                {
                    toTestBarrier::open("fetch.slice");
                    wrong << "a new statement while an insert's rows were read: the insert showed no rows";
                }
                rollBack(sheet);
                otherSession("delete from " + copy);
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
                // a choice that waits: Commit asks which choice comes first
                if (paused("Commit at a pause", insert, "the statement changes data"))
                {
                    QString asked;
                    QTimer::singleShot(300, this, [&]()
                    {
                        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                        if (!box || box->objectName() != "worksheetEndQuestion")
                            return;
                        for (QAbstractButton *b : box->buttons())
                            asked += (asked.isEmpty() ? "" : " / ") + b->text().remove('&');
                        if (QPushButton *b = box->findChild<QPushButton*>("endSkip"))
                            b->click();
                    });
                    trigger(sheet, "Commit");
                    waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Partial; }, 60);
                    waitUntil([&] { return otherSession(counted) == "200000"; }, 15);
                    const QString after = otherSession(counted);
                    if (!asked.contains("Keep Changes, Skip Remaining Rows, Then Commit") || !asked.contains("Cancel and Undo, Then Commit")
                            || after != "200000" || sheet->hasTransaction())
                        wrong << QString("Commit at a pause: the question offered \"%1\"; another session counts %2 after; a transaction is open: %3")
                                 .arg(asked, after).arg(sheet->hasTransaction());
                    otherSession("delete from " + copy);
                }
                conf.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
                rollBack(sheet);
            }
            step("SQL Editor (PostgreSQL): Commit or Rollback while the rows are read waits on the line and runs once at the end, or is dropped and said",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("commit, cancel, stop, rollback before auto commit, a new statement refused, commit at a pause") : wrong.join(" | "));

            // Close Result on the line: a result whose rows still come is
            // stopped as Stop stops it, the grid is emptied and the rows TOra
            // kept are let go; nothing runs on the server after it
            m_doing = "SQL Editor: Close Result on a PostgreSQL result being read";
            wrong.clear();
            {
                qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
                own("select 1");
                const qint64 before = toResultStore::reservedInProcess();
                const QString busyQuery = QString("select id, txt from %1, lateral (select pg_sleep(0.00002 + 0 * id)) s").arg(t);
                qint64 during = 0;
                if (runSql(busyQuery) && waitForRows(sheet, 30))
                {
                    waitUntil([&] { return fetchOf().received > 60000 && toResultStore::reservedInProcess() > before; }, 60);
                    during = toResultStore::reservedInProcess();
                    toResultTableView *v = grid();
                    QPushButton *close = v ? v->findChild<QPushButton*>("resultFetchClose") : nullptr;
                    const bool reading = fetchOf().state == toEventQuery::Fetch::Reading;
                    if (!close || !close->isVisible() || !reading)
                        wrong << QString("no Close Result on the line while the rows were read (reading: %1)").arg(reading);
                    else
                    {
                        close->click();
                        QCoreApplication::processEvents();
                        v = grid();
                        const bool empty = !v || !v->model() || v->model()->rowCount() == 0;
                        waitUntil([&] { return toResultStore::reservedInProcess() <= before; }, 10);
                        const qint64 after = toResultStore::reservedInProcess();
                        waitUntil([&] { return otherSession("select count(*) from pg_stat_activity where query like 'select id, txt from public.tora_smoke_kept, lateral%' and state <> 'idle'") == "0"; }, 20);
                        const QString running = otherSession("select count(*) from pg_stat_activity where query like 'select id, txt from public.tora_smoke_kept, lateral%' and state <> 'idle'");
                        const QString line = v ? v->fetchLineText() : QString();
                        if (!empty || after > before || running != "0" || !line.isEmpty())
                            wrong << QString("after Close Result: grid empty %1; %2 bytes kept before, %3 while read, %4 after; %5 sessions still run it; the line says \"%6\"")
                                     .arg(empty).arg(before).arg(during).arg(after).arg(running, line.left(120));
                    }
                }
                else
                    wrong << "the query showed no rows";
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
            }
            step("SQL Editor (PostgreSQL): Close Result stops a result still being read, empties the grid and lets go of its rows",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("grid emptied, the result's disk space given back, nothing runs on the server") : wrong.join(" | "));

            // The end of the statement is its outcome. A commit refused at the
            // end (auto commit, a constraint checked at commit) is said as
            // the statement's result, and nothing waits after it. A query's
            // read-only transaction is committed at its end, so what a query
            // queued for the commit (pg_notify) is sent; a Rollback that
            // waited goes before it and nothing is sent.
            m_doing = "SQL Editor: the end of a PostgreSQL statement whose rows were read";
            wrong.clear();
            said.clear();
            {
                auto &conf = toConfigurationNewSingle::Instance();
                const QVariant autoBefore = conf.option(ToConfiguration::Database::AutoCommitBool);
                const QString deferred = "public.tora_smoke_deferred";
                otherSession("drop table if exists " + deferred);
                otherSession("create table " + deferred + " (id int, txt text, constraint tora_smoke_deferred_id unique (id) deferrable initially deferred)");
                otherSession("insert into " + deferred + " values (1, 'first')");
                conf.setOption(ToConfiguration::Database::AutoCommitBool, true);
                qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
                toTestBarrier::arm("fetch.slice");
                if (runSql("insert into " + deferred + " select 1, repeat('x', 256) from generate_series(1, 200000) returning id, txt")
                        && waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, 30))
                {
                    toTestBarrier::open("fetch.slice");
                    waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Complete; }, 60);
                    waitUntil([&] { return messagesHave("The statement ran, and the commit after it (auto commit) failed"); }, 15);
                    const QString count = otherSession("select count(*) from " + deferred);
                    if (!messagesHave("The statement ran, and the commit after it (auto commit) failed") || count != "1"
                            || sheet->hasTransaction())
                        wrong << QString("auto commit refused at the end: Messages says so: %1; another session counts %2 rows, not 1; a transaction is open: %3")
                                 .arg(messagesHave("The statement ran, and the commit after it")).arg(count).arg(sheet->hasTransaction());
                    else
                        said << "auto commit refused at the end, said";
                }
                else
                {
                    toTestBarrier::open("fetch.slice");
                    wrong << "auto commit refused at the end: the insert's rows were not read";
                }
                conf.setOption(ToConfiguration::Database::AutoCommitBool, false);
                rollBack(sheet);
                // the same with a Commit pressed while the rows were read
                toTestBarrier::arm("fetch.slice");
                if (runSql("insert into " + deferred + " select 1, repeat('x', 256) from generate_series(1, 200000) returning id, txt")
                        && waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, 30) && waitForRows(sheet, 10))
                {
                    const bool pressed = trigger(sheet, "Commit");
                    toTestBarrier::open("fetch.slice");
                    waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Complete; }, 60);
                    waitUntil([&] { return messagesHave("Commit failed: "); }, 15);
                    const QString count = otherSession("select count(*) from " + deferred);
                    if (!pressed || !messagesHave("Commit failed: ") || count != "1" || sheet->hasTransaction())
                        wrong << QString("Commit refused at the end: pressed %1; Messages says it failed: %2; another session counts %3; a transaction is open: %4")
                                 .arg(pressed).arg(messagesHave("Commit failed: ")).arg(count).arg(sheet->hasTransaction());
                    else
                        said << "a waiting Commit refused at the end, said";
                }
                else
                {
                    toTestBarrier::open("fetch.slice");
                    wrong << "Commit refused at the end: the insert's rows were not read";
                }
                rollBack(sheet);
                otherSession("drop table if exists " + deferred);
                conf.setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);

                // pg_notify in a query: sent by the commit of its read-only
                // transaction; not sent when a Rollback waited
                const QString dsn = fromEnvironment("TORA_TEST_PG_DSN");
                {
                    QSqlDatabase listen = QSqlDatabase::addDatabase("QPSQL", "tora-smoke-listen");
                    listen.setHostName(dsn.section(':', 0, 0));
                    listen.setPort(dsn.section(':', 1).section('/', 0, 0).toInt());
                    listen.setDatabaseName(dsn.section('/', 1));
                    listen.setUserName(fromEnvironment("TORA_TEST_PG_USER"));
                    listen.setPassword(fromEnvironment("TORA_TEST_PG_PASS"));
                    int heard = 0;
                    if (!listen.open() || !listen.driver()->subscribeToNotification("tora_smoke_note"))
                        wrong << "pg_notify: no session of its own listens";
                    else
                    {
                        connect(listen.driver(), &QSqlDriver::notification, this, [&heard](const QString &) { heard++; });
                        const QString notify = QString("select pg_notify('tora_smoke_note', 'x') as n, id, txt from %1").arg(t);
                        if (runSql(notify) && waitForRows(sheet, 30))
                        {
                            waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Complete; }, 60);
                            waitUntil([&] { return heard > 0; }, 10);
                        }
                        const int plain = heard;
                        heard = 0;
                        // earlier work: Rollback is lit, pressed while the rows are read
                        toTestBarrier::arm("fetch.slice");
                        bool pressed = false;
                        if (runSql(QString("insert into %1 values (-1, 'earlier')").arg(copy)) && waitRan(sheet, 30) && runSql(notify)
                                && waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, 30) && waitForRows(sheet, 10))
                            pressed = trigger(sheet, "Rollback");
                        toTestBarrier::open("fetch.slice");
                        waitUntil([&] { return fetchOf().state == toEventQuery::Fetch::Complete; }, 60);
                        waitUntil([&] { return !sheet->hasTransaction(); }, 10);
                        QElapsedTimer quiet;
                        quiet.start();
                        while (quiet.elapsed() < 2000)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                        // (one transaction sends the same notification once)
                        if (plain != 1 || !pressed || heard != 0 || otherSession(counted) != "0")
                            wrong << QString("pg_notify: %1 notifications from the query alone (1 wanted); with a Rollback pressed %2 while read, %3 (none wanted)")
                                     .arg(plain).arg(pressed).arg(heard);
                        else
                            said << "pg_notify sent at the end, not after a Rollback";
                    }
                    listen.close();
                }
                QSqlDatabase::removeDatabase("tora-smoke-listen");
                rollBack(sheet);
                otherSession("delete from " + copy);
                qputenv("TORA_TEST_RESULT_LIMIT_KB", "8192");
            }
            step("SQL Editor (PostgreSQL): a commit refused at the end of a statement is its outcome; a query's notification goes out at its end, not after a Rollback",
                 wrong.isEmpty(), wrong.isEmpty() ? said.join("; ") : wrong.join(" | "));

            qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
            otherSession("drop function if exists public.tora_smoke_slow_note()");
            otherSession("drop function if exists public.tora_smoke_note()");
            otherSession("drop table if exists " + copy);
        }
        otherSession("drop table if exists " + t);
    }

    // Stop on MySQL, MariaDB and PostgreSQL: KILL QUERY or a cancel request,
    // from a session of its own. The stopped statement alone is undone; a
    // change made before it still waits in the worksheet's session, uncommitted.
    // And a statement that fails undoes itself alone (PostgreSQL refuses all
    // after an error in a transaction, unless TOra's savepoint undoes it).
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "SQL Editor: Stop, and a failed statement in a transaction";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            return trigger(sheet, "Execute current statement");
        };
        // PostgreSQL folds unquoted names to lower case
        const auto name = [&](const QString &n) { return m_pg ? n.toLower() : n; };
        const QString table = name(editTable), id = name("ID"), nameColumn = name("NAME");
        const QString dual = m_oracle ? QString(" from dual") : QString();
        const QString read = QString("select %1 from %2 where %3 = 1").arg(nameColumn, table, id);
        // what the worksheet and another session read of row 1
        const auto both = [&](QString &own, QString &others) {
            QStringList row;
            const bool usable = run(read) && waitForRows(sheet, 10, &row);
            own = row.join(" ");
            others = otherSession(read);
            return usable;
        };

        // A row inserted, then two statements that fail (a division by
        // zero, a duplicate key): the row is still there, uncommitted, and
        // Commit saves it. PostgreSQL refuses everything after an error in
        // a transaction, until a ROLLBACK that would take the row with it:
        // TOra runs each statement behind a savepoint and undoes the failed
        // one alone.
        {
            const QString count = QString("select count(*) from %1 where %2 = 4").arg(table, id);
            const QString mine = QString("select %1 from %2 where %3 = 4").arg(nameColumn, table, id);
            // what a statement's failure said: the status line and the window of warnings, taken away
            const auto failure = [&]()
            {
                QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                    {
                        text += " " + message->Message->text();
                        message->Message->clear();
                        message->hide();
                    }
                if (m_window && m_window->statusBar())
                    m_window->statusBar()->clearMessage();
                return text.simplified();
            };
            bool ran = run(QString("insert into %1 (%2, %3) values (4, 'survivor')").arg(table, id, nameColumn)) && waitRan(sheet, 30);
            failure();
            // (a division by zero is no error on MySQL: a table that is not there is one everywhere)
            ran = run("select * from tora_smoke_no_such_table") && waitRan(sheet, 30) && ran;
            const QString firstFailure = failure();
            ran = run(QString("insert into %1 (%2, %3) values (1, 'duplicate')").arg(table, id, nameColumn)) && waitRan(sheet, 30) && ran;
            const QString secondFailure = failure();
            const bool bothFailed = firstFailure.contains("tora_smoke_no_such_table", Qt::CaseInsensitive) || firstFailure.contains("ORA-00942");
            const bool duplicateFailed = secondFailure.contains("duplicate", Qt::CaseInsensitive) || secondFailure.contains("unique", Qt::CaseInsensitive)
                                         || secondFailure.contains("ORA-00001");
            QStringList row;
            const bool usable = run(mine) && waitForRows(sheet, 10, &row);
            const QString own = row.join(" ");
            const QString before = otherSession(count);
            const bool open = sheet->hasTransaction();
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor: insert, then two failing statements: the insert is still there, uncommitted, and Commit saves it",
                 ran && bothFailed && duplicateFailed && usable && own.contains("survivor") && before == "0" && open && after == "1" && !sheet->hasTransaction(),
                 QString("the worksheet reads \"%1\"; another session counts %2 before the commit, %3 after; transaction open before: %4; all three ran: %5; "
                         "the failures said [%6] and [%7]")
                     .arg(own, before, after).arg(open).arg(ran).arg(firstFailure.left(70), secondFailure.left(70)));
            // the table as it was
            run(QString("delete from %1 where %2 = 4").arg(table, id));
            waitRan(sheet, 30);
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the inserted row removed again", false, "another session still counts " + otherSession(count));
        }

        // A rollback to a savepoint ends nothing: the row inserted before
        // the savepoint still waits, the tab still says so, and Commit
        // saves it. (MySQL's session took the statement for a ROLLBACK:
        // the tab looked clean and its session went back to the pool with
        // the row in it.)
        {
            const QString count = QString("select count(*) from %1 where %2 = 5").arg(table, id);
            const QString mine = QString("select %1 from %2 where %3 = 5").arg(nameColumn, table, id);
            const auto then = [&](const QString &sql) { run(sql); waitRan(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (5, 'kept')").arg(table, id, nameColumn));
            then("savepoint tora_smoke_sp");
            then(QString("update %1 set %2 = 'changed' where %3 = 5").arg(table, nameColumn, id));
            then("rollback to savepoint tora_smoke_sp");
            const bool open = sheet->hasTransaction();
            QStringList row;
            const bool usable = run(mine) && waitForRows(sheet, 10, &row);
            const QString own = row.join(" ");
            const QString before = otherSession(count);
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor: after a rollback to a savepoint the changes before it still wait, the tab says so, and Commit saves them",
                 usable && open && own.contains("kept") && before == "0" && after == "1",
                 QString("uncommitted changes shown after it: %1; the worksheet reads \"%2\"; another session counts %3 before the commit, %4 after")
                     .arg(open).arg(own, before, after));
            then(QString("delete from %1 where %2 = 5").arg(table, id));
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the row of the savepoint step removed again", false, "another session still counts " + otherSession(count));
        }
        // PostgreSQL: a statement that changes rows needs a transaction
        // opened before it, or the server commits it as it ends. Two such
        // statements were read as "only reads": EXPLAIN with ANALYZE among
        // options in parentheses, and a WITH whose text has "--" in a string
        // before the UPDATE. Each must wait uncommitted and go with Rollback.
        if (m_pg)
        {
            const QString was = otherSession(read);
            const auto then = [&](const QString &sql) { run(sql); waitRan(sheet, 30); };
            QStringList said;
            bool fine = true;
            const QStringList statements =
            {
                QString("explain (analyze) update %1 set %2 = 'explained' where %3 = 1").arg(table, nameColumn, id),
                QString("explain (verbose true, costs true, analyze true) update %1 set %2 = 'explained' where %3 = 1").arg(table, nameColumn, id),
                QString("with x as (select '--' as c) update %1 set %2 = 'with' where %3 = 1").arg(table, nameColumn, id),
            };
            for (const QString &statement : statements)
            {
                then(statement);
                const bool open = sheet->hasTransaction();
                const QString during = otherSession(read);
                sheet->rollbackChanges();
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                const QString after = otherSession(read);
                fine = fine && open && during == was && after == was;
                said << QString("%1: waits %2, others read \"%3\" meanwhile, \"%4\" after Rollback")
                        .arg(statement.section(' ', 0, 1)).arg(open ? "yes" : "NO").arg(during, after);
            }
            step("SQL Editor, PostgreSQL: EXPLAIN (ANALYZE) of an UPDATE and a WITH that has -- in a string wait uncommitted and Rollback undoes them",
                 fine && !was.isEmpty(), QString("row 1 was \"%1\"; %2").arg(was, said.join("; ")));
            if (otherSession(read) != was)
            {
                // the table as it was, whatever happened
                then(QString("update %1 set %2 = '%3' where %4 = 1").arg(table, nameColumn, was, id));
                sheet->commitChanges();
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            }
        }
        // An export of all rows, stopped by its Abort before the last row is
        // read: no file. (The rows read so far went into the file as if they
        // were the result.)
        {
            m_doing = "Export stopped by the user";
            const QString digits = "(select 0 as n union all select 1 union all select 2 union all select 3 union all select 4 "
                                   "union all select 5 union all select 6 union all select 7 union all select 8 union all select 9)";
            const QString many = m_oracle ? QString("select level as n from dual connect by level <= 3000000")
                                 // (read in the background: slowed, so that it is still on when Stop comes)
                                 : m_pg ? QString("select n from generate_series(1, 3000000) as n, lateral (select pg_sleep(0.00001 + 0 * n)) s")
                                 : QString("select a.n from %1 a, %1 b, %1 c, %1 d, %1 e, %1 f, %1 g limit 3000000").arg(digits);
            QStringList row;
            const bool shown = run(many) && waitForRows(sheet, 30, &row);
            toResultTableView *grid = nullptr;
            for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                    grid = each;
            QTemporaryDir folder;
            const QString book = folder.filePath("stopped.xlsx"), text = folder.filePath("stopped.csv");
            int stops = 0;
            QTimer stopper;
            connect(&stopper, &QTimer::timeout, this, [&stops]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QProgressDialog *progress = qobject_cast<QProgressDialog*>(top))
                        if (progress->isVisible() && !progress->wasCanceled() && progress->labelText().startsWith("Fetching All"))
                        {
                            progress->cancel();
                            ++stops;
                        }
            });
            QString bookSays;
            bool textWhole = true;
            QString textGot;
            int read = -1;
            if (grid)
            {
                stopper.start(20);
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                if (toXlsxWriter::available())
                    bookSays = grid->exportWorkbook(book, all);
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                textGot = grid->exportAsText(csv, &textWhole);
                stopper.stop();
                read = grid->model()->rowCount();
            }
            step("Export of all rows, stopped by the user before the last row was read: no workbook, no text, and it says so",
                 shown && grid && stops >= 1 && read > 0 && read < 3000000 && !textWhole && textGot.isEmpty() && !QFile::exists(book)
                 && (!toXlsxWriter::available() || bookSays.contains("no file was written")),
                 !grid ? QString("no result grid (query shown: %1)").arg(shown)
                 : QString("stopped %1 times with %2 of 3,000,000 rows read; workbook: %3 (file there: %4); text whole: %5, %6 characters")
                   .arg(stops).arg(read).arg(bookSays.isEmpty() ? QString("no message") : bookSays).arg(QFile::exists(book)).arg(textWhole).arg(textGot.size()));
            // the rest of the rows is not wanted: Stop, and then the rows
            // shown are still not the result
            const QString atStop = grid ? QString("fetch %1, %2").arg(int(grid->fetchState())).arg(grid->fetchLineText().left(60)) : QString();
            trigger(sheet, "Stop execution");
            waitRan(sheet, 30);
            if (grid)
            {
                {
                    QFile was(book);
                    if (was.open(QIODevice::WriteOnly))
                        was.write("the workbook that was there");
                }
                const int stopsBefore = stops;
                stopper.start(20);
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                const QString allSays = toXlsxWriter::available() ? grid->exportWorkbook(book, all) : QString();
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                bool whole = true;
                QString why;
                const QString allText = grid->exportAsText(csv, &whole, &why);
                stopper.stop();
                QFile kept(book);
                const QByteArray holds = kept.open(QIODevice::ReadOnly) ? kept.readAll() : QByteArray();
                toExportSettings shownRows(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                           false, true, ",", "\"");
                bool shownWhole = false;
                const QString shownText = grid->exportAsText(shownRows, &shownWhole);
                const int rows = grid->model()->rowCount();
                step("Export of all rows after Stop: the rows shown are not the result, nothing is written and the file there stays; the rows shown can still be exported",
                     stops == stopsBefore && !whole && allText.isEmpty() && why.contains("stopped") && holds == "the workbook that was there"
                     && (!toXlsxWriter::available() || allSays.contains("stopped")) && shownWhole && shownText.count('\n') >= rows,
                     QString("at Stop: %9; %1 rows shown; workbook: %2; the file holds %3 bytes; text whole: %4 (%5), %6 characters; the rows shown: whole %7, %8 lines")
                     .arg(rows).arg(allSays.isEmpty() ? QString("no message") : allSays).arg(holds.size()).arg(whole).arg(why).arg(allText.size())
                     .arg(shownWhole).arg(shownText.count('\n')).arg(atStop));
                QFile::remove(book);
                // the assistant's export writes the rows the grid holds, and says that they are not the result
                {
                    const QString asked = folder.filePath("asked.csv"), askedBook = folder.filePath("asked.xlsx");
                    QString partial, partialBook;
                    const QString says = toAssistantGui::exportGrid(sheet, "csv", asked, nullptr, &partial);
                    const QString bookSaid = toXlsxWriter::available() ? toAssistantGui::exportGrid(sheet, "xlsx", askedBook, nullptr, &partialBook) : QString();
                    QFile written(asked);
                    const int lines = written.open(QIODevice::ReadOnly) ? written.readAll().count('\n') : -1;
                    step("Assistant, export of a stopped result: the file holds the rows read, and the answer says that they are not the whole result, with their number",
                         says.isEmpty() && lines >= rows && partial.contains("stopped") && partial.contains(QString::number(rows))
                         && (!toXlsxWriter::available() || (bookSaid.isEmpty() && partialBook == partial && QFile::exists(askedBook))),
                         QString("%1 rows in the grid, %2 lines written; said: [%3]; told: [%4]; workbook: [%5] [%6]")
                         .arg(rows).arg(lines).arg(says, partial, bookSaid, partialBook.left(40)));
                }
            }
            // and a statement run after it is whole again
            {
                const bool again = run(m_oracle ? QString("select level as n from dual connect by level <= 700")
                                       : m_pg ? QString("select n from generate_series(1, 700) as n")
                                       : QString("select a.n from %1 a, %1 b, %1 c limit 700").arg(digits)) && waitForRows(sheet, 30);
                toResultTableView *fresh = nullptr;
                for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                    if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                        fresh = each;
                // the assistant first, while the grid has read a part only
                QTemporaryDir askedIn;
                const int readSoFar = fresh ? fresh->model()->rowCount() : -1;
                const bool more = fresh && fresh->model()->canFetchMore(QModelIndex());
                QString partBefore, partAfter;
                const QString saysBefore = toAssistantGui::exportGrid(sheet, "csv", askedIn.filePath("part.csv"), nullptr, &partBefore);
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, false, ",", "\"");
                bool whole = false;
                const QString text = again && fresh ? fresh->exportAsText(csv, &whole) : QString();
                step("Export of all rows of a statement run after a stopped one: all its rows", again && whole && text.count('\n') >= 700,
                     QString("ran %1, whole %2, %3 lines").arg(again).arg(whole).arg(text.count('\n')));
                const QString saysAfter = toAssistantGui::exportGrid(sheet, "csv", askedIn.filePath("whole.csv"), nullptr, &partAfter);
                const auto linesOf = [&](const QString &name)
                {
                    QFile file(askedIn.filePath(name));
                    return file.open(QIODevice::ReadOnly) ? int(file.readAll().count('\n')) : -1;
                };
                step("Assistant, export of a result the grid has read a part of: the answer says so, with the number of rows; of a result read to its end it says nothing",
                     more && readSoFar > 0 && readSoFar < 700 && saysBefore.isEmpty() && partBefore.contains(QString::number(readSoFar))
                     && partBefore.contains("has more") && linesOf("part.csv") >= readSoFar && linesOf("part.csv") < 700
                     && saysAfter.isEmpty() && partAfter.isEmpty() && linesOf("whole.csv") >= 700,
                     QString("the grid had read %1 rows (more to read: %2): [%3] told [%4], %5 lines; read whole: [%6] told [%7], %8 lines")
                     .arg(readSoFar).arg(more).arg(saysBefore, partBefore.left(70)).arg(linesOf("part.csv")).arg(saysAfter, partAfter).arg(linesOf("whole.csv")));
            }
            run("select 1" + dual);
            waitForRows(sheet, 15);
        }
        // What the writers of text make of awkward values, read back: a
        // heading with "%1", the chosen text delimiter inside a value, a
        // character XML has no way to write; and a tree, which the
        // assistant's export does not take for rows.
        {
            QStandardItemModel model(2, 3);
            model.setHorizontalHeaderLabels({ "#", "Share %1", "Label" });
            model.setItem(0, 0, new QStandardItem("1"));
            model.setItem(0, 1, new QStandardItem("O'Brien said \"no\""));
            model.setItem(0, 2, new QStandardItem("50 %2"));
            model.setItem(1, 0, new QStandardItem("2"));
            model.setItem(1, 1, new QStandardItem(QString::fromUtf8("caf\xc3\xa9")));
            model.setItem(1, 2, new QStandardItem("x"));
            const auto made = [&](int type, const QString &delimiter, QString *refused = nullptr)
            {
                toExportSettings settings(toExportSettings::RowsAll, toExportSettings::ColumnsAll, type, false, true, ",", delimiter);
                std::unique_ptr<toListViewFormatter> formatter(toListViewFormatterFactory::Instance().CreateObject(type));
                const QString text = formatter->getFormattedString(settings, &model);
                if (refused)
                    *refused = settings.notWritten;
                return text;
            };
            const QStringList quoted = made(toListViewFormatterIdentifier::CSV, "\"").split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
            const QStringList single = made(toListViewFormatterIdentifier::CSV, "'").split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
            const bool csv = quoted.value(0) == "\"Share %1\",\"Label\"" && quoted.value(1) == "\"O'Brien said \"\"no\"\"\",\"50 %2\""
                             && single.value(0) == "'Share %1','Label'" && single.value(1) == "'O''Brien said \"no\"','50 %2'";
            QString refusedPlain, refusedTab;
            const QString xml = made(toListViewFormatterIdentifier::XLSX, QString(), &refusedPlain);
            QXmlStreamReader reader(xml.toUtf8());
            QStringList cells;
            while (!reader.atEnd())
                if (reader.readNext() == QXmlStreamReader::StartElement && reader.name() == QLatin1String("Data"))
                    cells << reader.readElementText();
            const bool xmlReads = !reader.hasError() && refusedPlain.isEmpty() && cells.value(0) == "Share %1" && cells.contains(QString::fromUtf8("caf\xc3\xa9"));
            model.setItem(1, 2, new QStandardItem(QString("a") + QChar(0x0B) + "b"));
            made(toListViewFormatterIdentifier::XLSX, QString(), &refusedTab);
            // a tree in a tool in front of the assistant
            QWidget holder(m_window);
            holder.setWindowFlag(Qt::Window);
            holder.resize(400, 300);
            QTreeView tree(&holder);
            tree.resize(400, 300);
            QStandardItemModel plan;
            plan.setHorizontalHeaderLabels({ "Operation", "Options", "Object name" });
            QStandardItem *root = new QStandardItem(QString());
            root->appendRow({ new QStandardItem("TABLE ACCESS"), new QStandardItem("FULL"), new QStandardItem("EMP") });
            plan.appendRow(root);
            tree.setModel(&plan);
            holder.show();
            wait(200);
            QTemporaryDir folder;
            const QString book = folder.filePath("plan.xlsx"), text = folder.filePath("plan.csv");
            const QString bookSays = toAssistantGui::exportGrid(&holder, "xlsx", book, nullptr);
            const QString textSays = toAssistantGui::exportGrid(&holder, "csv", text, nullptr);
            holder.hide();
            step("Export: a heading with \"%1\" and a value with the text delimiter are written so that they read back; XML refuses a character it cannot hold; a tree is not exported as rows",
                 csv && xmlReads && refusedTab.contains("row 2, column 2") && bookSays.contains("tree") && textSays.contains("tree")
                 && !QFile::exists(book) && !QFile::exists(text),
                 // put together: the values hold "%1"
                 "with quotes: " + quoted.value(0) + " | " + quoted.value(1) + "; with apostrophes: " + single.value(0) + " | " + single.value(1)
                 + QString("; the XML reads: %1 (").arg(xmlReads) + reader.errorString() + "), with a vertical tab: " + refusedTab
                 + "; the tree: " + bookSays.left(60) + QString(" (files: %1 %2)").arg(QFile::exists(book)).arg(QFile::exists(text)));
        }
        // Oracle: a result whose reading fails after the first rows (a
        // division by zero at row 20,000). The rows read are not the result:
        // an export of all rows writes nothing and names the error. (The
        // error was passed over: the grid ended as if whole, and the file
        // held the 19,999 rows as the result.)
        if (m_oracle)
        {
            m_doing = "Export of a result that fails while it is read";
            QStringList row;
            const bool shown = run("select 1/(20000 - level) as n from dual connect by level <= 40000") && waitForRows(sheet, 30, &row);
            toResultTableView *grid = nullptr;
            for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                    grid = each;
            QTemporaryDir folder;
            const QString book = folder.filePath("failed.xlsx");
            QString bookSays, textGot;
            bool textWhole = true;
            int read = -1;
            if (grid)
            {
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                if (toXlsxWriter::available())
                    bookSays = grid->exportWorkbook(book, all);
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                textGot = grid->exportAsText(csv, &textWhole);
                read = grid->model()->rowCount();
            }
            step("Export of all rows of a result whose reading fails part way: nothing is written, and the error is named",
                 shown && grid && read > 0 && read < 40000 && !textWhole && textGot.isEmpty() && !QFile::exists(book)
                 && (!toXlsxWriter::available() || bookSays.contains("ORA-01476")),
                 !grid ? QString("no result grid (query shown: %1)").arg(shown)
                 : QString("%1 rows read; workbook: %2 (file there: %3); text whole: %4, %5 characters")
                   .arg(read).arg(bookSays.isEmpty() ? QString("no message") : bookSays.left(120)).arg(QFile::exists(book)).arg(textWhole).arg(textGot.size()));
            if (grid)
            {
                QString partial;
                const QString says = toAssistantGui::exportGrid(sheet, "csv", folder.filePath("asked.csv"), nullptr, &partial);
                QFile written(folder.filePath("asked.csv"));
                const int lines = written.open(QIODevice::ReadOnly) ? written.readAll().count('\n') : -1;
                step("Assistant, export of a result whose reading failed part way: the answer names the error and the number of rows in the file",
                     says.isEmpty() && partial.contains("ORA-01476") && partial.contains(QString::number(read)) && lines >= read,
                     QString("%1 rows read, %2 lines written; said: [%3]; told: [%4]").arg(read).arg(lines).arg(says, partial.left(160)));
            }
            run("select 1" + dual);
            waitForRows(sheet, 15);
        }
        // MySQL, MariaDB: the same with a comment inside the statements. The
        // comment hid "TO SAVEPOINT" and "TEMPORARY": the tab looked clean
        // with a row pending, and gave its session back to be rolled back.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 6").arg(table, id);
            const auto then = [&](const QString &sql) { run(sql); waitRan(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (6, 'behind a comment')").arg(table, id, nameColumn));
            then("savepoint tora_smoke_sp2");
            then("rollback /* probe */ to savepoint tora_smoke_sp2");
            const bool afterRollbackTo = sheet->hasTransaction();
            then("create /* probe */ temporary table tora_smoke_tmp2 (id int)");
            const bool afterTemporary = sheet->hasTransaction();
            then("drop /* probe */ temporary table tora_smoke_tmp2");
            // and in the comments the server carries out: /*! ... */, and on
            // MariaDB /*M! ... */ (to MySQL that one is a plain comment)
            then("savepoint tora_smoke_sp3");
            then("rollback /*! to savepoint tora_smoke_sp3 */");
            bool afterExecutable = sheet->hasTransaction();
            then("create /*!50000 temporary */ table tora_smoke_tmp3 (id int)");
            afterExecutable = afterExecutable && sheet->hasTransaction();
            then("drop /*! temporary */ table tora_smoke_tmp3");
            if (m_connection->mariaDb())
            {
                then("savepoint tora_smoke_sp4");
                then("rollback /*M! to savepoint tora_smoke_sp4 */");
                afterExecutable = afterExecutable && sheet->hasTransaction();
            }
            QStringList mine;
            const bool readable = run(QString("select %1 from %2 where %3 = 6").arg(nameColumn, table, id)) && waitForRows(sheet, 10, &mine);
            const QString before = otherSession(count);
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor, MySQL: a rollback to a savepoint and a temporary table written with a comment inside leave the row waiting, and Commit saves it",
                 afterRollbackTo && afterTemporary && afterExecutable && readable && mine.join(" ").contains("behind a comment")
                 && before == "0" && after == "1",
                 QString("uncommitted changes shown after the rollback to the savepoint: %1, after the temporary table: %2, after the same in /*! */: %5; "
                         "the tab reads \"%6\"; another session counts %3 before the commit, %4 after")
                     .arg(afterRollbackTo).arg(afterTemporary).arg(before, after).arg(afterExecutable).arg(mine.join(" ")));
            then(QString("delete from %1 where %2 = 6").arg(table, id));
            sheet->commitChanges();
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the row of the commented statements removed again", false, "another session still counts " + otherSession(count));
        }
        // MySQL, MariaDB: a temporary table is made and dropped without the
        // commit that other DDL brings. The row inserted before it still
        // waits, the tab says so, and Rollback takes it away.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 7").arg(table, id);
            const auto then = [&](const QString &sql) { run(sql); waitRan(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (7, 'before a temporary table')").arg(table, id, nameColumn));
            then("create temporary table tora_smoke_temp (id int)");
            const bool afterCreate = sheet->hasTransaction();
            then("drop temporary table tora_smoke_temp");
            const bool afterDrop = sheet->hasTransaction();
            rollBack(sheet);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString left = otherSession(count);
            step("SQL Editor, MySQL: making and dropping a temporary table commits nothing; the changes before it still wait, and Rollback undoes them",
                 afterCreate && afterDrop && left == "0",
                 QString("uncommitted changes shown after CREATE TEMPORARY TABLE: %1, after DROP TEMPORARY TABLE: %2; rows left after Rollback: %3")
                     .arg(afterCreate).arg(afterDrop).arg(left));
            if (left != "0")
            {
                then(QString("delete from %1 where %2 = 7").arg(table, id));
                sheet->commitChanges();
                wait(1000);
            }
            // a temporary table is the session's: the tab kept its session
            // for it. Let go again, for the steps that follow.
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.described.text == "Lock connection to this worksheet" && found.action->isChecked())
                    found.action->setChecked(false);
            wait(300);
        }
        // MySQL, MariaDB: a session that goes back to the pool is rolled
        // back whatever TOra noted of its statements. Here one text holds
        // two statements, and only the first, a COMMIT, is seen: the insert
        // behind it must not wait in the pool for the next borrower's
        // COMMIT to save it.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 6").arg(table, id);
            QString said;
            try
            {
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery hidden(lent, QString("commit; insert into %1 (%2, %3) values (6, 'pooled')").arg(table, id, nameColumn), toQueryParams());
                    hidden.eof();
                }
                // every idle session of the pool commits what it holds
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                for (auto &each : all)
                {
                    toQuery commit(*each, QString("commit"), toQueryParams());
                    commit.eof();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            const QString left = otherSession(count);
            step("Session pool: a session given back is rolled back first, whatever was noted of its statements; the next borrower's commit saves nothing of it",
                 said.isEmpty() && left == "0", QString("rows of the hidden insert committed by the next borrowers: %1 %2").arg(left, said));
            if (left != "0")
            {
                try
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery undo(lent, QString("delete from %1 where %2 = 6").arg(table, id), toQueryParams());
                    undo.eof();
                    lent->commit();
                }
                catch (const QString &)
                {
                }
            }
        }

        // A session lent with a schema stays on that schema when it is
        // given back. The next borrower that names none is put back on
        // the login's own first: its unqualified names are not looked up
        // in somebody else's schema.
        {
            const QString other = m_oracle ? "SYSTEM" : "information_schema";
            const QString where = m_oracle ? "select sys_context('userenv', 'current_schema') from dual"
                                  : m_pg ? "select current_schema()" : "select database()";
            QString said, own, switched;
            QStringList found;
            try
            {
                {
                    toConnectionSubLoan plain(*m_connection);
                    toQuery ask(plain, where, toQueryParams());
                    own = (QString) ask.readValue();
                }
                {
                    // the pool emptied, so that it has room for the session that comes back
                    std::vector<std::unique_ptr<toConnectionSubLoan>> held;
                    for (int i = 0; i < 8; i++)
                        held.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                    toConnectionSubLoan lent(*m_connection, other);
                    toQuery ask(lent, where, toQueryParams());
                    switched = (QString) ask.readValue();
                }
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                {
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                    toQuery ask(*all.back(), where, toQueryParams());
                    found << (QString) ask.readValue();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            step("Session pool: after a borrower with a schema, the next one that names none is on the login's own schema again",
                 said.isEmpty() && !own.isEmpty() && switched.compare(other, Qt::CaseInsensitive) == 0 && found.size() == 6
                 && found.filter(other, Qt::CaseInsensitive).isEmpty() && found.count(own) == 6,
                 QString("the login's schema: %1; a session lent on %2 read %3; six lent after it without a schema read: %4 %5")
                     .arg(own, other, switched, found.join(" "), said));
        }

        // The statement that switches a session's schema, or puts it back,
        // runs alone: the binds belong to the query it is run for.
        {
            const QString other = m_oracle ? "SYSTEM" : "information_schema";
            const QString bound = QString("select cast(:v<char[20]> as %1)").arg(m_pg ? "varchar(20)" : "char(20)")
                                  + (m_oracle ? " from dual" : "");
            QString said;
            QStringList read;
            try
            {
                std::vector<std::unique_ptr<toConnectionSubLoan>> held;
                for (int i = 0; i < 8; i++)
                    held.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                held.clear();
                {
                    toConnectionSubLoan lent(*m_connection, other);
                    toQuery ask(lent, bound, toQueryParams() << QString("switched"));
                    read << ((QString) ask.readValue()).trimmed();
                }
                for (int i = 0; i < 6; i++)
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery ask(lent, bound, toQueryParams() << QString("reset %1").arg(i));
                    read << ((QString) ask.readValue()).trimmed();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            step("Session pool: a query with a bind runs on a session switched to a schema, and on one put back from it",
                 said.isEmpty() && read.size() == 7 && read.first() == "switched" && read.last() == "reset 5",
                 QString("read: %1 %2").arg(read.join(", "), said.left(200)));
        }

        if (m_pg)
            pgTransactionTest();

        // A statement that cannot be started after its session was put on a
        // schema: its error is said, once, and the session goes on. Both the
        // way a tool reads directly and the way a grid reads.
        {
            const QString other = m_oracle ? "SYSTEM" : "information_schema";
            const QString one = m_oracle ? "select 1 from dual" : "select 1";
            QString direct, grid, after;
            int errors = 0, dones = 0;
            bool setUpDirect = false, setUpGrid = false;
            // every idle session back on the login's schema, so that the
            // loan that follows has to put its session on the other one
            const auto allBack = [&]
            {
                try
                {
                    std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                    for (int i = 0; i < 8; i++)
                    {
                        all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                        toQuery ask(*all.back(), one, toQueryParams());
                        ask.eof();
                    }
                }
                catch (const QString &)
                {
                }
            };
            allBack();
            try
            {
                toConnectionSubLoan lent(*m_connection, other);
                setUpDirect = !lent.SchemaInitialized;
                toTestBarrier::failNext("query.start");
                toQuery ask(lent, one, toQueryParams());
                direct = "no error";
            }
            catch (const QString &error)
            {
                direct = error;
            }
            allBack();
            {
                QSharedPointer<toConnectionSubLoan> lent(new toConnectionSubLoan(*m_connection, other));
                setUpGrid = !lent->SchemaInitialized;
                bool over = false;
                toTestBarrier::failNext("query.start");
                toEventQuery *query = new toEventQuery(this, lent, one, toQueryParams(), toEventQuery::READ_ALL);
                connect(query, &toEventQuery::error, this, [&](toEventQuery*, const toConnection::exception &problem) { grid = problem; ++errors; });
                connect(query, &toEventQuery::done, this, [&](toEventQuery*, unsigned long) { if (grid.isEmpty()) grid = "no error"; ++dones; over = true; });
                query->start();
                waitUntil([&] { return over; }, 20);
                wait(500);
                disconnect(query, nullptr, this, nullptr);
                delete query;
            }
            try
            {
                toConnectionSubLoan plain(*m_connection);
                toQuery ask(plain, one, toQueryParams());
                after = (QString) ask.readValue();
            }
            catch (const QString &error)
            {
                after = error;
            }
            step("A statement that fails to start on a session just put on a schema says its error once, both ways of reading, and the next statement runs",
                 setUpDirect && setUpGrid && direct.contains("the test asked for") && grid.contains("the test asked for") && errors == 1 && dones == 1 && after == "1",
                 QString("the session had to be put on the schema: %1, %2; read directly: %3; read as a grid does: %4, said %5 time(s), done %6 time(s); then \"%7\" gave %8")
                     .arg(setUpDirect).arg(setUpGrid).arg(direct.left(60), grid.left(60)).arg(errors).arg(dones).arg(one, after));
        }

        // The menu of a connection's sessions, used a while after it was
        // made: "Cancel" of a session that has been given back since cancels
        // nothing and closes nothing; "Close" of an idle session closes that
        // one session.
        {
            const auto entry = [](QMenu &menu, bool cancels) -> QAction*
            {
                for (QAction *top : menu.actions())
                    if (top->menu())
                        for (QAction *action : top->menu()->actions())
                            if (action->property("session").isValid() && action->property("cancels").toBool() == cancels)
                                return action;
                return nullptr;
            };
            QMenu menu;
            int openBefore = 0, afterStale = 0, afterClose = 0;
            bool hadCancel = false, hadClose = false;
            {
                toConnectionSubLoan lent(*m_connection);
                toQuery ask(lent, m_oracle ? "select 1 from dual" : "select 1", toQueryParams());
                ask.eof();
                m_connection->connectionsMenu(&menu);
            }
            wait(500);
            openBefore = toConnectionSub::open();
            if (QAction *cancel = entry(menu, true))
            {
                hadCancel = true;
                cancel->trigger();
                wait(500);
            }
            afterStale = toConnectionSub::open();
            m_connection->connectionsMenu(&menu);
            if (QAction *close = entry(menu, false))
            {
                hadClose = true;
                close->trigger();
                wait(500);
            }
            afterClose = toConnectionSub::open();
            m_connection->connectionsMenu(&menu);
            QString after;
            try
            {
                toConnectionSubLoan plain(*m_connection);
                toQuery ask(plain, m_oracle ? "select 1 from dual" : "select 1", toQueryParams());
                after = (QString) ask.readValue();
            }
            catch (const QString &error)
            {
                after = error;
            }
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            step("Sessions menu: an entry made for a session that has been given back since does nothing to it; Close of an idle session closes that one",
                 hadCancel && afterStale == openBefore && hadClose && afterClose == openBefore - 1 && after == "1",
                 QString("sessions open %1; after the stale Cancel entry (there: %2) %3; after Close of an idle one (there: %4) %5; a statement then gave %6")
                     .arg(openBefore).arg(hadCancel).arg(afterStale).arg(hadClose).arg(afterClose).arg(after));
        }

        // "Cancel" of the menu stops the statement the menu named and no
        // other: one session runs the same statement twice and then a long
        // one, the menu made during the first is used during the second, and
        // a menu made during the third is used at once.
        {
            const auto sleeps = [&](int seconds)
            {
                return m_pg ? QString("select pg_sleep(%1)").arg(seconds)
                       : m_mysql ? QString("select sleep(%1)").arg(seconds)
                       : QString("begin dbms_session.sleep(%1); end;").arg(seconds);
            };
            const auto entryOf = [](QMenu &menu, int serial) -> QAction*
            {
                for (QAction *top : menu.actions())
                    if (top->menu())
                        for (QAction *action : top->menu()->actions())
                            if (action->property("cancels").toBool() && action->property("session").toInt() == serial)
                                return action;
                return nullptr;
            };
            auto lent = std::make_unique<toConnectionSubLoan>(*m_connection);
            const int serial = (*lent)->serial();
            // what the test allows, what the thread has done, and the test's
            // word that nothing more is to start: each written by one side
            std::atomic<int> allowed{0}, finished{0};
            std::atomic<bool> over{false};
            QMutex told;
            QString results[3];
            qint64 took[3] = {0, 0, 0};
            std::thread worker([&]
            {
                const int seconds[3] = {3, 3, 30};
                for (int i = 0; i < 3; i++)
                {
                    // the test says when the next one starts
                    while (allowed.load() < i && !over.load())
                        QThread::msleep(20);
                    if (over.load())
                        break;
                    QElapsedTimer timer;
                    timer.start();
                    QString result = "ran";
                    try
                    {
                        toQuery query(*lent, sleeps(seconds[i]), toQueryParams());
                        query.eof();
                    }
                    catch (const QString &error)
                    {
                        result = error.simplified().left(80);
                    }
                    catch (...)
                    {
                        result = "an error";
                    }
                    {
                        QMutexLocker lock(&told);
                        results[i] = result;
                        took[i] = timer.elapsed();
                    }
                    finished = i + 1;
                }
            });
            QMenu early, late;
            QString saidStale;
            bool hadEarly = false, hadLate = false;
            wait(700);
            m_connection->connectionsMenu(&early);
            const bool first = waitUntil([&] { return finished.load() >= 1; }, 20);
            bool second = false, third = false;
            if (first)
            {
                allowed = 1;
                wait(700);
                if (QAction *cancel = entryOf(early, serial))
                {
                    hadEarly = true;
                    cancel->trigger();
                    if (m_window && m_window->statusBar())
                        saidStale = m_window->statusBar()->currentMessage();
                }
                second = waitUntil([&] { return finished.load() >= 2; }, 20);
            }
            if (second)
            {
                allowed = 2;
                wait(700);
                m_connection->connectionsMenu(&late);
                if (QAction *cancel = entryOf(late, serial))
                {
                    hadLate = true;
                    cancel->trigger();
                }
                third = waitUntil([&] { return finished.load() >= 3; }, 40);
            }
            // nothing more starts; a statement still at work is stopped, and
            // each of them ends by itself in the end
            over = true;
            if (!third)
            {
                try
                {
                    (*lent)->cancel();
                }
                catch (...)
                {
                }
            }
            worker.join();
            lent.reset();
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            QMutexLocker lock(&told);
            step("Sessions menu: Cancel made for one statement leaves the next statement of that session alone, the same text or not; Cancel made for the running one stops it",
                 first && second && third && hadEarly && hadLate && results[0] == "ran" && took[1] >= 2500 && (m_mysql || results[1] == "ran")
                 && took[2] < 20000 && (m_mysql || results[2] != "ran"),
                 QString("first: %1 in %2 ms; second, after the first one's Cancel entry (there: %3): %4 in %5 ms; third, after its own entry (there: %6): %7 in %8 ms")
                     .arg(results[0]).arg(took[0]).arg(hadEarly).arg(results[1]).arg(took[1]).arg(hadLate).arg(results[2]).arg(took[2]));
        }

        // A session whose rollback failed when it was given back is closed,
        // not lent again: nobody knows what it still holds.
        {
            const QString self = m_oracle ? "select sys_context('userenv', 'sid') || ',' || sys_context('userenv', 'sessionid') from dual"
                                 : m_pg ? "select pg_backend_pid()" : "select connection_id()";
            QString said, failed;
            QStringList lentAfter;
            try
            {
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery who(lent, self, toQueryParams());
                    failed = (QString) who.readValue();
                    qputenv("TORA_TEST_POOL_ROLLBACK_FAILS", "1");
                }
                qunsetenv("TORA_TEST_POOL_ROLLBACK_FAILS");
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                for (auto &each : all)
                {
                    toQuery who(*each, self, toQueryParams());
                    lentAfter << (QString) who.readValue();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            qunsetenv("TORA_TEST_POOL_ROLLBACK_FAILS");
            step("Session pool: a session whose rollback failed when it was given back is closed, not lent again",
                 said.isEmpty() && !failed.isEmpty() && lentAfter.size() == 6 && !lentAfter.contains(failed),
                 QString("session %1; lent after it: %2 %3").arg(failed, lentAfter.join(" "), said));
            // the failure is told to the user; the test's own is taken away again
            wait(500);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->Message->text().contains("the test had the rollback"))
                    {
                        message->Message->clear();
                        message->hide();
                    }
        }

        // PostgreSQL: DDL joins the transaction, as in psql with AUTOCOMMIT
        // off. It waits for the commit, a rollback undoes it, it commits
        // nothing that waited before it, and with "auto commit" it is
        // committed as a change is.
        if (m_pg)
        {
            // names of this run alone, in a schema that is named
            const QString t = QString("tora_ddl_%1_%2").arg(QCoreApplication::applicationPid()).arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
            const QString exists = "select count(*) from pg_tables where schemaname = 'public' and tablename = '" + t + "'";
            const QString rows = "select count(*) from public." + t;
            const QString index = "select count(*) from pg_indexes where schemaname = 'public' and indexname = '" + t + "_x'";
            const QVariant autoBefore = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool);
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
            QStringList wrong;
            int part = 0;
            // a statement that is to work: one that did not start, did not end or said an error is named
            const auto said = [&]()
            {
                QString text;
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            text += message->Message->text();
                            message->Message->clear();
                            message->hide();
                        }
                return text.simplified();
            };
            // what Messages says of the statements whose text has the part, the last one last
            const auto messages = [&](const QString &text)
            {
                QStringList found;
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = 0; j < list->topLevelItemCount(); ++j)
                                    if (list->topLevelItem(j)->text(0).contains(text))
                                        found << list->topLevelItem(j)->text(1).simplified();
                return found;
            };
            const auto refusal = [](const QString &message)
            {
                return message.contains("ERROR") || message.contains("cannot run while") || message.contains("Nothing was committed");
            };
            const auto ran = [&](const QString &sql)
            {
                const int before = messages(sql).size();
                const bool started = run(sql);
                const bool over = waitRan(sheet, 30);
                const QStringList now = messages(sql);
                QString error = said();
                if (now.size() != before + 1)
                    error += QString(" Messages has %1 more lines of it, not 1").arg(now.size() - before);
                else if (refusal(now.last()))
                    error += " " + now.last();
                if (!started || !over || !error.isEmpty())
                    wrong << QString("part %1, \"%2\": started %3, over %4 %5").arg(part).arg(sql.left(50)).arg(started).arg(over).arg(error.left(150));
                return started && over && error.isEmpty();
            };
            const auto ended = [&]()
            {
                const bool over = waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                if (!over)
                    wrong << QString("part %1: the transaction did not end").arg(part);
                return over;
            };
            // what the worksheet's own session reads, marked so that rows of a query before are not taken for it
            const auto mine = [&](const QString &count)
            {
                const QString mark = QString("m%1:").arg(QRandomGenerator::global()->generate());
                if (!run(QString("select '%1' || (%2)").arg(mark, count)))
                    return QString("not started");
                QStringList row;
                const bool read = waitUntil([&] { return waitForRows(sheet, 1, &row) && row.join(' ').contains(mark); }, 15);
                waitRan(sheet, 15);
                return read ? row.join(' ').section(mark, 1).trimmed() : QString("not read: ") + said().left(100);
            };
            const auto commit = [&]()
            {
                try
                {
                    sheet->commitChanges();
                }
                catch (const QString &error)
                {
                    wrong << QString("part %1: the commit said %2").arg(part).arg(error.simplified().left(150));
                }
            };
            const auto expect = [&](const QString &what, const QString &got, const QString &wanted)
            {
                if (got != wanted)
                    wrong << QString("part %1: %2 is %3, not %4").arg(part).arg(what, got.simplified().left(120), wanted);
            };
            const auto open = [&](bool wanted)
            {
                if (sheet->hasTransaction() != wanted)
                    wrong << QString("part %1: a transaction is %2").arg(part).arg(wanted ? "not open" : "open");
            };
            expect("tables of the name before", otherSession(exists), "0");

            part = 1;   // CREATE waits, and a rollback takes it away
            ran("create table public." + t + " (x int)");
            expect("the table for its own session", mine(exists), "1");
            expect("the table for another session", otherSession(exists), "0");
            open(true);
            rollBack(sheet);
            ended();
            expect("the table after the rollback", otherSession(exists), "0");

            part = 2;   // CREATE and Commit
            ran("create table public." + t + " (x int)");
            open(true);
            commit();
            ended();
            expect("the table after the commit", otherSession(exists), "1");

            part = 3;   // a row that waits is not committed by DDL after it; Rollback undoes both
            ran("insert into public." + t + " values (1)");
            ran("create index " + t + "_x on public." + t + " (x)");
            expect("the index for its own session", mine(index), "1");
            expect("the index for another session", otherSession(index), "0");
            expect("the rows for another session", otherSession(rows), "0");
            open(true);
            rollBack(sheet);
            ended();
            expect("the rows after the rollback", otherSession(rows), "0");
            expect("the index after the rollback", otherSession(index), "0");

            part = 4;   // a DDL statement that fails leaves what waited before it
            ran("insert into public." + t + " values (2)");
            {
                const bool started = run("create index " + t + "_x on public." + t + " (no_such_column)");
                const bool over = waitRan(sheet, 30);
                const QString error = messages("(no_such_column)").join(" / ") + said();
                if (!started || !over || !error.contains("no_such_column") || !error.contains("does not exist"))
                    wrong << QString("part 4: the index on a column that is not there: started %1, over %2, said \"%3\"").arg(started).arg(over).arg(error.left(150));
            }
            open(true);
            expect("the row for its own session after the failure", mine(rows), "1");
            commit();
            ended();
            expect("the rows after the commit", otherSession(rows), "1");
            expect("the index after the commit", otherSession(index), "0");

            part = 5;   // the user's own BEGIN, DDL in it, ROLLBACK typed; then COMMIT typed
            ran("begin");
            ran("create index " + t + "_x on public." + t + " (x)");
            expect("the index for another session", otherSession(index), "0");
            ran("rollback");
            ended();
            expect("the index after ROLLBACK", otherSession(index), "0");
            ran("begin");
            ran("create index " + t + "_x on public." + t + " (x)");
            ran("commit");
            ended();
            expect("the index after COMMIT", otherSession(index), "1");
            ran("drop index public." + t + "_x");
            commit();
            ended();
            expect("the index dropped", otherSession(index), "0");

            part = 6;   // a command for outside a transaction: not sent while work waits, which stays; run when none does
            ran("insert into public." + t + " values (3)");
            {
                const bool started = run("vacuum public." + t);
                const bool over = waitRan(sheet, 30);
                const QString error = messages("vacuum public." + t).join(" / ") + said();
                if (!started || !over || !error.contains("cannot run while a transaction is open"))
                    wrong << QString("part 6: VACUUM with a row waiting: started %1, over %2, said \"%3\"").arg(started).arg(over).arg(error.left(150));
            }
            open(true);
            expect("the rows for another session", otherSession(rows), "1");
            commit();
            ended();
            expect("the rows after the commit", otherSession(rows), "2");
            ran("vacuum public." + t);
            open(false);
            // a concurrent build waits for every older snapshot in the database: bounded
            readGridsToEnd();
            ran("set statement_timeout = '20s'");
            ran("create index concurrently " + t + "_x on public." + t + " (x)");
            open(false);
            expect("the index made concurrently", otherSession(index), "1");
            ran("drop index concurrently public." + t + "_x");
            open(false);
            expect("the index dropped concurrently", otherSession(index), "0");
            ran("reset statement_timeout");

            // REINDEX with the option switched off, however the value is written, is a statement of the transaction
            {
                const QString file = "select relfilenode from pg_class where oid = 'public." + t + "_x'::regclass";
                ran("create index " + t + "_x on public." + t + " (x)");
                commit();
                ended();
                for (const QString &value : { QString("0"), QString("'off'"), QString("false") })
                {
                    const QString before = otherSession(file);
                    const bool started = ran("reindex (concurrently " + value + ") index public." + t + "_x");
                    const bool held = sheet->hasTransaction();
                    const QString during = otherSession(file);
                    rollBack(sheet);
                    ended();
                    const QString after = otherSession(file);
                    bool number = false;
                    if (!started || !held || before.toLongLong(&number) <= 0 || !number || during != before || after != before)
                        wrong << QString("part 6: REINDEX (CONCURRENTLY %1): ran %2, transaction open %3, the index's file %4 before, %5 for another "
                                         "session meanwhile, %6 after the rollback").arg(value).arg(started).arg(held).arg(before, during, after);
                }
                // and switched on by a number: outside a transaction, done at once
                const QString before = otherSession(file);
                readGridsToEnd();
                ran("set statement_timeout = '20s'");
                const bool started = ran("reindex (concurrently 1) index public." + t + "_x");
                open(false);
                const QString after = otherSession(file);
                if (!started || after == before || after.toLongLong() <= 0 || before.toLongLong() <= 0)
                    wrong << QString("part 6: REINDEX (CONCURRENTLY 1): ran %1, the index's file %2 before, %3 after").arg(started).arg(before, after);
                ran("reset statement_timeout");
                ran("drop index public." + t + "_x");
                commit();
                ended();
            }

            part = 7;   // with auto commit: committed at once
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
            ran("create index " + t + "_x on public." + t + " (x)");
            ended();
            expect("the index, auto commit", otherSession(index), "1");
            ran("drop table public." + t);
            ended();
            expect("the table dropped, auto commit", otherSession(exists), "0");
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, autoBefore);
            if (sheet->hasTransaction())
                rollBack(sheet);
            otherSession("drop table if exists public." + t);
            expect("tables of the name at the end", otherSession(exists), "0");
            step("SQL Editor, PostgreSQL: DDL waits for Commit, Rollback undoes it, it commits nothing that waited before it, one that fails leaves "
                 "the rest, a command for outside a transaction is not sent while work waits, and with auto commit DDL is committed at once",
                 wrong.isEmpty(), wrong.join(" | "));
        }

        // "Auto commit": the commit belongs to the statement's result. One
        // that fails is the result, in the status line, in Messages and for
        // the assistant; one that works leaves nothing waiting.
        {
            const QString t = name("TORA_AUTO_COMMIT");
            const auto sqlRun = [&](const QStringList &statements)
            {
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    for (const QString &sql : statements)
                    {
                        toQuery query(session, sql, toQueryParams());
                        query.eof();
                    }
                    session->commit();
                }
                catch (const QString &said)
                {
                    return said;
                }
                return QString();
            };
            const QString dropIt = m_oracle ? "begin execute immediate 'drop table " + t + " purge'; exception when others then null; end;" : "drop table if exists " + t;
            sqlRun({ dropIt });
            const QString made = sqlRun({ "create table " + t + " (id integer primary key, u integer"
                                          + (m_mysql ? QString() : ", constraint " + t + "_u unique (u) deferrable initially deferred") + ")",
                                          "insert into " + t + " values (1, 10)", "insert into " + t + " values (2, 20)" });
            const QString u = "select u from " + t + " where id = 1";
            QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
            const auto status = [&]() { return main && main->statusBar() ? main->statusBar()->currentMessage().simplified() : QString(); };
            const auto logged = [&](const QString &part)
            {
                QStringList found;
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = 0; j < list->topLevelItemCount(); ++j)
                                    if (list->topLevelItem(j)->text(0).contains(part))
                                        found << list->topLevelItem(j)->text(1).simplified().left(90);
                return found;
            };
            const auto calm = [&]()
            {
                waitRan(sheet, 30);
                // the failure is told in the window of warnings too: read, taken away
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            message->Message->clear();
                            message->hide();
                        }
            };
            const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool);
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
            // a commit that works
            run("update " + t + " set u = 12 where id = 1");
            calm();
            const bool saved = otherSession(u) == "12" && !sheet->hasTransaction() && logged("set u = 12").size() == 1
                               && logged("set u = 12").first().contains("1 row");
            const QString savedSaid = QString("another session reads %1, transaction open: %2, Messages %3").arg(otherSession(u)).arg(sheet->hasTransaction())
                                      .arg(logged("set u = 12").join(" / "));
            // one made to fail
            qputenv("TORA_TEST_AUTO_COMMIT_FAILS", "1");
            run("update " + t + " set u = 13 where id = 1");
            calm();
            const QString failedStatus = status();
            const QStringList failedLog = logged("set u = 13");
            // and for the assistant
            bool told = false, toldError = false;
            QString toldText;
            sheet->runForAssistant("update " + t + " set u = 14 where id = 1", toSyntaxAnalyzer::DML, [&](bool error, const QString &message)
            {
                told = true;
                toldError = error;
                toldText = message;
            });
            waitUntil([&] { return told; }, 20);
            calm();
            qunsetenv("TORA_TEST_AUTO_COMMIT_FAILS");
            if (sheet->hasTransaction())
                rollBack(sheet);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            step("SQL Editor, auto commit: a commit that fails is the statement's result, in the status line, in Messages and for the assistant",
                 made.isEmpty() && saved && failedStatus.contains("commit after it") && failedLog.size() == 1 && failedLog.first().contains("commit after it")
                 && told && toldError && toldText.contains("commit after it") && otherSession(u) == "12",
                 QString("%1 a commit that works: %2; made to fail: status [%3], Messages [%4]; the assistant was told: %5 error %6 [%7]; another session reads %8")
                 .arg(made.left(100), savedSaid, failedStatus.left(120), failedLog.join(" / ")).arg(told).arg(toldError).arg(toldText.simplified().left(90), otherSession(u)));
            if (!m_mysql)
            {
                // the database's own refusal: a constraint it looks at when the commit comes
                run("update " + t + " set u = 20 where id = 1");
                calm();
                const QString refusedStatus = status();
                const QStringList refusedLog = logged("set u = 20");
                if (sheet->hasTransaction())
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                step("SQL Editor, auto commit: a commit the database refuses for a deferred constraint is not followed by \"1 row processed\"",
                     refusedLog.size() == 1 && refusedLog.first().contains("commit after it") && !refusedLog.first().contains("processed")
                     && refusedStatus.contains("commit after it") && otherSession(u) == "12" && !sheet->hasTransaction(),
                     QString("status [%1], Messages [%2], another session reads %3").arg(refusedStatus.left(160), refusedLog.join(" / "), otherSession(u)));
            }
            {
                // The assistant's execute_statement says what became of the
                // statement: committed by "auto commit" or waiting, as
                // another session finds it; a commit that fails is its error.
                const QVariant autoWas = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool);
                QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                const toAssistantTool *tool = toAssistantTools::find("execute_statement");
                QStringList wrong;
                // the user agrees to what TOra asks about: a change that auto commit commits, a DROP
                QTimer agrees;
                connect(&agrees, &QTimer::timeout, this, [this]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); m_answersOwn && box && box->isVisible() && box->property("assistantGate").toBool())
                            for (QAbstractButton *button : box->buttons())
                                if (box->buttonRole(button) == QMessageBox::ActionRole && button->text().remove('&') == "Run it")
                                    return button->click();
                });
                agrees.start(50);
                const auto execute = [&](const QString &sql)
                {
                    const QScopedValueRollback<bool> own(m_answersOwn, true);
                    QJsonObject result;
                    bool answered = false;
                    if (tool)
                        tool->run(QJsonObject { { "sql", sql }, { "reason", "smoke test" } }, *session, [&](const QJsonObject &given) { result = given; answered = true; });
                    waitUntil([&] { return answered; }, 30);
                    calm();
                    if (!answered)
                        result.insert("error", "no answer");
                    return result;
                };
                const auto brief = [](const QJsonObject &answer)
                {
                    return QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(260);
                };
                const auto judge = [&](const QString &what, const QJsonObject &answer, const QJsonValue &committed, const QString &others, const QString &othersWanted, bool open)
                {
                    const bool is = sheet->hasTransaction();
                    if (!answer.value("ran").toBool() || answer.value("committed") != committed || others != othersWanted || is != open)
                        wrong << QString("%1: another session reads %2 (wanted %3), transaction open %4 (wanted %5), answer %6")
                                 .arg(what, others, othersWanted).arg(is).arg(open).arg(brief(answer));
                };
                if (sheet->hasTransaction())
                    rollBack(sheet);
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                QJsonObject answer = execute("update " + t + " set u = 31 where id = 1");
                judge("a change, auto commit off", answer, false, otherSession(u), "12", true);
                rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                answer = execute("update " + t + " set u = 32 where id = 1");
                judge("a change, auto commit on", answer, true, otherSession(u), "32", false);
                if (!answer.value("note").toString().contains("auto commit"))
                    wrong << "a change, auto commit on: the note does not name the setting: " + brief(answer);
                // the commit made to fail: the answer is an error that says so, and nothing is committed
                qputenv("TORA_TEST_AUTO_COMMIT_FAILS", "once");
                answer = execute("update " + t + " set u = 33 where id = 1");
                qunsetenv("TORA_TEST_AUTO_COMMIT_FAILS");
                if (!answer.value("error").toString().contains("commit after it") || answer.contains("committed") || otherSession(u) != "32")
                    wrong << QString("a change whose commit fails: another session reads %1, answer %2").arg(otherSession(u), brief(answer));
                if (sheet->hasTransaction())
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                if (!m_pg)
                {
                    // Oracle, MySQL: DDL commits what waits in its session. With a change
                    // of the user's waiting it is not sent: the change stays theirs to end.
                    const QString made = t + "_made";
                    const QString there = m_oracle ? "select count(*) from user_tables where table_name = upper('" + made + "')"
                                                   : "select count(*) from information_schema.tables where table_schema = database() and table_name = '" + made + "'";
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    execute("update " + t + " set u = 35 where id = 1");
                    answer = execute("create table " + made + " (x integer)");
                    if (!answer.value("error").toString().contains("uncommitted work") || !sheet->hasTransaction()
                            || otherSession(there) != "0" || otherSession(u) != "32")
                        wrong << QString("DDL with a change waiting: transaction open %1, another session reads %2 and counts %3 tables, answer %4")
                                 .arg(sheet->hasTransaction()).arg(otherSession(u), otherSession(there), brief(answer));
                    rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    // nothing waits: the same statement runs
                    answer = execute("create table " + made + " (x integer)");
                    if (!answer.value("ran").toBool() || otherSession(there) != "1")
                        wrong << "DDL with nothing waiting: " + brief(answer);
                    execute("drop table " + made);
                    if (otherSession(there) != "0")
                        wrong << "the table made for the step is still there";
                }
                if (m_pg)
                {
                    const QString made = t + "_made";
                    const QString there = "select count(*) from pg_tables where tablename = '" + made + "'";
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    answer = execute("create table " + made + " (x integer)");
                    judge("DDL, auto commit off", answer, false, otherSession(there), "0", true);
                    // work waits: a command for outside a transaction is not sent, and the answer says why
                    answer = execute("vacuum " + t);
                    if (!answer.value("error").toString().contains("cannot run while a transaction is open") || !sheet->hasTransaction())
                        wrong << QString("VACUUM with DDL waiting: transaction open %1, answer %2").arg(sheet->hasTransaction()).arg(brief(answer));
                    rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    if (otherSession(there) != "0")
                        wrong << "DDL, auto commit off, rolled back: the table is there";
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                    answer = execute("create table " + made + " (x integer)");
                    judge("DDL, auto commit on", answer, true, otherSession(there), "1", false);
                    // a row waits, then DDL with auto commit: both are committed, and the answer says so
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    execute("update " + t + " set u = 34 where id = 1");
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                    answer = execute("drop table " + made);
                    judge("DDL with a change waiting, auto commit on", answer, true, otherSession(there) + "/" + otherSession(u), "0/34", false);
                    answer = execute("vacuum " + t);
                    judge("VACUUM, nothing waiting", answer, true, "-", "-", false);
                    otherSession("drop table if exists " + made);
                }
                // two definitions one right after the other: the local index learns of both
                {
                    toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
                    if (tool && indexer.index())
                    {
                        const QString a = m_pg ? "tora_ix_quick_a" : "TORA_IX_QUICK_A", b = m_pg ? "tora_ix_quick_b" : "TORA_IX_QUICK_B";
                        // the second is sent the moment the first has answered: the index still reads for the first
                        int answers = 0;
                        QStringList errors;
                        for (const QString &name : { a, b })
                        {
                            const int before = answers;
                            tool->run(QJsonObject { { "sql", "create table " + name + " (id integer)" }, { "reason", "smoke test" } }, *session,
                                      [&](const QJsonObject &given) { ++answers; errors << given.value("error").toString(); });
                            waitUntil([&] { return answers > before; }, 30);
                        }
                        waitUntil([&] { return !indexer.busy(); }, 30);
                        wait(300);
                        waitUntil([&] { return !indexer.busy(); }, 30);
                        QStringList found;
                        for (const QString &name : { a, b })
                            for (const toMetadataIndex::Object &each : indexer.index()->objects(indexer.ownSchema()))
                                if (each.name.compare(name, Qt::CaseInsensitive) == 0)
                                    found << name;
                        if (found.size() != 2)
                            wrong << QString("two tables made one after the other, the index holds [%1], answers %2 [%3]").arg(found.join(", ")).arg(answers).arg(errors.join("|").left(120));
                        for (const QString &name : { a, b })
                            execute("drop table " + name);
                    }
                }
                // what the assistant writes below a statement that ends in a comment is a statement of its own
                {
                    const QString kept = sheet->editor()->text();
                    const QString from = m_oracle ? " from dual" : "";
                    QStringList split;
                    for (const QString &aboveIt : { "select 1 as a" + from + " -- trailing comment", "select 1 as a" + from + " -- done;" })
                    {
                        // (run as it stands: only then is its end TOra's to write)
                        sheet->editor()->setText(aboveIt);
                        sheet->editor()->setCursorPosition(0, 3);
                        trigger(sheet, "Execute current statement");
                        waitRan(sheet, 30);
                        calm();
                        session->proposeSql("select 2 as b" + from, QString());
                        const toScriptSplit::Dialect cut = m_mysql ? toScriptSplit::MySql : m_pg ? toScriptSplit::Postgres : toScriptSplit::Oracle;
                        QStringList parts;
                        for (const toScriptSplit::Statement &each : toScriptSplit::splitUnrun(sheet->editor()->text(), cut, sheet->textModes()))
                            parts << toScriptSplit::bare(each.sql, cut).simplified().toUpper();
                        split << parts.join(" || ");
                    }
                    sheet->editor()->setText(kept);
                    const QString one = QString("select 1 as a" + from).toUpper(), two = QString("select 2 as b" + from).toUpper();
                    if (split.size() != 2 || !split.at(0).startsWith(one) || !split.at(0).endsWith("|| " + two)
                            || !split.at(1).startsWith(one) || !split.at(1).endsWith("|| " + two)
                            || split.at(0).count("||") != 1 || split.at(1).count("||") != 1)
                        wrong << "below a statement ending in a comment: [" + split.join("] [") + "]";
                }
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, autoWas);
                delete session.data();
                if (sheet->hasTransaction())
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                run("update " + t + " set u = 12 where id = 1");
                waitRan(sheet, 30);
                calm();
                const QString restored = status();
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, autoWas);
                if (otherSession(u) != "12")
                    wrong << QString("the row put back: [%1], another session reads %2").arg(restored.left(120), otherSession(u));
                step("Assistant, execute_statement: its answer says whether the statement was committed, as another session finds it, with auto commit "
                     "on and off, a commit that fails is its error, and DDL that would commit the user's waiting change is not sent",
                     tool && wrong.isEmpty(), tool ? wrong.join(" | ") : QString("no such tool"));
            }
            {
                // Several statements selected: each is committed for what it
                // is itself, whatever Execute ran last, and one whose commit
                // fails ends the run.
                const QString dual = m_oracle ? " from dual" : "";
                const auto selected = [&](const QString &text)
                {
                    sheet->editor()->setText(text);
                    sheet->editor()->selectAll();
                    sheet->editor()->setFocus();
                    QCoreApplication::processEvents();
                    // taken when it is said: it stays for five seconds only, and
                    // the line is another's to use after
                    QString result;
                    const QMetaObject::Connection heard = connect(main->statusBar(), &QStatusBar::messageChanged, this, [&](const QString &line)
                    {
                        if (line.contains("selected statements ran"))
                            result = line.simplified();
                    });
                    trigger(sheet, "Execute current statement");
                    wait(100);
                    waitUntil([&]() { return !toQuestion::open(); }, 20);
                    const QString said = status();
                    calm();
                    disconnect(heard);
                    sheet->editor()->setModified(false);
                    return result.isEmpty() ? said : result;
                };
                const auto held = [&](const QString &ids) { return otherSession("select count(*) from " + t + " where id in (" + ids + ")"); };
                // the last statement of Execute was a query
                run("select 1 a" + dual);
                calm();
                const QString afterQuery = selected("insert into " + t + " values (5, 50);\ninsert into " + t + " values (6, 60);\n");
                const QString afterQueryHeld = held("5, 6");
                const bool afterQueryOpen = sheet->hasTransaction();
                if (afterQueryOpen)
                    rollBack(sheet);
                // it was a change, and the selection only reads
                run("update " + t + " set u = 16 where id = 2");
                calm();
                const QString reads = selected("select 1 a" + dual + ";\nselect 2 b" + dual + ";\n");
                // the first statement's commit is refused: the second is not sent
                qputenv("TORA_TEST_AUTO_COMMIT_FAILS", "once");
                const QString refused = selected("insert into " + t + " values (7, 70);\ninsert into " + t + " values (8, 80);\n");
                const bool taken = !qEnvironmentVariableIsSet("TORA_TEST_AUTO_COMMIT_FAILS");
                qunsetenv("TORA_TEST_AUTO_COMMIT_FAILS");
                const QStringList refusedLog = logged("values (7, 70)");
                const int second = logged("values (8, 80)").size();
                const bool refusedOpen = sheet->hasTransaction();
                if (refusedOpen)
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                const QString refusedHeld = held("7, 8");
                step("SQL Editor, auto commit: each of several selected statements is committed for what it is, and one whose commit fails ends the run",
                     afterQuery.startsWith("All 2 selected statements ran") && afterQueryHeld == "2" && !afterQueryOpen
                     && !reads.contains("failed") && !sheet->hasTransaction()
                     && taken && refused.startsWith("0 of the 2 selected statements ran; statement 1 failed") && refusedLog.size() == 1
                     && refusedLog.first().contains("commit after it") && second == 0 && refusedHeld == "0" && !refusedOpen,
                     QString("after a query, two inserts: [") + afterQuery.left(30) + "], seen by another session: " + afterQueryHeld + ", open: "
                     + QString::number(afterQueryOpen) + "; after a change, two queries: [" + reads.left(24) + "]; first commit refused (asked: "
                     + QString::number(taken) + "): [" + refused.left(54) + "], Messages [" + refusedLog.join(" / ").left(50) + "], the second ran "
                     + QString::number(second) + " times, seen: " + refusedHeld + ", open: " + QString::number(refusedOpen));
                // PostgreSQL: a WITH that writes is committed as an INSERT is, alone
                // and among selected statements; a WITH that only reads commits
                // nothing, also not what waited before it
                if (m_pg)
                {
                    const auto with = [&](int id) { return QString("with x(i) as (select %1) insert into %2 select i, %3 from x").arg(id).arg(t).arg(id * 10); };
                    const QString first = selected(with(21) + ";\nrollback;\n");
                    const QString firstHeld = held("21");
                    run(with(22));
                    calm();
                    const QString aloneHeld = held("22");
                    const bool aloneOpen = sheet->hasTransaction();
                    const QString last = selected("select 1 a;\n" + with(24) + ";\n");
                    const QString lastHeld = held("24");
                    const bool lastOpen = sheet->hasTransaction();
                    // a row that waits, made with the option off
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    run("insert into " + t + " values (23, 230)");
                    calm();
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                    run("with x(i) as (select 1) select i from x");
                    calm();
                    const QString readHeld = held("23");
                    const bool readOpen = sheet->hasTransaction();
                    if (readOpen)
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    step("SQL Editor, auto commit, PostgreSQL: a WITH that inserts is committed, alone, before a ROLLBACK and as the last of a selection; a WITH that reads commits nothing",
                         firstHeld == "1" && aloneHeld == "1" && !aloneOpen && lastHeld == "1" && !lastOpen && readHeld == "0" && readOpen && held("23") == "0",
                         QString("before a ROLLBACK: [%1] kept %2; alone: kept %3, open %4; last of two: [%5] kept %6, open %7; a waiting row after a WITH that reads: seen %8, still open %9")
                         .arg(first.left(40), firstHeld, aloneHeld).arg(aloneOpen).arg(last.left(40), lastHeld).arg(lastOpen).arg(readHeld).arg(readOpen));
                }
                // A WITH that reads commits nothing, whatever its columns are
                // called, whatever its comments and texts say, and with FOR
                // UPDATE: a row that waited goes with a ROLLBACK. %1 makes each
                // statement its own line in Messages.
                {
                    QStringList readsOf;
                    if (m_pg)
                        readsOf << "with x as (select %1 as merge) select merge from x"
                                << "with x as (select %1 as insert, 2 as delete, 3 as update) select insert, delete, update from x"
                                << "with x%1 as (\n  -- update totals\n  select 1 as a /* delete /* insert */ */\n)\nselect a from x%1";
                    else if (m_mysql)
                        readsOf << "with x as (select %1 as `update`) select `update` from x"
                                << "with `delete` as (select %1 as `insert`) select `insert` from `delete`"
                                << "with x%1 as (\n  # update totals\n  select 1 as a\n)\nselect a from x%1"
                                << "with x as (select %1 as a, 'it\\'s 1) update' as b) select a from x";
                    else
                        readsOf << "with x as (select %1 as a, nq'[1) Don't edit 2) Update totals]' as msg from dual) select msg from x"
                                << "with x as (select %1 as a, q'!1) it's 2) delete!' as msg from dual) select msg from x";
                    if (!m_oracle)
                        readsOf << "with x as (select %1 as a) select id from " + t + " where id = 1 for update";
                    QStringList wrong;
                    int id = 31;
                    const auto fresh = [&](const QString &read, int number)
                    {
                        // the statement's own line in Messages, and no failure in it
                        const QString mark = read.section('\n', 0, 0).arg(number).left(24);
                        const QStringList lines = logged(mark);
                        return lines.size() == 1 && !lines.first().contains("rror", Qt::CaseInsensitive) && !lines.first().contains("ORA-")
                               ? QString() : "Messages [" + lines.join(" / ") + "]";
                    };
                    for (const QString &read : readsOf)
                    {
                        // by Execute: the row still waits, and a rollback takes it
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                        const bool put = run(QString("insert into %1 values (%2, %3)").arg(t).arg(id).arg(id * 10)) && waitRan(sheet, 30);
                        calm();
                        const bool waited = put && sheet->hasTransaction() && held(QString::number(id)) == "0";
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                        const bool started = run(read.arg(id));
                        const bool ended = waitRan(sheet, 30);
                        calm();
                        const QString said = fresh(read, id);
                        const QString seen = held(QString::number(id));
                        const bool open = sheet->hasTransaction();
                        if (open)
                            rollBack(sheet);
                        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                        const QString after = held(QString::number(id));
                        if (!waited || !started || !ended || !said.isEmpty() || seen != "0" || !open || after != "0")
                            wrong << QString("Execute of [%1]: the row waited %2, the read started %3 ended %4 %5, seen by another session %6, still open %7, after ROLLBACK %8")
                                     .arg(read.arg(id).simplified().left(50)).arg(waited).arg(started).arg(ended).arg(said, seen).arg(open).arg(after);
                        ++id;
                        // among selected statements, a ROLLBACK after it
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                        const bool putToo = run(QString("insert into %1 values (%2, %3)").arg(t).arg(id).arg(id * 10)) && waitRan(sheet, 30);
                        calm();
                        const bool waitedToo = putToo && sheet->hasTransaction() && held(QString::number(id)) == "0";
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                        const QString both = selected(read.arg(id) + ";\nrollback;\n");
                        const QString afterBoth = held(QString::number(id));
                        const bool openBoth = sheet->hasTransaction();
                        if (openBoth)
                            rollBack(sheet);
                        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                        if (!waitedToo || !both.startsWith("All 2 selected statements ran") || afterBoth != "0" || openBoth)
                            wrong << QString("[%1] and ROLLBACK selected: the row waited %2, said [%3], seen by another session after it %4, open %5")
                                     .arg(read.arg(id).simplified().left(50)).arg(waitedToo).arg(both.left(50), afterBoth).arg(openBoth);
                        ++id;
                    }
                    // and a WITH that writes is still committed: seen by the other session, nothing left open
                    QStringList writes; // statement, then the other session's count that must be 1
                    if (m_pg)
                        writes << "with x as (insert into " + t + " values (61, 610) returning id) select id from x" << "61"
                               << "with changed as (\n  with src(v) as (values (62))\n  insert into " + t + " select v, v * 10 from src returning id\n)\nselect * from changed" << "62"
                               << "with x as (select 63 as id) -- totals\ninsert into " + t + " select id, 630 from x" << "63";
                    else if (m_mysql)
                        writes << "with x as (select 41 as `select`) update " + t + " set u = 77 where id = 1" << "u77"
                               << "with x as (select 1 as a) # totals\nupdate " + t + " set u = 78 where id = 1" << "u78";
                    for (qsizetype i = 0; i + 1 < writes.size(); i += 2)
                    {
                        const bool started = run(writes.at(i));
                        const bool ended = waitRan(sheet, 30);
                        calm();
                        const QString key = writes.at(i + 1);
                        const QString written = key.startsWith('u') ? otherSession("select count(*) from " + t + " where id = 1 and u = " + key.mid(1)) : held(key);
                        if (!started || !ended || written != "1" || sheet->hasTransaction())
                            wrong << QString("a WITH that writes [%1]: started %2 ended %3, seen by another session %4, open %5 [%6]")
                                     .arg(writes.at(i).simplified().left(50)).arg(started).arg(ended).arg(written).arg(sheet->hasTransaction()).arg(status().left(60));
                        if (sheet->hasTransaction())
                            rollBack(sheet);
                        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    }
                    step("SQL Editor, auto commit: a WITH that reads, whatever its names, comments and texts say and with FOR UPDATE, commits nothing that waited, by Execute and among selected statements; one that writes is committed",
                         wrong.isEmpty(), wrong.join(" | "));
                }
                // MySQL: with NO_BACKSLASH_ESCAPES in the tab's session a backslash
                // ends no text. Statements are read as that session reads them,
                // while the mode is on and after it is taken away again.
                if (m_mysql)
                {
                    QStringList wrong;
                    const auto waiting = [&](int id)
                    {
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                        const bool put = run(QString("insert into %1 values (%2, %3)").arg(t).arg(id).arg(id * 10)) && waitRan(sheet, 30);
                        calm();
                        const bool waited = put && sheet->hasTransaction() && held(QString::number(id)) == "0";
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                        return waited;
                    };
                    const auto ran = [&](const QString &sql) { const bool started = run(sql); const bool ended = waitRan(sheet, 30); calm(); return started && ended; };
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    const bool kept = ran("set @tora_mode = @@session.sql_mode");
                    // not a plain text: the provider asks the session what it has now
                    const bool set = ran("set session sql_mode = concat(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES')");
                    const int modesOn = sheet->textModes();
                    if (!kept || !set || !(modesOn & toScriptSplit::NoBackslashEscapes) || (modesOn & toScriptSplit::ModesUnknown))
                        wrong << QString("the mode set: saved %1, set %2, the tab's modes %3").arg(kept).arg(set).arg(modesOn);
                    // a WITH that reads, whose text ends in a backslash
                    const bool waited = waiting(71);
                    const bool read = ran("with x as (select 'C:\\' as a, ') update' as b) select a, b from x");
                    const QString readSeen = held("71");
                    const bool readOpen = sheet->hasTransaction();
                    if (!waited || !read || readSeen != "0" || !readOpen)
                        wrong << QString("mode on, a WITH that reads: the row waited %1, ran %2, seen by another session %3, still open %4 [%5]")
                                 .arg(waited).arg(read).arg(readSeen).arg(readOpen).arg(status().left(80));
                    // the assistant: the COMMIT behind such a text is seen
                    {
                        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                        const int assistantModes = session->textModes();
                        QJsonObject result;
                        bool answered = false;
                        if (const toAssistantTool *tool = toAssistantTools::find("run_script"))
                        {
                            const toAssistantTools::TextModes reading(assistantModes);
                            tool->run(QJsonObject { { "script", "select 'C:\\'; commit; select '\\';\n" }, { "reason", "smoke test" } },
                                      *session, [&](const QJsonObject &given) { result = given; answered = true; });
                        }
                        waitUntil([&] { return answered; }, 30);
                        calm();
                        QJsonObject query;
                        bool queryAnswered = false;
                        if (const toAssistantTool *tool = toAssistantTools::find("run_query"))
                            tool->run(QJsonObject { { "sql", "select 'C:\\'; delete from " + t + " where id = 2; select '\\'" } },
                                      *session, [&](const QJsonObject &given) { query = given; queryAnswered = true; });
                        waitUntil([&] { return queryAnswered; }, 30);
                        delete session.data();
                        const QString said = result.value("error").toString(), querySaid = query.value("error").toString();
                        if (!answered || !said.contains("committing and rolling back") || held("71") != "0" || !sheet->hasTransaction()
                            || !(assistantModes & toScriptSplit::NoBackslashEscapes))
                            wrong << QString("mode on, run_script with a COMMIT behind a text: answered %1 [%2], the row seen by another session %3, open %4, modes %5")
                                     .arg(answered).arg(said.isEmpty() ? QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(120) : said.left(120),
                                          held("71")).arg(sheet->hasTransaction()).arg(assistantModes);
                        if (!queryAnswered || !querySaid.contains("sql_mode") || otherSession("select count(*) from " + t + " where id = 2") != "1")
                            wrong << QString("run_query with a DELETE behind a text: answered %1 [%2], row 2 there: %3")
                                     .arg(queryAnswered).arg(querySaid.isEmpty() ? QString::fromUtf8(QJsonDocument(query).toJson(QJsonDocument::Compact)).left(120) : querySaid.left(120),
                                          otherSession("select count(*) from " + t + " where id = 2"));
                    }
                    // Run Script: two statements, the first with such a text
                    {
                        sheet->editor()->setText("select 'C:\\' as a;\nupdate " + t + " set u = 81 where id = 2;\n");
                        sheet->editor()->setFocus();
                        QCoreApplication::processEvents();
                        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
                        wait(100);
                        waitUntil([&]() { return !toQuestion::open() && !sheet->working(); }, 30);
                        calm();
                        sheet->editor()->setModified(false);
                        const QStringList first = logged("select 'C:\\' as a"), second = logged("set u = 81");
                        if (first.isEmpty() || second.size() != 1 || first.join(' ').contains("rror", Qt::CaseInsensitive)
                            || !second.first().contains("1 row"))
                            wrong << QString("mode on, Run Script of two statements: Messages [%1] and [%2]").arg(first.join(" / "), second.join(" / "));
                    }
                    // a WITH that writes, with such a text, is committed
                    const bool wrote = ran("with x as (select 'C:\\' as a) update " + t + " set u = 79 where id = 1");
                    const QString wroteSeen = otherSession("select count(*) from " + t + " where id = 1 and u = 79");
                    const bool wroteOpen = sheet->hasTransaction();
                    if (!wrote || wroteSeen != "1" || wroteOpen)
                        wrong << QString("mode on, a WITH that updates: ran %1, seen by another session %2, open %3 [%4]").arg(wrote).arg(wroteSeen).arg(wroteOpen).arg(status().left(80));
                    // the mode taken away: a backslash escapes again
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    const bool back = ran("set session sql_mode = @tora_mode");
                    const int modesOff = sheet->textModes();
                    if (!back || (modesOff & (toScriptSplit::NoBackslashEscapes | toScriptSplit::ModesUnknown)))
                        wrong << QString("the mode taken away: ran %1, the tab's modes %2").arg(back).arg(modesOff);
                    const bool waitedOff = waiting(72);
                    const bool readOff = ran("with x as (select 'it\\'s 1) update' as b) select b from x");
                    const QString readOffSeen = held("72");
                    const bool readOffOpen = sheet->hasTransaction();
                    if (!waitedOff || !readOff || readOffSeen != "0" || !readOffOpen)
                        wrong << QString("mode off, a WITH that reads: the row waited %1, ran %2, seen by another session %3, still open %4")
                                 .arg(waitedOff).arg(readOff).arg(readOffSeen).arg(readOffOpen);
                    const bool wroteOff = ran("with x as (select 'a\\') ' as a) update " + t + " set u = 80 where id = 1");
                    const QString wroteOffSeen = otherSession("select count(*) from " + t + " where id = 1 and u = 80");
                    const bool wroteOffOpen = sheet->hasTransaction();
                    if (!wroteOff || wroteOffSeen != "1" || wroteOffOpen)
                        wrong << QString("mode off, a WITH that updates: ran %1, seen by another session %2, open %3").arg(wroteOff).arg(wroteOffSeen).arg(wroteOffOpen);
                    ran("delete from " + t + " where id in (71, 72)");
                    if (sheet->hasTransaction())
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    step("SQL Editor, MySQL with NO_BACKSLASH_ESCAPES in the tab's session: a text that ends in a backslash ends there, for auto commit, "
                         "Run Script and the assistant; with the mode taken away a backslash escapes again",
                         wrong.isEmpty(), wrong.join(" | "));
                }
                // MySQL: ANSI_QUOTES alone (a backslash in a quoted name is a
                // character), a mode that EXECUTE sets, and a script that
                // changes the mode on its way.
                if (m_mysql)
                {
                    QStringList wrong;
                    const auto ran = [&](const QString &sql) { const bool started = run(sql); const bool ended = waitRan(sheet, 30); calm(); return started && ended; };
                    const auto waiting = [&](int id)
                    {
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                        const bool put = ran(QString("insert into %1 values (%2, %3)").arg(t).arg(id).arg(id * 10));
                        const bool waited = put && sheet->hasTransaction() && held(QString::number(id)) == "0";
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                        return waited;
                    };
                    const auto script = [&](const QString &text)
                    {
                        sheet->editor()->setText(text);
                        sheet->editor()->setFocus();
                        QCoreApplication::processEvents();
                        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
                        wait(100);
                        waitUntil([&]() { return !toQuestion::open() && !sheet->working(); }, 30);
                        calm();
                        sheet->editor()->setModified(false);
                    };
                    const auto clean = [&](const QStringList &lines) { return !lines.isEmpty() && !lines.join(' ').contains("rror", Qt::CaseInsensitive); };
                    const QString reads = "with x as (select 1 as \"C:\\\", 2 as \") update\") select * from x";
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    const bool kept = ran("set @tora_mode_2 = @@session.sql_mode");
                    const bool ansi = ran("set session sql_mode = 'ANSI_QUOTES'");
                    const int modesAnsi = sheet->textModes();
                    if (!kept || !ansi || modesAnsi != toScriptSplit::AnsiQuotes)
                        wrong << QString("ANSI_QUOTES set: saved %1, set %2, the tab's modes %3").arg(kept).arg(ansi).arg(modesAnsi);
                    bool waited = waiting(73);
                    const bool read = ran(reads);
                    if (!waited || !read || held("73") != "0" || !sheet->hasTransaction() || !clean(logged("2 as \") update\")")))
                        wrong << QString("ANSI_QUOTES, a WITH that reads: the row waited %1, ran %2, seen by another session %3, open %4 [%5]")
                                 .arg(waited).arg(read).arg(held("73")).arg(sheet->hasTransaction()).arg(logged("2 as \") update\")").join(" / "));
                    const bool wrote = ran("with x as (select 1 as \"C:\\\") update " + t + " set u = \"id\" + 90 where id = 1");
                    if (!wrote || otherSession(u) != "91" || sheet->hasTransaction())
                        wrong << QString("ANSI_QUOTES, a WITH that updates: ran %1, another session reads %2, open %3 [%4]")
                                 .arg(wrote).arg(otherSession(u)).arg(sheet->hasTransaction()).arg(status().left(80));
                    // the same two through Run Script
                    waited = waiting(75);
                    script(reads + ";\n");
                    if (!waited || held("75") != "0" || !sheet->hasTransaction())
                        wrong << QString("ANSI_QUOTES, the reading WITH as a script: the row waited %1, seen by another session %2, open %3").arg(waited).arg(held("75")).arg(sheet->hasTransaction());
                    script("with x as (select 1 as \"C:\\\") update " + t + " set u = \"id\" + 93 where id = 1;\n");
                    if (otherSession(u) != "94" || sheet->hasTransaction())
                        wrong << QString("ANSI_QUOTES, the updating WITH as a script: another session reads %1, open %2").arg(otherSession(u)).arg(sheet->hasTransaction());

                    // a mode that EXECUTE sets, both ways
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    const bool none = ran("set session sql_mode = ''");
                    const bool prepared = ran("prepare tora_mode_on from 'set session sql_mode = ''NO_BACKSLASH_ESCAPES'''");
                    const int afterPrepare = sheet->textModes();
                    const bool executed = ran("execute tora_mode_on");
                    const int afterExecute = sheet->textModes();
                    if (!none || !prepared || !executed || afterPrepare != 0 || afterExecute != toScriptSplit::NoBackslashEscapes)
                        wrong << QString("EXECUTE of a prepared SET: ran %1 %2 %3, the tab's modes after PREPARE %4, after EXECUTE %5")
                                 .arg(none).arg(prepared).arg(executed).arg(afterPrepare).arg(afterExecute);
                    waited = waiting(74);
                    const bool readOn = ran("with x as (select 'C:\\' as a, ') update' as b74) select a, b74 from x");
                    if (!waited || !readOn || held("74") != "0" || !sheet->hasTransaction())
                        wrong << QString("the mode set by EXECUTE, a WITH that reads: the row waited %1, ran %2, seen by another session %3, open %4")
                                 .arg(waited).arg(readOn).arg(held("74")).arg(sheet->hasTransaction());
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    const bool preparedOff = ran("prepare tora_mode_off from 'set session sql_mode = '''''");
                    const bool executedOff = ran("execute tora_mode_off");
                    const int afterOff = sheet->textModes();
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                    const bool readOff = ran("with x as (select 'it\\'s 1) update' as b76) select b76 from x");
                    if (!preparedOff || !executedOff || afterOff != 0 || !readOff || held("74") != "0" || !sheet->hasTransaction())
                        wrong << QString("the mode taken away by EXECUTE, a WITH that reads: ran %1 %2 %3, modes %4, the row seen by another session %5, open %6")
                                 .arg(preparedOff).arg(executedOff).arg(readOff).arg(afterOff).arg(held("74")).arg(sheet->hasTransaction());
                    if (sheet->hasTransaction())
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);

                    // a script that changes the mode on its way, in a form that is not read ahead
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    script("set session sql_mode = concat(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES');\nselect 'C:\\' as path77;\nupdate " + t + " set u = 77 where id = 2;\n");
                    const QStringList path = logged("as path77"), update77 = logged("set u = 77");
                    if (!clean(path) || path.join(' ').contains("update") || !clean(update77) || !update77.join(' ').contains("1 row")
                        || sheet->textModes() != toScriptSplit::NoBackslashEscapes)
                        wrong << QString("a script that sets NO_BACKSLASH_ESCAPES by an expression: Messages [%1] and [%2], modes %3")
                                 .arg(path.join(" / "), update77.join(" / ")).arg(sheet->textModes());
                    script("set session sql_mode = replace(@@session.sql_mode, 'NO_BACKSLASH_ESCAPES', '');\nselect 'it\\'s; done' as value78;\nupdate " + t + " set u = 78 where id = 2;\n");
                    const QStringList value = logged("as value78"), update78 = logged("set u = 78");
                    if (!clean(value) || !clean(update78) || !update78.join(' ').contains("1 row") || sheet->textModes() != 0)
                        wrong << QString("a script that takes NO_BACKSLASH_ESCAPES away by an expression: Messages [%1] and [%2], modes %3")
                                 .arg(value.join(" / "), update78.join(" / ")).arg(sheet->textModes());
                    if (sheet->hasTransaction())
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    // the mode set in a comment the server runs by its version
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                    script("/*!40101 SET SESSION sql_mode = 'NO_BACKSLASH_ESCAPES' */;\nselect 'C:\\' as path79;\nupdate " + t + " set u = 79 where id = 2;\n");
                    const QStringList path79 = logged("as path79"), update79 = logged("set u = 79");
                    if (!clean(path79) || path79.join(' ').contains("update") || !clean(update79) || !update79.join(' ').contains("1 row")
                        || sheet->textModes() != toScriptSplit::NoBackslashEscapes)
                        wrong << QString("a script that sets the mode in an executable comment: Messages [%1] and [%2], modes %3")
                                 .arg(path79.join(" / "), update79.join(" / ")).arg(sheet->textModes());
                    if (sheet->hasTransaction())
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    // A mode set by an expression leaves the rest of a script to be cut
                    // once it has run. Read without backslash escapes, a statement in that
                    // rest has no written end above a routine: nothing of the script runs,
                    // in any form of running it, and the refusal names both lines.
                    {
                        ran("set session sql_mode = ''");
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                        const auto output = [&]()
                        {
                            QPlainTextEdit *box = sheet->findChild<QPlainTextEdit*>("scriptOutput");
                            return box ? box->toPlainText().simplified() : QString();
                        };
                        const auto routine = [&](const QString &name)
                        {
                            return otherSession("select count(*) from information_schema.routines where routine_schema = database() and routine_name = '" + name + "'");
                        };
                        const QString unended =
                            "set session sql_mode = concat('NO_BACKSLASH_', 'ESCAPES');\n" // 1
                            "select 'C:\\' as path94;\n"                                     // 2
                            "select 94 as marker94\n"                                        // 3
                            "\n"                                                             // 4
                            "create procedure tora_no_such_p94()\n"                          // 5
                            "begin\n"                                                        // 6
                            " select 1;\n"                                                   // 7
                            "end;\n";                                                        // 8
                        QStringList wrongHere;
                        const auto sent = [&](const QString &marker) { return (logged("path" + marker) + logged("marker" + marker) + logged("concat('NO_BACKSLASH_")).join(" / "); };
                        // Run Script
                        script(unended);
                        const QString f5 = output();
                        if (!f5.startsWith("Not run: nothing ends the statement at line 3, and a block or routine begins at line 5")
                            || !sent("94").isEmpty() || routine("tora_no_such_p94") != "0")
                            wrongHere << QString("Run Script: output [%1], sent [%2], routine made %3").arg(f5.left(120), sent("94").left(120), routine("tora_no_such_p94"));
                        // the same lines selected, two lines down in the editor: both lines named as the editor counts them
                        sheet->editor()->setText("\n\n" + unended);
                        sheet->editor()->setSelection(2, 0, 10, 0);
                        sheet->editor()->setFocus();
                        QCoreApplication::processEvents();
                        QMetaObject::invokeMethod(sheet, "slotExecute");
                        wait(100);
                        waitUntil([&]() { return !toQuestion::open() && !sheet->working(); }, 30);
                        calm();
                        const QString selected = status();
                        sheet->editor()->setModified(false);
                        if (!selected.startsWith("Not run: nothing ends the statement at line 5, and a block or routine begins at line 7")
                            || !sent("94").isEmpty() || routine("tora_no_such_p94") != "0")
                            wrongHere << QString("the lines selected: status [%1], sent [%2], routine made %3").arg(selected.left(120), sent("94").left(120), routine("tora_no_such_p94"));
                        // two changes of the mode, the second in the rest the first leaves undecided
                        script("set session sql_mode = concat('ANSI_', 'QUOTES');\n"
                               "select 'C:\\' as path95;\n"
                               "set session sql_mode = concat('NO_BACKSLASH_', 'ESCAPES');\n"
                               "select 'D:\\' as path96;\n"
                               "select 95 as marker95\n"
                               "\n"
                               "create procedure tora_no_such_p95()\n"
                               "begin\n"
                               " select 1;\n"
                               "end;\n");
                        const QString twice = output();
                        if (!twice.startsWith("Not run: nothing ends the statement at line") || !twice.contains("begins at line 7")
                            || !sent("95").isEmpty() || !logged("path96").isEmpty() || routine("tora_no_such_p95") != "0")
                            wrongHere << QString("two changes of the mode: output [%1], sent [%2], routine made %3").arg(twice.left(120), sent("95").left(120), routine("tora_no_such_p95"));
                        // more changes of the mode than can be read ahead every way: refused, nothing sent
                        {
                            QString many;
                            for (int i = 0; i < 12; ++i)
                                many += "set session sql_mode = concat('NO_BACKSLASH_', 'ESCAPES');\nselect 'C:\\' as path98;\n";
                            script(many + "select 98 as marker98;\n");
                            const QString tooMany = output();
                            if (!tooMany.startsWith("Not run: the script changes sql_mode so often") || !logged("path98").isEmpty() || !logged("marker98").isEmpty())
                                wrongHere << QString("twelve changes of the mode: output [%1], sent [%2]").arg(tooMany.left(120), (logged("path98") + logged("marker98")).join(" / ").left(120));
                        }
                        // its ; written, the same script runs, and the routine is made
                        ran("set session sql_mode = ''");
                        QString ended = unended;
                        ended.replace("marker94\n", "marker94;\n").replace("tora_no_such_p94", "tora_ended_p97").replace("path94", "path97").replace("marker94", "marker97");
                        script(ended);
                        if (!clean(logged("marker97")) || routine("tora_ended_p97") != "1")
                            wrongHere << QString("its ; written: sent [%1], routine made %2").arg(logged("marker97").join(" / ").left(120), routine("tora_ended_p97"));
                        ran("drop procedure if exists tora_ended_p97");
                        // the mode the steps below begin with
                        ran("set session sql_mode = 'NO_BACKSLASH_ESCAPES'");
                        step("SQL Editor: after a mode set by an expression, a statement with no written end above a routine stops the script before anything runs",
                             wrongHere.isEmpty(), wrongHere.isEmpty() ? QString("Run Script, the lines selected, two changes of the mode, twelve refused; the ; written, it runs") : wrongHere.join("; "));
                    }
                    // the statement at the cursor, blank lines being no end: by the tab's mode, not the login's
                    {
                        const QVariant blankWas = toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::BlankLineEndsStatementBool);
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, false);
                        const auto at = [&](int line)
                        {
                            sheet->editor()->setText("select 'C:\\' as path80;\nselect 80 as second80;\n");
                            sheet->editor()->setCursorPosition(line, 0);
                            QCoreApplication::processEvents();
                            const toSyntaxAnalyzer::statement found = sheet->editor()->currentStatementWaited();
                            sheet->editor()->setModified(false);
                            return QString("%1-%2").arg(found.lineFrom).arg(found.lineTo);
                        };
                        const QString first = at(0), second = at(1);
                        // Execute itself, at a cursor: what it sends is read from Messages
                        const auto execute = [&](const QString &text, int line)
                        {
                            sheet->editor()->setText(text);
                            sheet->editor()->setCursorPosition(line, 0);
                            QCoreApplication::processEvents();
                            QMetaObject::invokeMethod(sheet, "slotExecute");
                            wait(300);
                            waitRan(sheet, 30);
                            calm();
                            sheet->editor()->setModified(false);
                            return status();
                        };
                        // a SET further up that has not run changes nothing for the statement at the cursor
                        sheet->editor()->setText("set session sql_mode='';\nselect 'C:\\' as path85;\nselect 85 as third85;\n");
                        sheet->editor()->setCursorPosition(2, 0);
                        QCoreApplication::processEvents();
                        const QString below = sheet->editor()->currentStatementWaited().sql.simplified();
                        if (below != "select 85 as third85")
                            wrong << "the statement at the cursor under a SET that has not run: [" + below.left(80) + "]";
                        // the mode not known: nothing is sent, the first line least of all, and the reason stays in the status line
                        qputenv("TORA_TEST_TEXT_MODES_UNKNOWN", "1");
                        const QString refused = execute("select 81 as first81;\nselect 'C:\\' as path81;\nselect 82 as third82;\n", 2);
                        const QStringList sent = logged("first81") + logged("path81") + logged("third82");
                        if (!refused.contains("could not be read") || !sent.isEmpty())
                            wrong << QString("Execute with the mode unknown: status [%1], sent [%2]").arg(refused.left(100), sent.join(" / ").left(120));
                        // the first line reads one way whatever the mode: it runs
                        execute("select 86 as first86;\nselect 'C:\\' as path86;\nselect 87 as third87;\n", 0);
                        if (!clean(logged("first86")) || !logged("path86").isEmpty())
                            wrong << "Execute on the first line with the mode unknown: [" + (logged("first86") + logged("path86")).join(" / ").left(120) + "]";
                        qunsetenv("TORA_TEST_TEXT_MODES_UNKNOWN");
                        // a blank line between statements is no statement, and not the first one
                        const QString blank = execute("select 83 as first83;\n\nselect 84 as other84;\n", 1);
                        if (!blank.contains("Nothing to run") || !(logged("first83") + logged("other84")).isEmpty())
                            wrong << QString("Execute on a blank line: status [%1], sent [%2]").arg(blank.left(80), (logged("first83") + logged("other84")).join(" / ").left(120));
                        execute("select 83 as first83;\n\nselect 84 as other84;\n", 2);
                        if (!clean(logged("other84")) || !logged("first83").isEmpty())
                            wrong << "Execute on the line under the blank one: [" + (logged("first83") + logged("other84")).join(" / ").left(120) + "]";
                        ran("set session sql_mode = ''");
                        const QString merged = at(1);
                        if (first != "0-0" || second != "1-1" || !merged.startsWith("0-") || merged == "0-0")
                            wrong << QString("the statement at the cursor: with NO_BACKSLASH_ESCAPES on the tab %1 and %2 (wanted 0-0 and 1-1), "
                                             "without it %3 (wanted both lines)").arg(first, second, merged);
                        // Blank lines ending statements, as a new profile has it: the lines
                        // up to the blank ones are read as a whole before one is chosen
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, true);
                        const auto alone = [&](const QStringList &lines, const QString &other)
                        {
                            return lines.size() == 1 && clean(lines) && !lines.first().contains(other);
                        };
                        // backslashes escape: the second line's string runs on, so the third line is no statement of its own
                        execute("select 88 as first88;\nselect 'C:\\' as path88;\nselect 89 as third89;\n", 2);
                        sheet->editor()->setText("select 88 as first88;\nselect 'C:\\' as path88;\nselect 89 as third89;\n");
                        sheet->editor()->setCursorPosition(2, 0);
                        QCoreApplication::processEvents();
                        const QString runOn = sheet->editor()->currentStatementWaited().sql;
                        sheet->editor()->setModified(false);
                        // sent once, as one statement of both lines (Messages lists it by its first line)
                        if (!runOn.contains("path88") || !runOn.contains("third89") || runOn.contains("first88")
                            || logged("path88").size() != 1 || !logged("first88").isEmpty())
                            wrong << QString("blank lines end statements, backslashes escape: the statement at the third line [%1], sent [%2]")
                                     .arg(runOn.simplified().left(100), (logged("first88") + logged("path88") + logged("third89")).join(" / ").left(160));
                        // a SET alone in the editor is a statement and runs: the one the refusal asks for
                        const QString setSaid = execute("set session sql_mode = 'NO_BACKSLASH_ESCAPES';\n", 0);
                        if (setSaid.contains("Nothing to run") || sheet->textModes() != toScriptSplit::NoBackslashEscapes)
                            wrong << QString("blank lines end statements, a SET alone: status [%1], the tab's modes %2").arg(setSaid.left(80)).arg(sheet->textModes());
                        // they do not escape: three statements, each its own
                        execute("select 90 as first90;\nselect 'C:\\' as path90;\nselect 91 as third91;\n", 2);
                        execute("select 90 as first90;\nselect 'C:\\' as path90;\nselect 91 as third91;\n", 1);
                        if (!alone(logged("third91"), "path90") || !alone(logged("path90"), "third91") || !logged("first90").isEmpty())
                            wrong << QString("blank lines end statements, NO_BACKSLASH_ESCAPES: sent [%1]")
                                     .arg((logged("first90") + logged("path90") + logged("third91")).join(" / ").left(200));
                        // the mode not known: neither the second nor the third line is sent, nor another in their place; the first is
                        qputenv("TORA_TEST_TEXT_MODES_UNKNOWN", "1");
                        const QString third = execute("select 92 as first92;\nselect 'C:\\' as path92;\nselect 93 as third93;\n", 2);
                        const QString middle = execute("select 92 as first92;\nselect 'C:\\' as path92;\nselect 93 as third93;\n", 1);
                        const QStringList sent92 = logged("first92") + logged("path92") + logged("third93");
                        if (!third.contains("could not be read") || !middle.contains("could not be read") || !sent92.isEmpty())
                            wrong << QString("blank lines end statements, the mode unknown: status [%1] and [%2], sent [%3]")
                                     .arg(third.left(60), middle.left(60), sent92.join(" / ").left(120));
                        execute("select 92 as first92;\nselect 'C:\\' as path92;\nselect 93 as third93;\n", 0);
                        if (!alone(logged("first92"), "path92") || !logged("third93").isEmpty())
                            wrong << "blank lines end statements, the mode unknown, the first line: sent ["
                                     + (logged("first92") + logged("path92") + logged("third93")).join(" / ").left(120) + "]";
                        // Format where the statement is refused lays out nothing, not the first line either
                        const QString unformatted = "select    94   as   first94;\nselect 'C:\\' as path94;\nselect 95 as third95;\n";
                        sheet->editor()->setText(unformatted);
                        sheet->editor()->setCursorPosition(2, 0);
                        QCoreApplication::processEvents();
                        QMetaObject::invokeMethod(sheet->editor(), "indentCurrentSql");
                        waitUntil([&]() { return !sheet->editor()->waitsForStatements(); }, 10);
                        QCoreApplication::processEvents();
                        if (sheet->editor()->text() != unformatted || sheet->editor()->isUndoAvailable() || sheet->editor()->hasSelectedText()
                            || !status().contains("could not be read"))
                            wrong << QString("Format at a refused statement: text changed %1, undo %2, selection %3, status [%4]")
                                     .arg(sheet->editor()->text() != unformatted).arg(sheet->editor()->isUndoAvailable())
                                     .arg(sheet->editor()->hasSelectedText()).arg(status().left(60));
                        sheet->editor()->setModified(false);
                        qunsetenv("TORA_TEST_TEXT_MODES_UNKNOWN");
                        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, blankWas);
                    }
                    ran("deallocate prepare tora_mode_on");
                    ran("deallocate prepare tora_mode_off");
                    ran("set session sql_mode = @tora_mode_2");
                    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
                    ran("delete from " + t + " where id in (73, 74, 75)");
                    ran("update " + t + " set u = 12 where id = 1");
                    if (sheet->hasTransaction())
                        rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                    step("SQL Editor, MySQL: with ANSI_QUOTES alone a backslash in a quoted name is a character; a mode set by EXECUTE is the tab's mode; "
                         "a script that changes the mode by an expression or in an executable comment is cut as the session reads it from there on, and so is the statement at the cursor",
                         wrong.isEmpty() && otherSession(u) == "12", wrong.join(" | "));
                }
                // with the option off nothing is committed for the user
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, false);
                const QString plain = selected("insert into " + t + " values (9, 90);\ninsert into " + t + " values (10, 100);\n");
                const QString plainHeld = held("9, 10");
                const bool plainOpen = sheet->hasTransaction();
                if (plainOpen)
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                step("SQL Editor, auto commit off: selected statements that change rows leave them for the user to commit",
                     plain.startsWith("All 2 selected statements ran") && plainHeld == "0" && plainOpen && held("9, 10") == "0",
                     "[" + plain.left(60) + "], another session sees " + plainHeld + " of them before the rollback and " + held("9, 10")
                     + " after, transaction open: " + QString::number(plainOpen));
            }
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, before);
            // Closing the tab: "Discard" for the text, then "Cancel" at the
            // question about the transaction. The tab stays, and its text is
            // as unsaved as it was.
            {
                run("update " + t + " set u = 15 where id = 1");
                calm();
                const bool open = sheet->hasTransaction();
                toConfiguration &configuration = toConfigurationNewSingle::Instance();
                const QVariant asks = configuration.option(ToConfiguration::Worksheet::CheckSaveBool);
                configuration.setOption(ToConfiguration::Worksheet::CheckSaveBool, true);
                const bool modifiedWas = sheet->editor()->isModified();
                sheet->editor()->setModified(true);
                QStringList pressed;
                QTimer presser;
                connect(&presser, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible())
                        {
                            if (QAbstractButton *discard = box->button(QMessageBox::Discard))
                            {
                                pressed << "Discard";
                                discard->click();
                                return;
                            }
                            for (QAbstractButton *button : box->buttons())
                                if (button->text().remove('&') == "Cancel")
                                {
                                    pressed << "Cancel";
                                    button->click();
                                    return;
                                }
                        }
                });
                m_answersOwn = true;
                presser.start(150);
                const bool closed = sheet->slotClose();
                wait(300);
                presser.stop();
                m_answersOwn = false;
                const bool unsaved = sheet->editor()->isModified();
                step("SQL Editor: a close canceled at the transaction's question leaves the text unsaved, though \"Discard\" was answered for it",
                     !closed && open && unsaved && pressed == QStringList({ "Discard", "Cancel" }),
                     QString("closed %1, a transaction was open %2, answered: %3; the text counts as changed: %4")
                     .arg(closed).arg(open).arg(pressed.join(", ")).arg(unsaved));
                if (sheet->hasTransaction())
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                sheet->editor()->setModified(modifiedWas);
                configuration.setOption(ToConfiguration::Worksheet::CheckSaveBool, asks);
            }
            sqlRun({ dropIt });
        }

        if (!m_oracle)
        {
            run(QString("update %1 set %2 = 'cancel test' where %3 = 1").arg(table, nameColumn, id));
            waitRan(sheet, 30);
            const bool changed = sheet->hasTransaction();
            // 31: Run Script's step sleeps 30 and is in the same list
            run(m_pg ? "select pg_sleep(31)" : "select sleep(31)");
            wait(1000);
            QElapsedTimer stopping;
            stopping.start();
            const bool stopped = trigger(sheet, "Stop execution");
            bool running = true;
            while (running && stopping.elapsed() < 35000)
            {
                running = false;
                for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                    if (found.described.text == "Stop execution" && found.action->isEnabled())
                        running = true;
                if (running)
                    wait(50);
            }
            const qint64 took = stopping.elapsed();
            wait(300);
            QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
            const QString status = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
            // the session answers, in the same transaction
            QStringList row;
            QString ownText, others;
            const bool usable = both(ownText, others);
            row = ownText.split(' ');
            const bool own = ownText.contains("cancel test");
            // the list of statements names the stopped one, once
            QStringList logged;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(31)"))
                                    logged << list->topLevelItem(j)->text(1);
            step("SQL Editor: Stop ends a 31 s sleep within 2 s, says Cancelled in the status line and in Messages, the change before it still uncommitted",
                 changed && stopped && took <= 2000 && status.startsWith("Cancelled") && logged == QStringList("Cancelled.")
                 && usable && own && others == "one" && sheet->hasTransaction(),
                 QString("stopped in %1 ms; status \"%2\"; Messages \"%6\"; the worksheet reads \"%3\", another session \"%4\"%5")
                     .arg(took).arg(status.left(120)).arg(row.join(" | ")).arg(others)
                     .arg(!changed ? QString("; the UPDATE left no transaction") : !stopped ? QString("; Stop was greyed") : QString())
                     .arg(logged.join(" / ")));
            if (sheet->hasTransaction())
                rollBack(sheet);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);

            // the same with no transaction open, as a statement alone in a
            // new tab is: the stop ends the statement and frees the session
            // in one go, and the row in Messages was lost over it
            run(m_pg ? "select pg_sleep(29)" : "select sleep(29)");
            wait(2000);
            const bool again = trigger(sheet, "Stop execution");
            waitRan(sheet, 30);
            QStringList alone;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(29)"))
                                    alone << list->topLevelItem(j)->text(1);
            step("SQL Editor: Stop with no transaction open lists the statement as Cancelled in Messages",
                 again && alone == QStringList("Cancelled."),
                 QString("Messages \"%1\"%2").arg(alone.join(" / "), again ? QString() : QString("; Stop was greyed")));
        }

        // File > Stop All Queries: lit while a statement of the connection
        // runs, and it stops it. It was never lit, and what it called was
        // not written.
        {
            QAction *all = nullptr;
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.described.text == "Stop All Queries")
                    all = found.action;
            waitIdle(sheet, 30);
            waitUntil([&] { return all && !all->isEnabled(); }, 20);
            const bool unlit = all && !all->isEnabled();
            run(m_pg ? "select pg_sleep(27)" : m_mysql ? "select sleep(27)" : "begin dbms_session.sleep(27); end;");
            waitUntil([&] { return all && all->isEnabled(); }, 5);
            wait(1000);
            const bool lit = all && all->isEnabled();
            QElapsedTimer stopping;
            stopping.start();
            if (all && lit)
                all->trigger();
            waitUntil([&] { return !sheet->stopEnabled(); }, 35);
            const qint64 took = stopping.elapsed();
            waitIdle(sheet, 30);
            waitUntil([&] { return all && !all->isEnabled(); }, 20);
            const bool after = all && !all->isEnabled();
            QStringList said;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(27)"))
                                    said << list->topLevelItem(j)->text(1);
            step("File menu: Stop All Queries is lit while a statement runs, stops it, and is greyed again",
                 unlit && lit && took <= 5000 && after && said == QStringList("Cancelled."),
                 QString("greyed before: %1; lit while a 27 s sleep runs: %2; stopped in %3 ms; greyed after: %4; Messages \"%5\"")
                     .arg(unlit).arg(lit).arg(took).arg(after).arg(said.join(" / ")));
            if (sheet->hasTransaction())
                rollBack(sheet);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
        }

        // A list of the shared kind (Pending Locks, Wait Chains, plan tables,
        // binds) holds every row of its statement, not the first 50.
        {
            toResultLock *list = new toResultLock(sheet);
            list->setSQL(m_pg ? QString("select g as \"Session\", g as n from generate_series(1, 120) g")
                         : m_mysql ? QString("with recursive r(n) as (select 1 union all select n + 1 from r where n < 120) select n as `Session`, n from r")
                         : QString("select level as \"Session\", level as n from dual connect by level <= 120"));
            list->refreshWithParams(toQueryParams());
            waitUntil([&] { return list->rowCount(QModelIndex()) >= 120; }, 20);
            wait(500);
            const int rows = list->rowCount(QModelIndex());
            step("Lists of the shared kind (Pending Locks, Wait Chains): every row of the statement is in the list",
                 rows == 120, QString("%1 of 120 rows").arg(rows));
            delete list;
            if (sheet->hasTransaction())
                rollBack(sheet);
        }
        sheet->editor()->setModified(false);
    }

    // PostgreSQL: exports of all rows read the rows TOra kept
    if (alive && m_pg)
        storeExportTest();
}
