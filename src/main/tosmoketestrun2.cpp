// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: the steps of run(), part 2. See tosmoketest.cpp.

#include <algorithm>
#include <QElapsedTimer>
#include "main/tosmoketestparts.h"
#include "tools/toresultview.h"

#include <chrono>
#include <thread>

// TORA_SMOKE_ONLY=package: what can break between a build and an installed
// copy and the earlier steps do not reach: a query in the SQL Editor and an
// export of its rows written to a file
void toSmokeTest::packageTest()
{
    m_doing = "package check";
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
        {
            tool->createWindow();
            break;
        }
    waitQuiet(15);
    toWorksheet *sheet = nullptr;
    for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
        if (toWorksheet *found = qobject_cast<toWorksheet*>(window))
            sheet = found;
    if (!sheet)
    {
        step("Package check: the SQL Editor opens", false);
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    sheet->editor()->setText(m_mysql ? "select 1 n, 'one' t union all select 2, 'two'"
                             : m_pg ? "select 1 n, 'one' t union all select 2, 'two'"
                             : "select 1 n, 'one' t from dual union all select 2, 'two' from dual");
    sheet->editor()->setCursorPosition(0, 5);
    sheet->editor()->setFocus();
    QStringList row;
    const bool triggered = trigger(sheet, "Execute current statement");
    const bool rows = triggered && waitForRows(sheet, 20, &row);
    step("Package check: the SQL Editor runs a query", rows, triggered ? row.join(" | ") : QString("Execute not found or disabled"));
    if (!rows)
        return;

    toResultTableView *grid = nullptr;
    for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
        if (view->isVisible() && view->model() && view->model()->rowCount() == 2)
            grid = view;
    QTemporaryDir folder;
    const QString file = folder.path() + "/rows.xlsx";
    const QString csv = grid ? grid->exportAsText(toExportSettings(toExportSettings::RowsAll, toExportSettings::ColumnsAll,
                                                                   toListViewFormatterIdentifier::CSV, false, true, ",", "\""))
                             : QString();
    const QString refused = grid && toXlsxWriter::available()
        ? grid->exportWorkbook(file, toExportSettings(toExportSettings::RowsAll, toExportSettings::ColumnsAll,
                                                      toListViewFormatterIdentifier::XLSX_BOOK, false, true, QString(), QString()))
        : QString("no grid, or this TOra writes no workbook");
    step("Package check: the rows are exported as CSV and written as an Excel workbook",
         csv.contains("two") && refused.isEmpty() && QFileInfo(file).size() > 0,
         QString("CSV: %1; workbook: %2, %3 bytes").arg(csv.simplified().left(80), refused.isEmpty() ? "written" : refused)
             .arg(QFileInfo(file).size()));
    sheet->editor()->setModified(false);
}

void toSmokeTest::runPart2()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser);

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
        waitQuiet(15);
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

    if (alive && browser)
        oldToolsTest(browser);
    alive = alive && look("the tools found broken by the audit");

    // The Schema Browser's Refresh is in the assistant's list of actions by that name
    if (alive && browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(50);
        QString found;
        for (const toAssistantGui::Found &each : toAssistantGui::actions(m_window, browser))
            if (each.action && each.action->objectName() == "browserRefresh")
                found = each.described.id + " / " + each.described.tooltip;
        step("Schema Browser: Refresh is listed for the assistant as browserRefresh", found.startsWith("browserrefresh") || found.startsWith("browserRefresh"),
             found.isEmpty() ? QString("not listed") : found);
    }

    // ---- a query in the SQL Editor, and its plan
    if (alive && sheet)
    {
        m_doing = "SQL Editor";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(50);
        sheet->editor()->setText(m_mysql ? "select now(), current_user()" : m_pg ? "select now(), current_user" : "select sysdate, user from dual");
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
        if (alive && m_oracle)
        {
            // an NCLOB is read in the form of the national character set (ORA-24806 ended the program)
            sheet->editor()->setText("select to_nclob('national text') n from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            QStringList national;
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &national);
            step("SQL Editor: an NCLOB column is read", came && national.join(" ").contains("national text"), national.join(" | "));
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // What the result grid looks like here: its font, the height of a
            // row, the alternating rows. Said in the step (the look depends on
            // the platform, its fonts and Qt); TORA_SMOKE_PICTURES keeps a picture.
            sheet->editor()->setText("select level n, 'row ' || level t, to_char(sysdate + level, 'YYYY-MM-DD') d, level * 1.5 x from dual connect by level <= 14");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(700);
            QTableView *grid = nullptr;
            for (QTableView *view : sheet->findChildren<QTableView*>())
                if (view->isVisible() && view->model() && view->model()->rowCount() >= 14)
                    grid = view;
            QString look = "no grid";
            if (grid)
            {
                const QFontInfo font(grid->font());
                look = QString("%1 %2 pt (%3 px), UI font %4 pt, row %5 px, text %6 px high, alternating rows %7, style %8, Qt %9")
                       .arg(font.family()).arg(font.pointSizeF()).arg(font.pixelSize()).arg(QFontInfo(QApplication::font()).pointSizeF())
                       .arg(grid->rowHeight(0)).arg(grid->fontMetrics().height()).arg(grid->alternatingRowColors() ? "on" : "off")
                       .arg(QApplication::style()->name(), QString::fromLatin1(qVersion()));
            }
            step("Result grid: rows alternate, and a row is as high as its text needs",
                 came && grid && grid->alternatingRowColors() && grid->rowHeight(0) >= grid->fontMetrics().height()
                 // a look may pad rows by a fixed amount: small fonts (no fonts off screen) then fall under twice the text
                 && grid->rowHeight(0) <= std::max(2 * grid->fontMetrics().height(), grid->fontMetrics().height() + 16), look);
            if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
            {
                sheet->window()->resize(1300, 800);
                wait(500);
                sheet->window()->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/result-grid.png");
            }
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // A LOB that cannot be read (a BFILE in a directory that is not
            // there) shows the reason in its cell: reading it ended the program
            sheet->editor()->setText("select 'before' b, bfilename('TORA_NO_SUCH_DIRECTORY', 'none.bin') f, 'after' a from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            const QString all = grid.rows.isEmpty() ? grid.problem : grid.rows.first().join(" | ");
            step("SQL Editor: a LOB that cannot be read shows the reason in its cell",
                 came && all.contains("before") && all.contains("after") && all.contains("could not be read") && all.contains("ORA-"), all);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // The same with nothing beside it: a query cannot be fetched
            // with no column defined at all (it failed with ORA-24374), so
            // the object is fetched and given back unread
            sheet->editor()->setText("select sys.aq$_agent('a', null, null) agent from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            QStringList lines;
            for (const QStringList &line : grid.rows)
                lines << line.join(" | ");
            const QString all = lines.join(" / ");
            step("SQL Editor: a query of an object type column alone runs, showing its type",
                 came && grid.rows.size() == 3 && all.count("{SYS.AQ$_AGENT}") == 3,
                 came ? all : grid.problem.isEmpty() ? QString("no rows") : grid.problem);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // A column of a type TOra has no reader for (an object type): the
            // query runs, the column shows the name of its type, and the
            // columns around it and every row come (issues #90, #138)
            sheet->editor()->setText("select level n, sys.aq$_agent('a', null, null) agent, 'after' || level t from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            QStringList lines;
            for (const QStringList &line : grid.rows)
                lines << line.join(" | ");
            const QString all = lines.join(" / ");
            step("SQL Editor: a query with an object type column runs, the column showing its type",
                 came && grid.rows.size() == 3 && all.count("{SYS.AQ$_AGENT}") == 3 && all.contains("after1") && all.contains("after3"),
                 came ? all : grid.problem);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // XMLTYPE: its text shows, without Oracle's XML library (it was
            // "{SYS.XMLTYPE}", before that the query failed; issue #90). A
            // short one, none, and one of some 300,000 characters among
            // other columns.
            sheet->editor()->setText("select level n,\n"
                                     "       case level when 1 then xmltype('<a><b>1</b><c x=\"2\">text ' || chr(38) || 'amp; more</c></a>')\n"
                                     "                  when 3 then (select xmlelement(\"r\", xmlagg(xmlelement(\"i\", rpad('z', 1000, 'z')))) from dual connect by level <= 300)\n"
                                     "       end doc,\n"
                                     "       'after' || level t\n"
                                     "from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
            wait(500);
            QString first, second, third, tail, seen;
            int length = -1;
            for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            {
                const QAbstractItemModel *model = view->model();
                if (!view->isVisible() || !model)
                    continue;
                seen += QString("[%1 x %2] ").arg(model->rowCount()).arg(model->columnCount());
                if (model->rowCount() != 3 || model->columnCount() < 4)
                    continue;
                const int doc = model->columnCount() - 2;
                first = model->data(model->index(0, doc), Qt::EditRole).toString();
                second = model->data(model->index(1, doc), Qt::EditRole).toString();
                third = model->data(model->index(2, doc), Qt::EditRole).toString();
                tail = model->data(model->index(2, doc + 1), Qt::EditRole).toString();
                length = third.size();
            }
            if (length < 0)
                first = "no grid of 3 rows: " + seen + toAssistantGui::readGrid(sheet, 5).problem;
            // the long one comes whole: the limit for LONG values is not for documents
            const int most = toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::MaxLong).toInt();
            const bool longRight = third.startsWith("<r><i>zzzz") && length > 300000 && third.endsWith("</i></r>");
            step("SQL Editor: an XMLTYPE column shows its text",
                 // (the client writes a document out with line breaks and indents)
                 came && QString(first).remove(QRegularExpression(">\\s+<")).trimmed().isEmpty() == false
                 && QString(first).replace(QRegularExpression(">\\s+<"), "><").trimmed() == "<a><b>1</b><c x=\"2\">text &amp; more</c></a>"
                 && (second.isEmpty() || second == "{null}") && longRight && tail == "after3",
                 QString("short \"%1\"; none \"%2\"; long %3 characters (LONG limit %4), begins \"%5\", ends \"%6\"; column after \"%7\"")
                 .arg(first, second).arg(length).arg(most).arg(third.left(12), third.right(10), tail));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // The cell editor shows a value that is JSON laid out, folding
            // at its objects and arrays: text that is JSON on every
            // database, and the database's own JSON type where it has one.
            // Nothing of the value changes: the 20 digits stay.
            const QString text = "{\"a\":1,\"b\":[1,2,{\"c\":null}],\"n\":12345678901234567890.5}";
            const bool native = !m_oracle || !(m_connection->version() < "23");
            const QString own = m_mysql ? "json_object('k', json_array(1, 2))"
                                : m_pg ? "'{\"k\": [1, 2]}'::jsonb"
                                : native ? "json('{\"k\":[1,2]}')" : "'{\"k\":[1,2]}'";
            sheet->editor()->setText("select '" + text + "' j, " + own + " o, 'plain {text}' p" + QString(m_oracle ? " from dual" : ""));
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
            wait(500);
            QString seen, laid, ownLaid, folded;
            bool offered = false, shown = false, ownOffered = false, plainOffered = true, textKept = false, foldable = false, backToText = false;
            for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            {
                QAbstractItemModel *model = view->model();
                if (!view->isVisible() || !model || model->rowCount() != 1 || model->columnCount() < 4)
                    continue;
                seen = QString("[%1 x %2]").arg(model->rowCount()).arg(model->columnCount());
                const int first = model->columnCount() - 3;
                const bool before = QSettings().value("memoEditor/jsonView", true).toBool();
                QSettings().remove("memoEditor/jsonView");
                {
                    toModelEditor memo(view, model, model->index(0, first), false, false);
                    wait(200);
                    offered = memo.jsonOffered();
                    shown = memo.jsonShown() && memo.findChild<QsciScintilla*>("memoJson")->isVisible();
                    laid = memo.jsonText();
                    // the editor beside it holds the value as it came
                    for (toScintilla *editor : memo.findChildren<toScintilla*>())
                        textKept = textKept || editor->text() == text;
                    // Fold: the lines below the first level go out of sight, and come back
                    QsciScintilla *json = memo.findChild<QsciScintilla*>("memoJson");
                    QAction *fold = memo.findChild<QAction*>("memoJsonFold"), *as = memo.findChild<QAction*>("memoJsonView");
                    const auto visibleLines = [json]()
                    {
                        int count = 0;
                        for (int line = 0; line < json->lines(); ++line)
                            if (json->SendScintilla(QsciScintilla::SCI_GETLINEVISIBLE, line))
                                ++count;
                        return count;
                    };
                    const int all = visibleLines();
                    if (fold)
                        fold->trigger();
                    wait(100);
                    const int less = visibleLines();
                    if (fold)
                        fold->trigger();
                    wait(100);
                    foldable = fold && less < all && visibleLines() == all;
                    folded = QString("%1 lines, %2 folded").arg(all).arg(less);
                    // the JSON button off: the text as it is stored
                    if (as)
                        as->trigger();
                    wait(100);
                    backToText = as && !memo.jsonShown() && !json->isVisible();
                    memo.close();
                }
                // the choice was kept by that click: put back for the next ones
                QSettings().remove("memoEditor/jsonView");
                {
                    toModelEditor memo(view, model, model->index(0, first + 1), false, false);
                    wait(200);
                    ownOffered = memo.jsonOffered();
                    ownLaid = memo.jsonText();
                    memo.close();
                }
                // an Oracle client older than 21 is given the JSON type as a BLOB: no text to lay out
                if (m_oracle && model->data(model->index(0, first + 1), Qt::EditRole).toString().startsWith("Datatype: Oracle BLOB"))
                {
                    ownOffered = true;
                    ownLaid = "\"k\": [\n (a BLOB: an Oracle client older than 21)";
                }
                {
                    toModelEditor memo(view, model, model->index(0, first + 2), false, false);
                    wait(200);
                    plainOffered = memo.jsonOffered() || memo.jsonShown();
                    memo.close();
                }
                QSettings().setValue("memoEditor/jsonView", before);
            }
            const QString expected = "{\n  \"a\": 1,\n  \"b\": [\n    1,\n    2,\n    {\n      \"c\": null\n    }\n  ],\n  \"n\": 12345678901234567890.5\n}";
            step("Cell editor: a value that is JSON opens laid out and folds; other text opens as it is",
                 came && offered && shown && laid == expected && textKept && foldable && backToText
                 && ownOffered && ownLaid.contains("\"k\": [\n") && !plainOffered,
                 came ? QString("grid %1; JSON offered %2, shown %3, text kept %4; %5; back to text %6; the database's own JSON offered %7: %8; plain text offered %9; laid out: %10")
                 .arg(seen).arg(offered).arg(shown).arg(textKept).arg(folded).arg(backToText).arg(ownOffered)
                 .arg(QString(ownLaid).replace('\n', ' ')).arg(plainOffered).arg(QString(laid).replace('\n', ' ').left(200))
                 : toAssistantGui::readGrid(sheet, 5).problem);
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // part of a line selected: that part runs, not the whole line
            const QString dual = m_oracle ? " from dual" : "";
            sheet->editor()->setText("select 'part' p" + dual + " where 1=2");
            sheet->editor()->setSelection(0, 0, 0, int(QString("select 'part' p" + dual).size()));
            sheet->editor()->setFocus();
            wait(300);
            QStringList part;
            const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &part);
            step("SQL Editor: with part of a line selected, exactly that part runs", ran && part.join(" ").contains("part"), part.join(" | "));
            // A statement over several lines, its semicolon on a line of its
            // own, run with the cursor on its first line and on its second:
            // the whole statement runs each time, its WHERE with it (issue
            // 150: "From clause is missing", or the statement without its WHERE)
            {
                const QString from = m_pg ? QString("from (select 1) d") : QString("from dual");
                QStringList problems;
                const auto runAt = [&](const QString &text, int line, const QString &wanted)
                {
                    sheet->editor()->setText(text);
                    sheet->editor()->setCursorPosition(line, 2);
                    sheet->editor()->setFocus();
                    wait(300);
                    QStringList row;
                    const bool ran = trigger(sheet, "Execute current statement");
                    waitRan(sheet, 20);
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                    const QString got = grid.rows.isEmpty() ? QString("(no rows)") : grid.rows.first().join(" ");
                    if (!ran || !got.contains(wanted))
                        problems << QString("cursor on line %1: %2").arg(line + 1).arg(got.left(80));
                };
                const QString three = "select 'whole' w\n" + from + "\nwhere 1 = 1\n;\n";
                runAt(three, 0, "whole");
                runAt(three, 1, "whole");
                runAt(three, 2, "whole");
                const QString two = "select 'unfiltered' u " + from + "\nwhere 1 = 2\n;\n";
                runAt(two, 0, "(no rows)");
                runAt(two, 1, "(no rows)");
                step("SQL Editor: a statement over several lines runs whole from any of its lines, its WHERE with it",
                     problems.isEmpty(), problems.join("; "));
            }
            // Opening the File menu lit Commit and Rollback for any open
            // connection, and pressing them then took TOra down (issue 134):
            // with nothing to commit they stay grey, menu opened or not
            {
                if (sheet->hasTransaction())
                    rollBack(sheet);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                QAction *commit = nullptr, *rollback = nullptr;
                QMenu *fileMenu = nullptr;
                for (QWidget *widget : QApplication::allWidgets())
                    if (QMenu *menu = qobject_cast<QMenu*>(widget))
                        for (QAction *action : menu->actions())
                        {
                            if (action->text().remove('&') == "Commit Connection")
                            {
                                commit = action;
                                fileMenu = menu;
                            }
                            else if (action->text().remove('&') == "Rollback Connection")
                                rollback = action;
                        }
                const bool before = commit && rollback && !commit->isEnabled() && !rollback->isEnabled();
                if (fileMenu)
                    emit fileMenu->aboutToShow();
                wait(300);
                const bool after = commit && rollback && !commit->isEnabled() && !rollback->isEnabled();
                step("File menu: opening it does not light Commit and Rollback when nothing waits to be committed",
                     before && after, QString("found: %1; grey before the menu opened: %2, after: %3").arg(commit && rollback).arg(before).arg(after));
            }
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // Substitution variables ("&name"): on Oracle a statement asks for
            // their values before it is sent, as SQL*Plus and Toad do; on the
            // other databases "&" is an operator and nothing is asked
            struct Asked { int windows = 0; QStringList fields; QString intro; bool progressShown = false; };
            // runs "run" with a hand at the ready that fills in and answers the question when it comes
            // (waitTicks: tenths of a second the question stays open first)
            const auto answering = [&](const QMap<QString, QString> &answers, bool ok, const std::function<void()> &run, int waitTicks = 0)
            {
                Asked asked;
                QTimer hand;
                QObject::connect(&hand, &QTimer::timeout, &hand, [&]()
                {
                    QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                    if (!dialog || dialog->objectName() != "substitutionDialog" || dialog->property("smokeAnswered").toBool())
                        return;
                    const int ticks = dialog->property("smokeTicks").toInt();
                    if (ticks < waitTicks)
                    {
                        dialog->setProperty("smokeTicks", ticks + 1);
                        return;
                    }
                    dialog->setProperty("smokeAnswered", true);
                    ++asked.windows;
                    if (const QLabel *intro = dialog->findChild<QLabel*>("substitutionIntro"))
                        asked.intro = intro->text();
                    // the progress window of a script is out of the way while the question is asked
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (qobject_cast<QProgressDialog*>(top) && top->isVisible())
                            asked.progressShown = true;
                    const QList<QLineEdit*> edits = dialog->findChildren<QLineEdit*>();
                    for (QLineEdit *edit : edits)
                    {
                        const QString name = edit->objectName().mid(int(strlen("substitution_")));
                        asked.fields << name;
                        if (answers.contains(name))
                            edit->setText(answers.value(name));
                    }
                    if (ok)
                        dialog->accept();
                    else
                        dialog->reject();
                });
                hand.start(100);
                run();
                wait(400);
                hand.stop();
                return asked;
            };
            // the statement at the cursor, run with Execute
            const auto execute = [&](const QString &text)
            {
                sheet->editor()->setText(text);
                sheet->editor()->setCursorPosition(0, 2);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                trigger(sheet, "Execute current statement");
            };
            // the first row of the result, once it holds what is expected
            const auto firstRow = [&](const QString &expected)
            {
                QString row;
                waitUntil([&]()
                {
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                    row = grid.rows.isEmpty() ? grid.problem : grid.rows.first().join(" | ");
                    return row.contains(expected);
                }, 20);
                return row;
            };
            const auto status = [&]() { return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString(); };
            typedef QMap<QString, QString> Answers;

            if (m_oracle)
            {
                m_doing = "Substitution variables";
                // two variables, one of them inside a string: one window, a field each
                Asked asked = answering(Answers{{"SMOKE_A", "hello"}, {"SMOKE_N", "41 + 1"}}, true,
                                        [&] { execute("select '&smoke_a' a, &smoke_n n, '&Smoke_A' again from dual -- &not_asked"); });
                QString row = firstRow("hello");
                step("Substitution variables: a statement with &name asks for each name once and runs with the values",
                     asked.windows == 1 && asked.fields == QStringList({"SMOKE_A", "SMOKE_N"}) && row.count("hello") == 2 && row.contains("42")
                     && asked.intro.contains("(&name)"),
                     QString("windows %1, fields %2, row %3, text [%4]").arg(asked.windows).arg(asked.fields.join(","), row, asked.intro.left(60)));

                // "&&name" keeps its value: the next statement is not asked
                asked = answering(Answers{{"SMOKE_K", "kept"}}, true, [&] { execute("select '&&smoke_k' k from dual"); });
                firstRow("kept");
                Asked again = answering(Answers(), true, [&] { execute("select '&smoke_k' || ' still' k from dual"); });
                row = firstRow("kept still");
                step("Substitution variables: a name written &&name keeps its value for the tab",
                     asked.windows == 1 && again.windows == 0 && row.contains("kept still"),
                     QString("windows %1 then %2, row %3").arg(asked.windows).arg(again.windows).arg(row));

                // UNDEFINE takes the value away, DEFINE gives one
                answering(Answers(), true, [&] { execute("undefine smoke_k"); });
                const QString undefined = status();
                Asked afterUndefine = answering(Answers{{"SMOKE_K", "new"}}, true, [&] { execute("select '&smoke_k' || ' value' k from dual"); });
                row = firstRow("new value");
                answering(Answers(), true, [&] { execute("define smoke_d = 7"); });
                const QString defined = status();
                Asked afterDefine = answering(Answers(), true, [&] { execute("select &smoke_d * 6 d from dual"); });
                const QString product = firstRow("42");
                step("Substitution variables: UNDEFINE takes a value away and DEFINE gives one, said in the status line",
                     undefined.contains("SMOKE_K") && afterUndefine.windows == 1 && row.contains("new value")
                     && defined.contains("SMOKE_D") && defined.contains("7") && afterDefine.windows == 0 && product.contains("42"),
                     QString("undefine [%1], asked again %2, row %3; define [%4], asked %5, row %6")
                     .arg(undefined).arg(afterUndefine.windows).arg(row, defined).arg(afterDefine.windows).arg(product));

                // SET DEFINE OFF: "&" is text. The command is known by its
                // words whichever highlighter colors the text, or none.
                {
                    const toSqlText::HighlighterTypeEnum colored = sheet->editor()->highlighter();
                    QStringList wrong, seen;
                    for (const toSqlText::HighlighterTypeEnum colors : { toSqlText::Oracle, toSqlText::QsciSql, toSqlText::None })
                    {
                        const QString name = colors == toSqlText::Oracle ? "Native" : colors == toSqlText::QsciSql ? "the SQL lexer" : "no colors";
                        sheet->editor()->setHighlighter(colors);
                        answering(Answers(), true, [&] { execute("set define off"); });
                        const QString off = status();
                        asked = answering(Answers{{"T", "wrong"}}, true, [&] { execute("select 'AT&T' t from dual"); });
                        row = firstRow("AT&T");
                        answering(Answers(), true, [&] { execute("set define on"); });
                        const QString on = status();
                        seen << QString("%1: [%2], windows %3, row %4, [%5]").arg(name, off).arg(asked.windows).arg(row, on);
                        if (!off.contains("off") || asked.windows != 0 || !row.contains("AT&T") || on == off || !on.contains("on"))
                            wrong << seen.last();
                    }
                    sheet->editor()->setHighlighter(colored);
                    step("Substitution variables: after SET DEFINE OFF nothing is asked and & is sent as written, with Native highlighting, the SQL lexer and none",
                         wrong.isEmpty(), (wrong.isEmpty() ? seen : wrong).join("; "));
                }

                // Cancel: the statement does not run
                execute("select 'ran before' r from dual");
                firstRow("ran before");
                asked = answering(Answers{{"SMOKE_C", "x"}}, false, [&] { execute("select '&smoke_c' c from dual"); });
                wait(1000);
                const QString afterCancel = status();
                row = firstRow("ran before");
                step("Substitution variables: Cancel in the question runs nothing",
                     asked.windows == 1 && afterCancel.contains("Aborted") && row.contains("ran before"),
                     QString("windows %1, status [%2], result still %3").arg(asked.windows).arg(afterCancel, row));

                // a script: DEFINE on a line of its own, then only the name without a value is asked for
                asked = answering(Answers{{"SMOKE_T", "37"}}, true, [&]
                {
                    sheet->editor()->setText("define smoke_s = 5\nselect &smoke_s + &smoke_t total from dual;\nundefine smoke_s smoke_d\n");
                    QMetaObject::invokeMethod(sheet, "slotExecuteAll");
                }, 15);     // long enough for the progress window to come up by its timer
                // after a script its log is in front: it lists the statement as it was sent
                QString sent;
                waitUntil([&]()
                {
                    QStringList lines;
                    frontTab(sheet, "Messages");
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 500);   // (the log of the whole tab: this script's line is its last)
                    for (const QStringList &line : grid.rows)
                        lines << line.join(" | ");
                    sent = lines.join(" / ");
                    return sent.contains("select 5 + 37 total");
                }, 20);
                Asked later = answering(Answers{{"SMOKE_S", "1"}}, true, [&] { execute("select &smoke_s + 1 s from dual"); });
                const QString two = firstRow("2");
                step("Substitution variables: Run Script carries out DEFINE and UNDEFINE and asks only for names without a value",
                     asked.windows == 1 && asked.fields == QStringList({"SMOKE_T"}) && !asked.progressShown && sent.contains("select 5 + 37 total")
                     && later.windows == 1 && two.contains("2"),
                     QString("windows %1, fields %2, progress window beside the question: %3; after UNDEFINE asked %4, row %5; the log: %6")
                     .arg(asked.windows).arg(asked.fields.join(","), asked.progressShown ? "yes" : "no").arg(later.windows).arg(two, sent.right(300)));

                // "Turn Off Substitution" in the question: the statement runs as
                // written (an &amp; of XML text), the tab asks no more, and
                // SET DEFINE ON brings the question back
                {
                    bool pressed = false;
                    QTimer hand;
                    QObject::connect(&hand, &QTimer::timeout, &hand, [&]()
                    {
                        QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                        if (!dialog || dialog->objectName() != "substitutionDialog" || pressed)
                            return;
                        if (QPushButton *off = dialog->findChild<QPushButton*>("substitutionOff"))
                        {
                            pressed = true;
                            off->click();
                        }
                    });
                    hand.start(100);
                    execute("select '<a>x &amp; y</a>' x from dual");
                    const QString asWritten = firstRow("&amp;");
                    hand.stop();
                    const bool offNow = !sheet->substitutionState().On;
                    const Asked next = answering(Answers{{"Q", "wrong"}}, true, [&] { execute("select 'p&q' x from dual"); });
                    const QString plain = firstRow("p&q");
                    execute("set define on");
                    wait(300);
                    const Asked again = answering(Answers{{"SMOKE_ON", "7"}}, true, [&] { execute("select &smoke_on + 1 s from dual"); });
                    const QString eight = firstRow("8");
                    const bool onAgain = sheet->substitutionState().On;
                    step("Substitution variables: \"Turn Off Substitution\" in the question runs the statement as written and asks no more in the tab",
                         pressed && asWritten.contains("<a>x &amp; y</a>") && offNow && onAgain && next.windows == 0 && plain.contains("p&q")
                         && again.windows == 1 && eight.contains("8"),
                         QString("button %1; row %2; variables of the tab then %3; next statement asked %4 times, row %5; after SET DEFINE ON asked %6, row %7")
                         .arg(pressed ? "pressed" : "NOT FOUND", asWritten, offNow ? "off" : "STILL ON").arg(next.windows).arg(plain).arg(again.windows).arg(eight));
                }

                // switched off in Preferences: as before
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::SubstitutionBool, false);
                asked = answering(Answers{{"B", "wrong"}}, true, [&] { execute("select 'A&B off' x from dual"); });
                row = firstRow("A&B off");
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::SubstitutionBool, true);
                step("Substitution variables: with the preference off nothing is asked",
                     asked.windows == 0 && row.contains("A&B off"), QString("windows %1, row %2").arg(asked.windows).arg(row));
                m_doing.clear();
            }
            else
            {
                const Asked asked = answering(Answers{{"B", "wrong"}}, true, [&] { execute("select 'A&B' x, 5 & 3 y"); });
                const QString row = firstRow("A&B");
                step("SQL Editor: & is an operator here and asks for nothing",
                     asked.windows == 0 && row.contains("A&B") && row.contains("1"), QString("windows %1, row %2").arg(asked.windows).arg(row));
            }
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // Describe (F4) on a public synonym of a table: the table's columns, no error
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
            run("drop public synonym TORA_F4_SYN");
            run("drop table TORA_F4_T purge");
            run("create table TORA_F4_T (ID number, F4_NAME varchar2(20))");
            run("create public synonym TORA_F4_SYN for TORA_F4_T");
            sheet->editor()->setText("select * from TORA_F4_SYN");
            sheet->editor()->setCursorPosition(0, 18);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            const bool described = trigger(sheet, "Describe under cursor");
            // the description opens in a window of its own (the default) or in the Columns tab
            QString seen, said;
            for (int waited = 0; waited < 15000 && !seen.contains("F4_NAME") && said.isEmpty(); waited += 500)
            {
                wait(500);
                seen.clear();
                QList<QAbstractItemView*> views = sheet->findChildren<QAbstractItemView*>();
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (qobject_cast<toDescribe*>(top))
                        views += top->findChildren<QAbstractItemView*>();
                for (const QAbstractItemView *view : std::as_const(views))
                    if (view->model())
                        for (int row = 0; row < qMin(view->model()->rowCount(), 20); ++row)
                            for (int column = 0; column < qMin(view->model()->columnCount(), 4); ++column)
                                seen += view->model()->index(row, column).data().toString() + " ";
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                {
                    said = box->text();
                    box->close();
                }
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            said = message->Message->text();
                            message->Message->clear();
                            message->hide();
                        }
            }
            // the window goes again: the steps after this read the worksheet's own grids
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toDescribe *window = qobject_cast<toDescribe*>(top))
                    window->close();
            wait(300);
            run("drop public synonym TORA_F4_SYN");
            run("drop table TORA_F4_T purge");
            step("SQL Editor: Describe on a public synonym of a table shows the table's columns",
                 described && seen.contains("F4_NAME") && said.isEmpty(),
                 !described ? QString("the action was not found or is disabled") : said.isEmpty() ? seen.left(300) : said.left(300));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // A blank line inside a statement is part of it; one between two
            // statements ends the first only where blank lines can end (not by default)
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant before = configuration.option(ToConfiguration::Editor::BlankLineEndsStatementBool);
            const QString dual = m_oracle ? " from dual" : "";
            const QString inside = "select 'blank' b\n" + (m_oracle ? QString("\n\nfrom dual") : QString()) + "\n\nwhere 1 = 1;\n\nselect 'next' n" + dual + ";\n";
            const QString between = "select 'one' a" + dual + "\n\nselect 'two' b" + dual + "\n";
            const auto at = [&](const QString &text, bool ends, int line = 0) {
                configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(ends));
                sheet->editor()->setText(text);
                sheet->editor()->setCursorPosition(line, 3);
                return sheet->editor()->currentStatementWaited().sql.simplified();
            };
            const QString whole = QString("select 'blank' b%1 where 1 = 1").arg(dual);
            const QString both = QString("select 'one' a%1 select 'two' b%1").arg(dual);
            const QString insideOff = at(inside, false), betweenOff = at(between, false);
            const QString betweenOn = at(between, true);
            // Oracle: SET SQLBLANKLINES ON keeps the blank lines below it in their statements
            const QString under = m_oracle ? at("set sqlblanklines on\n" + between, true, 1) : both;
            const QString back = m_oracle ? at("set sqlblanklines on\nset sqlblanklines off\n" + between, true, 2) : QString("select 'one' a") + dual;
            const QString insideOn = at(inside, true);
            // and the statement margin numbers the statement's lines as it is cut
            const int whereLine = inside.left(inside.indexOf("where")).count('\n');
            QString numbered;
            waitUntil([&]() {
                char buffer[32] = {};
                const long length = sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, whereLine, (long) 0);
                if (length > 0 && length < 30)
                    sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, whereLine, buffer);
                numbered = QString::fromLatin1(buffer);
                return numbered == QString::number(whereLine + 1);
            }, 5);
            // Execute right behind a change of the text: it waits for the statements and runs the whole one
            QStringList row;
            sheet->editor()->setFocus();
            sheet->editor()->setText(inside + "\n");
            sheet->editor()->setCursorPosition(whereLine, 2);
            const bool known = sheet->editor()->statementsKnown();
            const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &row);
            const QString sent = sheet->editor()->selectedText().simplified();
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            step("SQL Editor: a blank line inside a statement is part of it; between two statements it ends the first only where blank lines can end, which is not the default",
                 !before.toBool() && insideOn == whole && insideOff == whole && betweenOn == QString("select 'one' a") + dual && betweenOff == both
                 && under == both && back == QString("select 'one' a") + dual
                 && !known && ran && row.join(" ").contains("blank") && sent.startsWith(whole) && numbered == QString::number(whereLine + 1),
                 QString("inside, on: [%1]; off: [%2]; between, on: [%3]; off: [%4]; under SET SQLBLANKLINES ON: [%5]; behind OFF: [%6]; "
                         "Execute before the statements were known (known: %7) ran: %8, marked [%9]; statement margin at \"where\": %10")
                 .arg(insideOn, insideOff, betweenOn, betweenOff, under, back, known ? "yes" : "no", row.join(" | "), sent, numbered));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // An action on the statement at the cursor that waits for the
            // statements of the text: held at the editor's thread, then what
            // it was asked under changes, or Stop is pressed, or a second
            // key comes. Judged by the count of such actions that ran.
            const QString dual = m_oracle ? " from dual" : "";
            const auto action = [&](toToolWidget *tool, const QString &text) -> QAction *
            {
                for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, tool))
                    if (found.described.text.compare(text, Qt::CaseInsensitive) == 0 || found.described.tooltip.compare(text, Qt::CaseInsensitive) == 0)
                        return found.action;
                return nullptr;
            };
            const auto listed = [&](toToolWidget *tool)
            {
                int lines = 0;
                for (QTabWidget *tabs : tool->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                lines += list->topLevelItemCount();
                return lines;
            };
            // the text is set and the thread held with its answer; then the key
            const auto held = [&](toWorksheet *on, const QString &text, const QString &key)
            {
                toTestBarrier::arm("editor.statements");
                on->editor()->setText(text);
                on->editor()->setCursorPosition(0, 3);
                on->editor()->setFocus();
                QCoreApplication::processEvents();
                QAction *pressed = action(on, key);
                if (!pressed || !pressed->isEnabled())
                    return false;
                pressed->trigger();
                return waitUntil([&]() { return toTestBarrier::reached("editor.statements"); }, 10) && on->editor()->waitsForStatements();
            };
            const auto released = [&](toWorksheet *on)
            {
                toTestBarrier::open("editor.statements");
                QPointer<toWorksheet> there(on);
                waitUntil([&]() { return !there || (there->editor()->statementsKnown() && !there->editor()->waitsForStatements()); }, 10);
                wait(300);
                if (there)
                {
                    waitRan(there, 30);
                    there->editor()->setModified(false);
                }
            };
            QStringList wrong;
            const QString execute = "Execute current statement", explain = "Explain plan of current statement", stop = "Stop execution";
            // Stop, with a result of an earlier statement in the worksheet
            {
                QAction *button = action(sheet, stop);
                const bool before = button && button->isEnabled();
                const int ran = toWorksheet::atCursorRun(), lines = listed(sheet);
                const bool waits = held(sheet, "select 'held_stop' h" + dual + ";\n", execute);
                const bool lit = button && button->isEnabled();
                if (button)
                    button->trigger();
                const bool dropped = !sheet->editor()->waitsForStatements();
                released(sheet);
                if (!waits || !lit || !dropped || toWorksheet::atCursorRun() != ran || listed(sheet) != lines || !button || button->isEnabled() != before)
                    wrong << QString("Stop: waited %1, Stop lit %2, dropped %3, ran %4, lines in Messages %5 (before %6), Stop after as before: %7")
                          .arg(waits).arg(lit).arg(dropped).arg(toWorksheet::atCursorRun() - ran).arg(listed(sheet)).arg(lines).arg(button && button->isEnabled() == before);
            }
            // Stop in a worksheet that has run nothing yet; and such a worksheet closed while it waits
            for (const bool closes : { false, true })
            {
                QPointer<toWorksheet> fresh;
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (!fresh && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                        fresh = qobject_cast<toWorksheet*>(tool->createWindow());
                waitQuiet(15);
                if (!fresh)
                {
                    wrong << "no second worksheet";
                    break;
                }
                QAction *button = action(fresh, stop);
                const int ran = toWorksheet::atCursorRun(), lines = listed(fresh);
                const bool waits = held(fresh, "select 'held_fresh' h" + dual + ";\n", execute);
                const bool lit = button && button->isEnabled();
                if (closes)
                {
                    fresh->editor()->setModified(false);
                    // (the editor waits for its thread when it goes: that is let on from another one)
                    std::thread([]()
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(300));
                        toTestBarrier::open("editor.statements");
                    }).detach();
                    toWorkSpaceSingle::Instance().closeToolWidget(fresh);
                    released(fresh);
                    if (!waits || toWorksheet::atCursorRun() != ran)
                        wrong << QString("closed while it waited: waited %1, ran %2").arg(waits).arg(toWorksheet::atCursorRun() - ran);
                }
                else
                {
                    if (button)
                        button->trigger();
                    released(fresh);
                    if (!waits || !lit || toWorksheet::atCursorRun() != ran || listed(fresh) != lines || !button || button->isEnabled())
                        wrong << QString("Stop with nothing run before: waited %1, Stop lit %2, ran %3, lines in Messages %4, Stop lit after: %5")
                              .arg(waits).arg(lit).arg(toWorksheet::atCursorRun() - ran).arg(listed(fresh) - lines).arg(button && button->isEnabled());
                    fresh->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(fresh);
                }
                wait(300);
                toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                QCoreApplication::processEvents();
            }
            // a second key while one waits does nothing: the first is what runs
            for (const bool explainFirst : { true, false })
            {
                const int ran = toWorksheet::atCursorRun(), lines = listed(sheet);
                const bool waits = held(sheet, QString("select 'held_%1' h%2;\n").arg(explainFirst ? "explain" : "execute", dual), explainFirst ? explain : execute);
                if (QAction *second = action(sheet, explainFirst ? execute : explain))
                    second->trigger();
                released(sheet);
                // Execute lists its statement in Messages, Explain does not
                const int added = listed(sheet) - lines;
                if (!waits || toWorksheet::atCursorRun() != ran + 1 || added != (explainFirst ? 0 : 1))
                    wrong << QString("%1: waited %2, ran %3, lines added to Messages %4").arg(explainFirst ? "Explain, then Execute" : "Execute, then Explain")
                          .arg(waits).arg(toWorksheet::atCursorRun() - ran).arg(added);
            }
            // Run Script while one waits: not begun
            {
                const int ran = toWorksheet::atCursorRun(), lines = listed(sheet);
                const bool waits = held(sheet, "select 'held_script' h" + dual + ";\n", explain);
                if (QAction *script = action(sheet, "Execute all statements"))
                    script->trigger();
                const bool none = listed(sheet) == lines;
                if (QAction *button = action(sheet, stop))
                    button->trigger();
                released(sheet);
                if (!waits || !none || toWorksheet::atCursorRun() != ran || listed(sheet) != lines)
                    wrong << QString("Run Script while one waits: waited %1, ran %2, lines added to Messages %3").arg(waits).arg(toWorksheet::atCursorRun() - ran).arg(listed(sheet) - lines);
            }
            // the connection is set while it waits (to the same one: away and back is a change as well)
            {
                const int ran = toWorksheet::atCursorRun(), lines = listed(sheet);
                const bool waits = held(sheet, "select 'held_connection' h" + dual + ";\n", execute);
                sheet->setConnection(*m_connection);
                const bool dropped = !sheet->editor()->waitsForStatements();
                released(sheet);
                if (!waits || !dropped || toWorksheet::atCursorRun() != ran || listed(sheet) != lines)
                    wrong << QString("the connection set meanwhile: waited %1, dropped %2, ran %3").arg(waits).arg(dropped).arg(toWorksheet::atCursorRun() - ran);
            }
            // the schema is changed while it waits
            QString schemas = "one schema only: not tried";
            if (toResultSchema *box = sheet->findChild<toResultSchema*>())
            {
                waitUntil([&]() { return box->count() > 0; }, 10);
                if (box->count() > 1)
                {
                    const int now = box->currentIndex(), ran = toWorksheet::atCursorRun(), lines = listed(sheet);
                    const bool waits = held(sheet, "select 'held_schema' h" + dual + ";\n", execute);
                    // as choices of the user
                    box->setCurrentIndex(now == 0 ? 1 : 0);
                    emit box->activated(box->currentIndex());
                    const bool dropped = !sheet->editor()->waitsForStatements();
                    box->setCurrentIndex(now);
                    emit box->activated(now);
                    released(sheet);
                    schemas = "tried";
                    if (!waits || !dropped || toWorksheet::atCursorRun() != ran || listed(sheet) != lines)
                        wrong << QString("the schema changed meanwhile: waited %1, dropped %2, ran %3").arg(waits).arg(dropped).arg(toWorksheet::atCursorRun() - ran);
                }
            }
            // the text is changed while the answer for the old one is held: it is not drawn beside the new text
            {
                toTestBarrier::arm("editor.statements");
                sheet->editor()->setText("select 'old'\n  h\n  " + (m_oracle ? QString("from dual") : QString("where 1 = 1")) + ";\n");
                const bool reached = waitUntil([&]() { return toTestBarrier::reached("editor.statements"); }, 10);
                sheet->editor()->setText("\n\n\n\n");
                const int taken = sheet->editor()->statementAnswers();
                toTestBarrier::open("editor.statements");
                waitUntil([&]() { return sheet->editor()->statementAnswers() > taken; }, 10);
                const int answers = sheet->editor()->statementAnswers() - taken;
                QString drawn;
                for (int line = 0; line < 3; ++line)
                {
                    char buffer[32] = {};
                    const long length = sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, line, (long) 0);
                    if (length > 0 && length < 30)
                        sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, line, buffer);
                    drawn += QString::fromLatin1(buffer).trimmed();
                }
                if (!reached || answers == 0 || !drawn.isEmpty())
                    wrong << QString("an answer for a text that is no more: held %1, answers %2, numbers drawn beside the new text [%3]").arg(reached).arg(answers).arg(drawn);
                waitUntil([&]() { return sheet->editor()->statementsKnown(); }, 10);
                sheet->editor()->setModified(false);
            }
            step("SQL Editor: an action that waits for the statements of the text is stopped by Stop, takes no second key, and does not run when the connection, "
                 "the schema, the text or the window has changed meanwhile",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("Stop with and without an earlier result, a worksheet closed, Explain then Execute and the reverse, "
                                                            "Run Script, the connection set; the schema: %1; an old answer not drawn").arg(schemas)
                 : wrong.join("; "));
        }
        if (alive)
        {
            // A long text whose cutting is under way is given up when the text
            // changes or the editor goes: neither waits for it. Timed with the
            // numbers in the margin and without them. (Only where blank lines
            // can end does a cut take long.)
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant blankBefore = configuration.option(ToConfiguration::Editor::BlankLineEndsStatementBool);
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(true));
            const QString dual = m_oracle ? " from dual" : "";
            QStringList wrong, times;
            const QString texts[] = { QString("select 1%1\n\n").arg(dual), QString("select 1 /*%1*/%2\n\n").arg(QString(85, 'x'), dual) };
            for (const bool margin : { true, false })
                for (const QString &line : texts)
                {
                    const QString big = line.repeated(1000000 / line.size());
                    sheet->editor()->setStatementLineNumbers(margin);
                    QElapsedTimer timer;
                    sheet->editor()->setText(big);
                    // under way, not waited for
                    for (timer.start(); timer.elapsed() < 500;)
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    const bool known = sheet->editor()->statementsKnown();
                    timer.restart();
                    sheet->editor()->setText(QString("select 'small' s%1;\n").arg(dual));
                    sheet->editor()->setCursorPosition(0, 3);
                    const toSyntaxAnalyzer::statement shortOne = sheet->editor()->currentStatementWaited();
                    const qint64 replaced = timer.elapsed();

                    QPointer<toWorksheet> fresh;
                    for (toTool *tool : ToolsRegistrySing::Instance())
                        if (!fresh && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                            fresh = qobject_cast<toWorksheet*>(tool->createWindow());
                    waitQuiet(15);
                    qint64 closed = -1;
                    if (fresh)
                    {
                        fresh->editor()->setStatementLineNumbers(margin);
                        fresh->editor()->setText(big);
                        for (timer.restart(); timer.elapsed() < 500;)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        fresh->editor()->setModified(false);
                        timer.restart();
                        toWorkSpaceSingle::Instance().closeToolWidget(fresh);
                        for (int i = 0; i < 200 && fresh; ++i)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                        closed = timer.elapsed();
                    }
                    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                    QCoreApplication::processEvents();
                    times << QString("%1 ms and %2 ms").arg(replaced).arg(closed);
                    if (known || shortOne.none || !shortOne.sql.contains("small") || replaced > 1000 || closed < 0 || closed > 1000 || fresh)
                        wrong << QString("%1 blank lines, margin %2: cut already after 500 ms: %3; the small text's statement [%4] after %5 ms; closed after %6 ms, gone: %7")
                              .arg(big.count("\n\n")).arg(margin).arg(known).arg(shortOne.sql).arg(replaced).arg(closed).arg(!fresh);
                }
            sheet->editor()->setStatementLineNumbers(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::StatementLineNumbersBool).toBool());
            sheet->editor()->setModified(false);
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, blankBefore);
            step("SQL Editor: a text of a million characters whose statements are being found is given up at once when it is replaced by another, or its window closed",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("to the statement of the new text, and to the closed window: %1").arg(times.join("; ")) : wrong.join("; "));
        }
        if (alive)
        {
            // The statement at the cursor is the same whichever highlighter colors the text
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant before = configuration.option(ToConfiguration::Editor::BlankLineEndsStatementBool);
            const QString dual = m_oracle ? " from dual" : "";
            const toSqlText::HighlighterTypeEnum colored = sheet->editor()->highlighter();
            QStringList wrong;
            for (const toSqlText::HighlighterTypeEnum colors : { toSqlText::Oracle, toSqlText::QsciSql, toSqlText::None })
                for (const bool ends : { true, false })
                {
                    const QString name = QString("%1, %2").arg(colors == toSqlText::Oracle ? "Native" : colors == toSqlText::QsciSql ? "the SQL lexer" : "no colors",
                                                                ends ? "blank lines can end" : "only written ends");
                    configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(ends));
                    sheet->editor()->setHighlighter(colors);
                    const QString line = QString("delete from tora_no_such_table where id = 7; select 'second' s%1;\n").arg(dual);
                    sheet->editor()->setText(line);
                    sheet->editor()->setCursorPosition(0, int(line.indexOf("second")));
                    const toSyntaxAnalyzer::statement second = sheet->editor()->currentStatementWaited();
                    if (second.none || second.sql.simplified() != QString("select 'second' s%1").arg(dual))
                        wrong << QString("%1, the second of two on a line: [%2]").arg(name, second.sql.simplified());
                    sheet->editor()->setText(QString("-- above\nselect 'first' f%1;\n\nselect 'next' n%1;\n").arg(dual));
                    sheet->editor()->setCursorPosition(2, 0);
                    const toSyntaxAnalyzer::statement between = sheet->editor()->currentStatementWaited();
                    if (!between.none)
                        wrong << QString("%1, an empty line between two statements: [%2]").arg(name, between.sql.simplified());
                    sheet->editor()->setCursorPosition(1, 3);
                    const toSyntaxAnalyzer::statement first = sheet->editor()->currentStatementWaited();
                    if (first.none || !first.sql.simplified().endsWith(QString("select 'first' f%1").arg(dual))
                            || first.statementType != toSyntaxAnalyzer::SELECT)
                        wrong << QString("%1, a query under a comment: [%2] of kind %3").arg(name, first.sql.simplified()).arg(int(first.statementType));
                }
            sheet->editor()->setHighlighter(colored);
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            sheet->editor()->setModified(false);
            if (m_pg)
            {
                // What is typed below a routine's body or a rule's actions, or
                // not yet typed of them, leaves no statement of theirs alone
                const QString routine = "CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n\n SELECT 1;\n DELETE FROM tora_no_such_table WHERE id=7;\n";
                const QString rule = "CREATE RULE r AS ON INSERT TO tora_no_such_table DO ALSO (\n\n SELECT 1;\n DELETE FROM tora_no_such_table WHERE id=7;\n";
                QStringList alone;
                for (const QString &text : { routine, routine + "END\n\n", routine + "END\n\nSELECT 3;", routine + "END\n\nSELECT count(1",
                                             routine + "END\n\nSELECT count(1);", rule, rule + ")\n\nSELECT count(1", rule + "\n\nSELECT count(1" })
                {
                    sheet->editor()->setText(text);
                    const int line = int(text.left(text.indexOf("DELETE")).count('\n'));
                    sheet->editor()->setCursorPosition(line, 3);
                    const toSyntaxAnalyzer::statement at = sheet->editor()->currentStatementWaited();
                    if (at.none || !at.sql.startsWith("CREATE"))
                        alone << QString("[%1] gives [%2]").arg(text.simplified(), at.sql.simplified());
                    // and the step from the statement above goes past it
                    sheet->editor()->setCursorPosition(0, 3);
                    const toSyntaxAnalyzer::statement head = sheet->editor()->currentStatementWaited();
                    int nextLine = -1, nextColumn = -1;
                    if (!head.none && sheet->editor()->analyzer()->statementAfter(head, nextLine, nextColumn) && nextLine <= line)
                        alone << QString("[%1]: the step from the first line goes to line %2").arg(text.simplified()).arg(nextLine + 1);
                }
                sheet->editor()->setText(QString());
                sheet->editor()->setModified(false);
                step("SQL Editor: no statement inside a routine's body or a rule's actions is the statement at the cursor, whatever is typed below or still missing",
                     alone.isEmpty(), alone.isEmpty() ? QString("eight texts, the cursor on the DELETE inside, and the step from the first line") : alone.join("; "));
            }
            if (m_pg || m_mysql)
            {
                // END as a column's label or a column of a table closes no body
                const QString head = m_pg ? "CREATE PROCEDURE p() LANGUAGE SQL\nBEGIN ATOMIC\n" : "CREATE PROCEDURE p()\nBEGIN\n";
                QStringList alone;
                for (const QString &line : { QString("SELECT 1 AS end;"), QString("SELECT 1 FROM tora_no_such_table t WHERE 1 = t.end;"),
                                             QString("SELECT CASE WHEN 1 = 1 THEN 2 END AS end;") })
                {
                    const QString text = head + " " + line + "\n\n DELETE FROM tora_no_such_table WHERE id=7;\nEND;\n";
                    sheet->editor()->setText(text);
                    sheet->editor()->setCursorPosition(4, 3);
                    const toSyntaxAnalyzer::statement at = sheet->editor()->currentStatementWaited();
                    if (at.none || !at.sql.startsWith("CREATE") || !at.sql.contains("DELETE"))
                        alone << QString("[%1] gives [%2]").arg(line, at.sql.simplified());
                    sheet->editor()->setCursorPosition(0, 3);
                    const toSyntaxAnalyzer::statement first = sheet->editor()->currentStatementWaited();
                    int nextLine = -1, nextColumn = -1;
                    if (first.none || (sheet->editor()->analyzer()->statementAfter(first, nextLine, nextColumn) && nextLine <= 5))
                        alone << QString("[%1]: the step from the first line goes to line %2").arg(line).arg(nextLine + 1);
                }
                if (m_pg)
                    // BEGIN as a parameter's or a function's name opens no body: the statements below are their own
                    for (const QString &header : { QString("f(begin integer)"), QString("begin()"), QString("f(OUT begin integer)") })
                    {
                        sheet->editor()->setText("CREATE FUNCTION " + header + " RETURNS integer LANGUAGE SQL AS $$ SELECT 1 $$;\nSELECT 42;\nSELECT 43;\n");
                        sheet->editor()->setCursorPosition(1, 3);
                        const toSyntaxAnalyzer::statement second = sheet->editor()->currentStatementWaited();
                        sheet->editor()->setCursorPosition(0, 3);
                        const toSyntaxAnalyzer::statement first = sheet->editor()->currentStatementWaited();
                        int nextLine = -1, nextColumn = -1;
                        const bool next = !first.none && sheet->editor()->analyzer()->statementAfter(first, nextLine, nextColumn);
                        if (second.none || second.sql != "SELECT 42" || !next || nextLine != 1 || nextColumn != 0)
                            alone << QString("headed %1: the statement on line 2 is [%2], the step from line 1 goes to %3:%4")
                                  .arg(header, second.sql.simplified()).arg(nextLine + 1).arg(nextColumn);
                    }
                sheet->editor()->setText(QString());
                sheet->editor()->setModified(false);
                step("SQL Editor: a column or a label spelled END inside a routine's body does not end the body for the statement at the cursor, and a name spelled BEGIN in a routine's heading opens none",
                     alone.isEmpty(), alone.isEmpty() ? QString("AS end, t.end and a CASE's END with such a label; the cursor on the DELETE below, and the step from the first line")
                     : alone.join("; "));
            }
            step("SQL Editor: the statement at the cursor is the same with Native highlighting, the SQL lexer and none",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("the second of two on a line, an empty line between two, a query under a comment; both choices for blank lines")
                 : wrong.join("; "));
        }
        if (alive)
        {
            // Execute at a cursor where there is no statement sends nothing, the
            // first line's least of all; of two statements on one line it sends
            // the one at the cursor. Judged by what Messages lists as run.
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant before = configuration.option(ToConfiguration::Editor::BlankLineEndsStatementBool);
            const QString dual = m_oracle ? " from dual" : "";
            QStringList wrong;
            const auto sent = [&](const QString &part)
            {
                QStringList found;
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = 0; j < list->topLevelItemCount(); ++j)
                                    if (list->topLevelItem(j)->text(0).contains(part))
                                        found << list->topLevelItem(j)->text(0).simplified().left(90);
                return found;
            };
            const auto execute = [&](const QString &text, int line, int column)
            {
                sheet->editor()->setText(text);
                sheet->editor()->setCursorPosition(line, column);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                wait(300);
                trigger(sheet, "Execute current statement");
                wait(300);
                waitRan(sheet, 30);
                sheet->editor()->setModified(false);
                return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            };
            for (const bool ends : { true, false })
            {
                configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(ends));
                const QString option = ends ? "blank lines end statements" : "blank lines are part of them";
                const QString tag = ends ? "on" : "off";
                const QString one = "first_" + tag, two = "second_" + tag, three = "third_" + tag;
                // a blank line between two statements
                const QString blank = execute(QString("select 10 as %1%2;\n\nselect 20 as %3%2;\n").arg(one, dual, two), 1, 0);
                if (!blank.contains("Nothing to run") || !sent(one).isEmpty() || !sent(two).isEmpty())
                    wrong << QString("%1, a blank line: status [%2], sent [%3]").arg(option, blank.left(80), (sent(one) + sent(two)).join(" / "));
                // two on one line, the cursor in the second, then in the first
                const QString line = QString("select 30 as %1%2; select 40 as %3%2;\n").arg(two, dual, three);
                execute(line, 0, line.indexOf("40"));
                const QStringList second = sent(two) + sent(three);
                if (second.size() != 1 || !second.first().contains(three))
                    wrong << QString("%1, the cursor in the second of two on a line: sent [%2]").arg(option, second.join(" / "));
                execute(line, 0, 3);
                const QStringList first = sent(two);
                if (first.size() != 1 || sent(three).size() != 1)
                    wrong << QString("%1, the cursor in the first of two on a line: sent [%2]").arg(option, (first + sent(three)).join(" / "));
                // two on two lines, with no blank line between: each from its own line, the first written over two lines as well
                const QString a = "a50_" + tag, b = "b60_" + tag, c = "c51_" + tag, d = "d61_" + tag;
                const QString pair = QString("select 50 as %1%2;\nselect 60 as %3%2;\n").arg(a, dual, b);
                execute(pair, 0, 3);
                if (sent(a).size() != 1 || !sent(b).isEmpty())
                    wrong << QString("%1, the first of two lines: sent [%2]").arg(option, (sent(a) + sent(b)).join(" / "));
                execute(pair, 1, 3);
                if (sent(a).size() != 1 || sent(b).size() != 1)
                    wrong << QString("%1, the second of two lines: sent [%2]").arg(option, (sent(a) + sent(b)).join(" / "));
                execute(QString("select 51 as %1,\n  52 as more%2;\nselect 61 as %3%2;\n").arg(c, dual, d), 0, 3);
                if (sent(c).size() != 1 || !sent(d).isEmpty())
                    wrong << QString("%1, the first of two, written over two lines: sent [%2]").arg(option, (sent(c) + sent(d)).join(" / "));
                // a character outside the basic plane before the second of a line: the second whole, the first whole
                const QString e = "e70_" + tag, f = "f71_" + tag;
                const QString flower = QString("select '%1' as %2%3; select 71 as %4%3;\n").arg(QString::fromUtf8("\xF0\x9F\x8C\xBB"), e, dual, f);
                sheet->editor()->setText(flower);
                // the editor counts the flower as one character
                sheet->editor()->setCursorPosition(0, flower.indexOf("71") - 1);
                QCoreApplication::processEvents();
                const QString secondText = sheet->editor()->currentStatementWaited().sql;
                sheet->editor()->setCursorPosition(0, 3);
                const QString firstText = sheet->editor()->currentStatementWaited().sql;
                if (secondText != QString("select 71 as %1%2").arg(f, dual) || firstText != flower.left(flower.indexOf(';')))
                    wrong << QString("%1, behind a character outside the basic plane: the second [%2], the first [%3]").arg(option, secondText, firstText);
                execute(flower, 0, flower.indexOf("71") - 1);
                if (sent(f).size() != 1 || !sent(e).isEmpty())
                    wrong << QString("%1, behind a character outside the basic plane: sent [%2]").arg(option, (sent(e) + sent(f)).join(" / "));
                // the space between two on a line belongs to the first
                const QString g = "g80_" + tag, h = "h90_" + tag;
                const QString apart = QString("select 80 as %1%2;      select 90 as %3%2;\n").arg(g, dual, h);
                execute(apart, 0, apart.indexOf(';') + 3);
                if (sent(g).size() != 1 || !sent(h).isEmpty())
                    wrong << QString("%1, the cursor between two on a line: sent [%2]").arg(option, (sent(g) + sent(h)).join(" / "));
                // Step goes from each statement to the next: on the same line, then
                // past a comment that belongs to no statement. Messages lists a
                // statement whole: a comment that begins it is in its row.
                const QString i = "i1_" + tag, j = "j2_" + tag, k = "k3_" + tag, l = "skipped_" + tag;
                const QString steps = QString("select 1 as %1%5; select 2 as %2%5; -- behind\n-- %4\n\nselect 3 as %3%5;\n").arg(i, j, k, l, dual);
                sheet->editor()->setText(steps);
                sheet->editor()->setCursorPosition(0, 3);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                QStringList went;
                for (int press = 0; press < 3; ++press)
                {
                    trigger(sheet, "Step through statements");
                    wait(300);
                    waitRan(sheet, 30);
                    int line = 0, column = 0;
                    sheet->editor()->getCursorPosition(&line, &column);
                    went << QString("%1:%2 sent %3%4%5").arg(line).arg(column).arg(sent(i).size()).arg(sent(j).size()).arg((sent(k) + sent(l)).size());
                }
                sheet->editor()->setModified(false);
                // the comment under a blank-line-ended statement is no statement; with blank lines part of statements it begins the third
                went.last() = went.last().section(' ', 1);
                const QStringList wanted = { QString("0:%1 sent 100").arg(steps.indexOf("select 2")), ends ? "3:0 sent 110" : "1:0 sent 110", ends ? "sent 111" : "sent 112" };
                if (went != wanted)
                    wrong << QString("%1, Step through two on a line and one below: [%2]").arg(option, went.join(", "));
                // a comment behind a statement on its line is that statement's: Execute at the end of the line does not send the next
                for (const QString &comment : { QString("-- ten"), QString("/* ten */") })
                {
                    const QString m = QString("m37_%1%2").arg(tag).arg(comment.size()), n = QString("n38_%1%2").arg(tag).arg(comment.size());
                    const QString behind = QString("select 37 as %1%3; %4\nselect 38 as %2%3;\n").arg(m, n, dual, comment);
                    execute(behind, 0, behind.indexOf('\n'));
                    if (sent(m).size() != 1 || !sent(n).isEmpty())
                        wrong << QString("%1, Execute at the end of a line with \"%2\" behind its statement: sent [%3]").arg(option, comment, (sent(m) + sent(n)).join(" / "));
                }
                // one on a line of its own above a statement is part of that statement
                const QString lead = "lead39_" + tag;
                execute(QString("-- %1\nselect 39 as c39%2;\n").arg(lead, dual), 0, 0);
                if (sent(lead).size() != 1)
                    wrong << QString("%1, Execute in a comment above a statement: sent [%2]").arg(option, sent(lead).join(" / "));
                // blank lines inside a comment of a statement end nothing: what stands there is never sent alone
                const QString o = "o32_" + tag, inner = "inner33_" + tag;
                const QString commented = QString("select 32 as %1 /*\n\nselect 33 as %2%3;\n\n*/%3;\n").arg(o, inner, dual);
                sheet->editor()->setText(commented);
                sheet->editor()->setCursorPosition(2, 3);
                QCoreApplication::processEvents();
                const QString around = sheet->editor()->currentStatementWaited().sql;
                execute(commented, 2, 3);
                if (around != commented.trimmed().chopped(1) || sent(o).size() != 1)
                    wrong << QString("%1, the cursor in a comment with blank lines: the statement [%2], sent [%3]").arg(option, around, sent(o).join(" / "));
                for (const QString &line : sent(inner))
                    if (!line.contains(o))
                        wrong << QString("%1, a line of a comment was sent alone: [%2]").arg(option, line);
                if (m_oracle)
                {
                    // the "/" that ends the last statement is not part of it, wherever it stands on its line
                    for (const QString &slash : { QString("/"), QString("   /") })
                    {
                        const QString p = QString("p40_%1%2").arg(tag).arg(slash.size()), q = QString("q41_%1%2").arg(tag).arg(slash.size());
                        const QString two = QString("select 40 as %1 from dual; select 41 as %2 from dual\n%3\n").arg(p, q, slash);
                        sheet->editor()->setText(two);
                        sheet->editor()->setCursorPosition(0, two.indexOf("41"));
                        QCoreApplication::processEvents();
                        const QString second = sheet->editor()->currentStatementWaited().sql;
                        execute(two, 0, two.indexOf("41"));
                        if (second != QString("select 41 as %1 from dual").arg(q) || sent(q).size() != 1 || !sent(p).isEmpty())
                            wrong << QString("%1, the second of a line with \"%2\" under it: [%3], sent [%4]").arg(option, slash, second, (sent(p) + sent(q)).join(" / "));
                        execute(two, 0, 3);
                        if (sent(p).size() != 1 || sent(q).size() != 1)
                            wrong << QString("%1, the first of a line with \"%2\" under it: sent [%3]").arg(option, slash, (sent(p) + sent(q)).join(" / "));
                        const QString block = QString("select 42 as r42 from dual; begin\n  null;\nend;\n%1\n").arg(slash);
                        sheet->editor()->setText(block);
                        sheet->editor()->setCursorPosition(1, 2);
                        QCoreApplication::processEvents();
                        const QString whole = sheet->editor()->currentStatementWaited().sql;
                        sheet->editor()->setModified(false);
                        if (whole != "begin\n  null;\nend;")
                            wrong << QString("%1, a block behind a statement with \"%2\" under it: [%3]").arg(option, slash, whole);
                    }
                }
                if (m_pg)
                {
                    // a text in dollar quotes: its blank lines end nothing, its semicolon and its closing quotes are sent
                    const QString u = "u43_" + tag, v = "v44_" + tag;
                    for (const QString &gap : { QString("\n"), QString("\n\n") })
                    {
                        const QString quoted = QString("select 43 as %1, $$%3select 44 as %2;%3$$ as script;\n").arg(u, v, gap);
                        const int innerLine = gap.size();
                        sheet->editor()->setText(quoted);
                        sheet->editor()->setCursorPosition(innerLine, 3);
                        QCoreApplication::processEvents();
                        const QString outer = sheet->editor()->currentStatementWaited().sql;
                        const int before = sent(u).size();
                        execute(quoted, innerLine, 3);
                        if (outer != quoted.trimmed().chopped(1) || sent(u).size() != before + 1)
                            wrong << QString("%1, the cursor inside dollar quotes with %2 line ends around: [%3], sent %4 more").arg(option).arg(gap.size()).arg(outer).arg(sent(u).size() - before);
                        for (const QString &line : sent(v))
                            if (!line.contains(u))
                                wrong << QString("%1, a line inside dollar quotes was sent alone: [%2]").arg(option, line);
                    }
                }
                if (m_mysql)
                {
                    // DELIMITER: what ends a statement there is not sent with it
                    const QString own = "DELIMITER //\nselect 45 as w45// select 46 as x46//\nDELIMITER ;\n";
                    sheet->editor()->setText(own);
                    sheet->editor()->setCursorPosition(1, own.section('\n', 1, 1).indexOf("46"));
                    QCoreApplication::processEvents();
                    const QString second = sheet->editor()->currentStatementWaited().sql;
                    sheet->editor()->setCursorPosition(1, 3);
                    const QString first = sheet->editor()->currentStatementWaited().sql;
                    const int before = sent("x46").size();
                    execute(own, 1, own.section('\n', 1, 1).indexOf("46"));
                    if (second != "select 46 as x46" || first != "select 45 as w45" || sent("x46").size() != before + 1
                        || sent("x46").last().contains("rror", Qt::CaseInsensitive))
                        wrong << QString("%1, under DELIMITER //: [%2] and [%3], sent [%4]").arg(option, first, second, sent("x46").join(" / "));
                }
                // Step visits each of a line, a comment between them or not, and the last pair of a text with no line under it
                {
                    const QString s1 = "s1_" + tag, s2 = "s2_" + tag, s3 = "s3_" + tag;
                    for (const QString &text : { QString("select 1 as %1%4; /* c */ select 2 as %2%4;\nselect 3 as %3%4;\n").arg(s1, s2, s3, dual),
                                                 QString("select 1 as %1%4;\nselect 2 as %2%4; /* c */ select 3 as %3%4;").arg(s1, s2, s3, dual) })
                    {
                        const int had = (sent(s1) + sent(s2) + sent(s3)).size();
                        sheet->editor()->setText(text);
                        sheet->editor()->setCursorPosition(0, 3);
                        sheet->editor()->setFocus();
                        QCoreApplication::processEvents();
                        QStringList order;
                        for (int press = 0; press < 3; ++press)
                        {
                            const int before1 = sent(s1).size(), before2 = sent(s2).size(), before3 = sent(s3).size();
                            trigger(sheet, "Step through statements");
                            wait(300);
                            waitRan(sheet, 30);
                            order << QString("%1%2%3").arg(sent(s1).size() - before1).arg(sent(s2).size() - before2).arg(sent(s3).size() - before3);
                        }
                        sheet->editor()->setModified(false);
                        if (order != QStringList({ "100", "010", "001" }) || (sent(s1) + sent(s2) + sent(s3)).size() != had + 3)
                            wrong << QString("%1, Step through three with a comment between two on a line: [%2]").arg(option, order.join(", "));
                    }
                }
                // a comment behind a statement that goes on to the next line is that statement's to its end
                {
                    const QString t1 = "t47_" + tag, t2 = "t48_" + tag;
                    const QString text = QString("select 47 as %1%3; /* ten\n still ten */\nselect 48 as %2%3;\n").arg(t1, t2, dual);
                    execute(text, 0, text.indexOf('\n'));
                    if (sent(t1).size() != 1 || !sent(t2).isEmpty())
                        wrong << QString("%1, Execute at the end of a line whose comment goes on: sent [%2]").arg(option, (sent(t1) + sent(t2)).join(" / "));
                    const QString inside = execute(text, 1, 3);
                    if (sent(t1).size() != 1 || !sent(t2).isEmpty() || !inside.contains("Nothing to run"))
                        wrong << QString("%1, Execute on the second line of that comment: status [%2], sent [%3]").arg(option, inside.left(60), (sent(t1) + sent(t2)).join(" / "));
                    execute(text, 2, 3);
                    if (sent(t1).size() != 1 || sent(t2).size() != 1)
                        wrong << QString("%1, Execute on the statement under that comment: sent [%2]").arg(option, (sent(t1) + sent(t2)).join(" / "));
                    if (m_pg)
                    {
                        const QString n1 = "n49_" + tag, n2 = "n50_" + tag;
                        const QString nested = QString("select 49 as %1; /* a /* b */ c */\nselect 50 as %2;\n").arg(n1, n2);
                        execute(nested, 0, nested.indexOf('\n'));
                        if (sent(n1).size() != 1 || !sent(n2).isEmpty())
                            wrong << QString("%1, Execute at the end of a line with a nested comment: sent [%2]").arg(option, (sent(n1) + sent(n2)).join(" / "));
                    }
                }
                // Format lays out one statement and leaves what ends it, and the next one, as they are; one Undo takes it back
                {
                    const QString f1 = "f51_" + tag, f2 = "f52_" + tag;
                    QStringList texts { QString("select    51   as   %1%3; select 52 as %2%3;\n").arg(f1, f2, dual),
                                        QString("select    51   as   %1%3;\nselect 52 as %2%3;\n").arg(f1, f2, dual) };
                    if (m_mysql)
                        texts << QString("DELIMITER //\nselect    51   as   %1// select 52 as %2//\nDELIMITER ;\n").arg(f1, f2);
                    for (const QString &text : texts)
                    {
                        const int line = text.startsWith("DELIMITER") ? 1 : 0;
                        sheet->editor()->setText(text);
                        sheet->editor()->setCursorPosition(line, 3);
                        QCoreApplication::processEvents();
                        QMetaObject::invokeMethod(sheet->editor(), "indentCurrentSql");
                        // right behind a change of the text it waits for the statements
                        waitUntil([&]() { return !sheet->editor()->waitsForStatements(); }, 10);
                        const QString laid = sheet->editor()->text();
                        const QString rest = text.mid(text.indexOf(text.contains("//") ? QString("// select 52") : QString(";")));
                        // the second statement is still its own
                        const QString from = laid.section(f2, 0, 0);
                        sheet->editor()->setCursorPosition(from.count('\n'), from.size() - from.lastIndexOf('\n') - 2);
                        const QString second = sheet->editor()->currentStatementWaited().sql;
                        const int before = sent(f2).size(), first = sent(f1).size();
                        trigger(sheet, "Execute current statement");
                        wait(300);
                        waitRan(sheet, 30);
                        const bool ranAlone = sent(f2).size() == before + 1 && sent(f1).size() == first;
                        sheet->editor()->undo();
                        QCoreApplication::processEvents();
                        const QString back = sheet->editor()->text();
                        sheet->editor()->setModified(false);
                        if (laid == text || !laid.endsWith(rest) || second != QString("select 52 as %1%2").arg(f2, dual) || !ranAlone || back != text)
                            wrong << QString("%1, Format of the first of two: text [%2], the second then [%3], ran alone %4, one Undo gives the text back %5")
                                     .arg(option, QString(laid).replace('\n', "\\n").left(120), second).arg(ranAlone).arg(back == text);
                    }
                }
                // line ends of Windows: the same statements
                {
                    const QString w1 = "w53_" + tag, w2 = "w54_" + tag;
                    const QString text = QString("select 53 as %1%3; select 54 as %2%3\r\n\r\nselect 55 as other%3;\r\n").arg(w1, w2, dual);
                    sheet->editor()->setText(text);
                    sheet->editor()->setCursorPosition(0, text.indexOf("54"));
                    QCoreApplication::processEvents();
                    const QString second = sheet->editor()->currentStatementWaited().sql;
                    sheet->editor()->setModified(false);
                    // no semicolon behind it: with blank lines part of statements it goes on to the next one's
                    if (second != (ends ? QString("select 54 as %1%2").arg(w2, dual) : QString("select 54 as %1%2\r\n\r\nselect 55 as other%2").arg(w2, dual)))
                        wrong << QString("%1, with CR LF line ends, the second of a line: [%2]").arg(option, second);
                    if (m_pg)
                    {
                        const QString quoted = "select 56 as outer56, $$\r\nselect 57 as inner57;\r\n$$ as script;\r\n";
                        sheet->editor()->setText(quoted);
                        sheet->editor()->setCursorPosition(1, 3);
                        QCoreApplication::processEvents();
                        const QString outer = sheet->editor()->currentStatementWaited().sql;
                        const int before = sent("outer56").size();
                        execute(quoted, 1, 3);
                        if (outer != quoted.trimmed().chopped(1) || sent("outer56").size() != before + 1 || sent("outer56").last().contains("rror"))
                            wrong << QString("%1, dollar quotes with CR LF: [%2], sent %3 more").arg(option, QString(outer).replace("\r\n", "\\r\\n")).arg(sent("outer56").size() - before);
                    }
                    if (m_mysql)
                    {
                        const QString own = "DELIMITER //\r\nselect 58 as y58// select 59 as z59//\r\nDELIMITER ;\r\n";
                        sheet->editor()->setText(own);
                        sheet->editor()->setCursorPosition(1, own.section('\n', 1, 1).indexOf("59"));
                        QCoreApplication::processEvents();
                        const QString second59 = sheet->editor()->currentStatementWaited().sql;
                        sheet->editor()->setModified(false);
                        if (second59 != "select 59 as z59")
                            wrong << QString("%1, DELIMITER with CR LF: [%2]").arg(option, second59);
                    }
                    if (m_oracle)
                    {
                        sheet->editor()->setText("exec dbms_output.put_line('x60')\r\nselect 60 as c60 from dual;\r\n");
                        sheet->editor()->setCursorPosition(0, 3);
                        QCoreApplication::processEvents();
                        const QString written = sheet->editor()->currentStatementWaited().sql.trimmed();
                        sheet->editor()->setModified(false);
                        if (written != "exec dbms_output.put_line('x60')")
                            wrong << QString("%1, EXEC with CR LF is read as written: [%2]").arg(option, written);
                    }
                }
                // Nothing inside a block that is still open is a statement of its own:
                // not what stands behind an inner END and a blank line
                if (m_oracle)
                {
                    const QString inner = "inner61_" + tag;
                    // (Messages lists a statement whole: the block's own row holds the line too)
                    const auto sentAlone = [&](const QString &part)
                    {
                        QStringList alone;
                        for (const QString &row : sent(part))
                            if (!row.startsWith("begin", Qt::CaseInsensitive))
                                alone << row;
                        return alone;
                    };
                    const QString block = QString("begin\n if 1 = 2 then\n   begin null; end;\n\n   dbms_output.put_line('%1');\n end if;\nend;\n/\nselect 61 as c61 from dual;\n").arg(inner);
                    for (const int line : { 4, 1 })
                    {
                        sheet->editor()->setText(block);
                        sheet->editor()->setCursorPosition(line, 4);
                        QCoreApplication::processEvents();
                        const QString whole = sheet->editor()->currentStatementWaited().sql;
                        execute(block, line, 4);
                        if (whole != block.left(block.indexOf("\n/")) || !sentAlone(inner).isEmpty())
                            wrong << QString("%1, the cursor on line %2 of a block with an inner END and a blank line: [%3], its inner line sent [%4]")
                                     .arg(option).arg(line + 1).arg(QString(whole).replace('\n', "\\n").left(80), sentAlone(inner).join(" / "));
                    }
                    // Step runs the block once and goes on behind its "/"
                    sheet->editor()->setText(block);
                    sheet->editor()->setCursorPosition(0, 0);
                    sheet->editor()->setFocus();
                    QCoreApplication::processEvents();
                    trigger(sheet, "Step through statements");
                    wait(300);
                    waitRan(sheet, 30);
                    int line = 0, column = 0;
                    sheet->editor()->getCursorPosition(&line, &column);
                    sheet->editor()->setModified(false);
                    if (line != 8 || !sentAlone(inner).isEmpty())
                        wrong << QString("%1, Step from such a block: the cursor on line %2, its inner line sent [%3]").arg(option).arg(line + 1).arg(sentAlone(inner).join(" / "));
                }
                if (m_mysql)
                {
                    // read only: the routine is not made
                    const QString routine = "create procedure tora_none() begin\n if false then\n  begin select 1; end;\n\n  select 62 as inner62;\n end if;\nend\n\nselect 63 as c63;\n";
                    sheet->editor()->setText(routine);
                    sheet->editor()->setCursorPosition(4, 4);
                    QCoreApplication::processEvents();
                    const QString whole = sheet->editor()->currentStatementWaited().sql;
                    sheet->editor()->setModified(false);
                    if (whole != (ends ? routine.left(routine.indexOf("\n\nselect 63")) : routine.trimmed()))
                        wrong << QString("%1, the cursor in a routine behind an inner END and a blank line: [%2]").arg(option, QString(whole).replace('\n', "\\n").left(80));
                }
                // Format where no statement is changes nothing: not the first one in its place
                const QString loose = QString("select    4   as   fmt4%1;\n\nselect 5 as fmt5%1;\n").arg(dual);
                sheet->editor()->setText(loose);
                sheet->editor()->setCursorPosition(1, 0);
                QCoreApplication::processEvents();
                QMetaObject::invokeMethod(sheet->editor(), "indentCurrentSql");
                waitUntil([&]() { return !sheet->editor()->waitsForStatements(); }, 10);
                QCoreApplication::processEvents();
                if (sheet->editor()->text() != loose || sheet->editor()->isUndoAvailable() || sheet->editor()->hasSelectedText())
                    wrong << QString("%1, Format on a blank line: text changed %2, undo %3, selection %4").arg(option)
                             .arg(sheet->editor()->text() != loose).arg(sheet->editor()->isUndoAvailable()).arg(sheet->editor()->hasSelectedText());
                sheet->editor()->setModified(false);
            }
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            step("SQL Editor: Execute where no statement is sends nothing; of statements on one line or on lines that follow each other it sends the one at the cursor; "
                 "Step goes through each; Format where no statement is changes nothing",
                 wrong.isEmpty(), wrong.join(" | "));

            // Only written ends, a ; forgotten: the two statements go as one,
            // the database refuses them, and Messages says why and what to do
            // (the test's profile is a new one: what it holds is the default)
            const bool byDefault = !before.toBool();
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(false));
            const auto said = [&](const QString &part)
            {
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = list->topLevelItemCount() - 1; j >= 0; --j)
                                    if (list->topLevelItem(j)->text(0).contains(part))
                                    {
                                        // the column shows a message's first line; the item holds it whole
                                        const auto *item = dynamic_cast<toResultViewItem*>(list->topLevelItem(j));
                                        return "logged: " + (item ? item->allText(1) : list->topLevelItem(j)->text(1)).simplified();
                                    }
                return QString();
            };
            const QString status = execute(QString("select 70 as forgot70%1\n\nselect 71 as forgot71%1;\n").arg(dual), 0, 3);
            const QString forgot = said("forgot70");
            // a statement with a blank line in it that runs says nothing of it
            execute(m_oracle ? QString("select 72 as fine72\n\nfrom dual;\n") : QString("select 72 as fine72\n\n, 73 as more73;\n"), 0, 3);
            const QString fine = said("fine72");
            // where blank lines can end, the hint is never given
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(true));
            execute(QString("select 73 as other73 from tora_no_such_table\n\nwhere 1 = 0;\n"), 0, 3);
            const QString other = said("other73");
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            const QString hint = "Lines 1 to 3 were sent as one statement, across the blank line 2: end each statement with ;";
            step("SQL Editor: only ; and / end a statement by default; a forgotten ; that joins two statements is named in Messages beside the error",
                 byDefault && forgot.contains(hint) && status.contains(hint) && !fine.isEmpty() && !fine.contains("blank line") && !other.isEmpty() && !other.contains("blank line"),
                 QString("status line: [%1]; default only written ends: %2; runs: [%3]; blank lines may end: [%4]; forgotten: [%5]")
                     .arg(status.left(200)).arg(byDefault).arg(fine.left(60), other.left(80), forgot.left(200)));

            // A block or routine behind a blank line, the ; above it
            // forgotten: the block is whole, the text above is refused (no
            // written end), Step goes from the block to what follows it, and
            // nothing follows the last. In both modes; where blank lines may
            // end statements the text above is its own.
            struct Where { int line; const char *written; const char *blank; };   // "!" refused, "" none, else the start
            struct Text { QString text; QList<Where> at; QList<Where> step; };
            QList<Text> texts;
            if (m_oracle)
                texts << Text { "SELECT 1 FROM dual\n\nBEGIN\n IF 1 = 0 THEN\n  NULL;\n  DELETE FROM tora_no_such_table WHERE id=7;\n END IF;\nEND;\n/\nSELECT 42 FROM dual;\n",
                                { { 1, "!", "SELECT 1 FROM DUAL" }, { 3, "BEGIN", "BEGIN" }, { 6, "BEGIN", "BEGIN" }, { 8, "BEGIN", "BEGIN" }, { 10, "SELECT 42 FROM DUAL", "SELECT 42 FROM DUAL" } },
                                { { 1, "", "BEGIN" }, { 6, "SELECT 42 FROM DUAL", "SELECT 42 FROM DUAL" }, { 10, "", "" } } }
                      << Text { "SELECT 1 FROM dual\r\n\r\nDECLARE\r\n n NUMBER;\r\nBEGIN\r\n IF 1 = 0 THEN\r\n  COMMIT;\r\n END IF;\r\nEND;\r\n/\r\nSELECT 42 FROM dual;\r\n",
                                { { 1, "!", "SELECT 1 FROM DUAL" }, { 7, "DECLARE", "DECLARE" }, { 11, "SELECT 42 FROM DUAL", "SELECT 42 FROM DUAL" } },
                                { { 7, "SELECT 42 FROM DUAL", "SELECT 42 FROM DUAL" } } };
            else if (m_pg)
                texts << Text { "SELECT 1\n\nCREATE PROCEDURE tora_no_such_p() LANGUAGE SQL\nBEGIN ATOMIC\n DELETE FROM tora_no_such_table WHERE id=7;\nEND;\nSELECT 42;\n",
                                { { 1, "!", "SELECT 1" }, { 5, "CREATE PROCEDURE", "CREATE PROCEDURE" }, { 7, "SELECT 42", "SELECT 42" } },
                                { { 5, "SELECT 42", "SELECT 42" }, { 7, "", "" } } }
                      << Text { "CREATE FUNCTION tora_no_such_f(begin atomic) RETURNS integer LANGUAGE SQL\nBEGIN ATOMIC\n SELECT 1;\n DELETE FROM tora_no_such_table WHERE id=7;\nEND;\nSELECT 42;\n",
                                { { 4, "CREATE FUNCTION", "CREATE FUNCTION" }, { 6, "SELECT 42", "SELECT 42" } },
                                { { 4, "SELECT 42", "SELECT 42" } } };
            else
                // with no DELIMITER a routine ends at the ; behind the END of its body
                texts << Text { "SELECT 1\n\nCREATE PROCEDURE tora_no_such_p()\nBEGIN\n IF 1 = 0 THEN\n  DELETE FROM tora_no_such_table WHERE id=7;\n END IF;\nEND;\n\nSELECT 42;\n",
                                { { 1, "!", "SELECT 1" }, { 6, "CREATE PROCEDURE", "CREATE PROCEDURE" }, { 10, "SELECT 42", "SELECT 42" } },
                                { { 6, "SELECT 42", "SELECT 42" }, { 10, "", "" } } }
                      << Text { "CREATE PROCEDURE tora_no_such_p()\nBEGIN\n DELETE FROM tora_no_such_table WHERE id=7;\nEND;\nSELECT 42;\n",
                                { { 3, "CREATE PROCEDURE", "CREATE PROCEDURE" }, { 5, "SELECT 42", "SELECT 42" } },
                                { { 3, "SELECT 42", "SELECT 42" } } }
                      // a body that is one IF: nothing in it stands alone
                      << Text { "CREATE PROCEDURE tora_no_such_p()\nIF 1=0 THEN\n  SELECT 1;\n  DELETE FROM tora_no_such_table WHERE id=7;\nEND IF;\nSELECT 42;\n",
                                { { 4, "CREATE PROCEDURE", "CREATE PROCEDURE" }, { 6, "SELECT 42", "SELECT 42" } },
                                { { 1, "SELECT 42", "SELECT 42" } } }
                      // a DELIMITER line below a statement with no ; ends it, as a block would
                      << Text { "SELECT 1\n\nDELIMITER //\nCREATE PROCEDURE tora_no_such_p()\nBEGIN\n IF 0 THEN SELECT 1;\n DELETE FROM tora_no_such_table WHERE id=7;\n END IF;\nEND//\nDELIMITER ;\nSELECT 42;\n",
                                { { 1, "!", "SELECT 1" }, { 7, "CREATE PROCEDURE", "CREATE PROCEDURE" }, { 11, "SELECT 42", "SELECT 42" } },
                                { { 1, "", "CREATE PROCEDURE" }, { 7, "SELECT 42", "SELECT 42" } } };
            QStringList alone;
            const auto read = [&](const toSyntaxAnalyzer::statement &at) {
                return at.none ? (at.refused ? "!" + at.why : QString()) : at.sql.simplified().toUpper();
            };
            const auto matches = [](const QString &found, const char *wanted) {
                const QString want = QString::fromLatin1(wanted);
                return want == "!" ? found.startsWith("!NOT RUN: NOTHING ENDS THE STATEMENT AT LINE 1", Qt::CaseInsensitive)
                                   : want.isEmpty() ? found.isEmpty() : found.startsWith(want);
            };
            for (const bool ends : { false, true })
            {
                const QString mode = ends ? "blank lines end" : "only written ends";
                configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(ends));
                for (const Text &one : std::as_const(texts))
                {
                    sheet->editor()->setText(one.text);
                    for (const Where &where : one.at)
                    {
                        sheet->editor()->setCursorPosition(where.line - 1, 1);
                        const QString found = read(sheet->editor()->currentStatementWaited());
                        if (!matches(found, ends ? where.blank : where.written))
                            alone << QString("%1, line %2: [%3], wanted [%4]").arg(mode).arg(where.line).arg(found.left(70), ends ? where.blank : where.written);
                    }
                    for (const Where &where : one.step)
                    {
                        sheet->editor()->setCursorPosition(where.line - 1, 1);
                        const toSyntaxAnalyzer::statement from = sheet->editor()->currentStatementWaited();
                        int nextLine = 0, nextColumn = 0;
                        QString next;
                        // Step stays on a statement it refuses
                        if (!from.none && sheet->editor()->analyzer()->statementAfter(from, nextLine, nextColumn))
                        {
                            sheet->editor()->setCursorPosition(nextLine, nextColumn);
                            next = read(sheet->editor()->currentStatementWaited());
                        }
                        if (!matches(next, ends ? where.blank : where.written))
                            alone << QString("%1, Step from line %2: [%3], wanted [%4]").arg(mode).arg(where.line).arg(next.left(70), ends ? where.blank : where.written);
                    }
                }
            }
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            // Run Script refuses the whole text before sending anything
            // (what follows the unended text is harmless should it run)
            const QString script = m_oracle ? QString("DELETE FROM tora_no_such_table WHERE id=7\n\nBEGIN\n NULL;\nEND;\n/\n")
                                 : m_pg ? QString("DELETE FROM tora_no_such_table WHERE id=7\n\nCREATE FUNCTION pg_temp.tora_no_such_f() RETURNS int LANGUAGE SQL\nBEGIN ATOMIC\n SELECT 1;\nEND;\n")
                                 : QString("DELETE FROM tora_no_such_table WHERE id=7\n\nBEGIN NOT ATOMIC\n SELECT 1;\nEND;\n");
            sheet->editor()->setText(script);
            const QStringList sentBefore = said("tora_no_such_table").isEmpty() ? QStringList() : QStringList { said("tora_no_such_table") };
            QString output;
            if (trigger(sheet, "Execute all statements"))
            {
                waitRan(sheet, 30);
                if (QPlainTextEdit *box = sheet->findChild<QPlainTextEdit*>("scriptOutput"))
                    output = box->toPlainText().simplified();
            }
            const bool sentNothing = said("tora_no_such_table") == sentBefore.value(0);
            if (!output.startsWith("Not run: nothing ends the statement at line 1, and a block or routine begins at line 3") || !sentNothing)
                alone << QString("Run Script: output [%1], sent nothing: %2").arg(output.left(120)).arg(sentNothing);
            sheet->editor()->setModified(false);
            step("SQL Editor: a block or routine behind a blank line whose ; above is forgotten stays whole; the text above is refused, also by Run Script, and Step goes past the block",
                 alone.isEmpty(), alone.isEmpty() ? QString("%1 texts, both choices; Run Script refused before sending").arg(texts.size()) : alone.join("; "));
        }
        if (alive)
        {
            // several statements selected: each runs in its order, and the first that fails ends it
            const QString dual = m_oracle ? " from dual" : "";
            const auto selected = [&](const QString &text)
            {
                sheet->editor()->setText(text);
                sheet->editor()->selectAll();
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                trigger(sheet, "Execute current statement");
                wait(100);
                waitUntil([&]() { return !toQuestion::open(); }, 20);
                sheet->editor()->setModified(false);
                return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            };
            // (the last being a query, its rows are in the grid)
            selected("select 1 a" + dual + ";\nselect 2 b" + dual + ";\n");
            frontTab(sheet, "Result");
            QStringList lastRow;
            waitForRows(sheet, 10, &lastRow);
            const QString both = lastRow.value(0) == "2" ? QString("All 2 selected statements ran") : "the grid holds: " + lastRow.join(", ");
            const QString broken = selected("select 1 a" + dual + ";\nselect * from tora_no_such_table_here;\nselect 3 c" + dual + ";\n");
            step("SQL Editor: several statements selected run in their order, and the first that fails ends it",
                 both.startsWith("All 2 selected statements ran") && broken.startsWith("1 of the 3 selected statements ran; statement 2 failed"),
                 both + " || " + broken);
            // a selection of only a comment runs nothing, and says so
            const QString comment = selected("-- only a comment here\n");
            step("SQL Editor: a selection with nothing to run in it says so",
                 comment.startsWith("Nothing to run"), comment);
            // Search and replace in the editor
            {
                m_doing = "Search and replace";
                toScintilla *editor = sheet->editor();
                const Search::SearchFlags plain = Search::Plaintext | Search::Forward;
                const auto filled = [&](const QString &text, int at)
                {
                    editor->findStop();
                    editor->setText(text);
                    editor->SendScintilla(QsciScintilla::SCI_GOTOPOS, at);
                };
                // every byte a search mark lies on
                const auto marked = [&]()
                {
                    QStringList at;
                    const long length = editor->SendScintilla(QsciScintilla::SCI_GETLENGTH);
                    for (long position = 0; position < length; ++position)
                        for (int indicator = 3; indicator < 32; ++indicator)
                            if (editor->SendScintilla(QsciScintilla::SCI_INDICATORVALUEAT, indicator, position))
                            {
                                at << QString::number(position);
                                break;
                            }
                    return at.join(",");
                };
                QStringList all;
                // capitals not told apart: what was put in is found by the same search
                filled("select id, id", 9);
                editor->findText("id", "ID", plain | Search::ReplaceAll);
                all << editor->text();
                editor->undo();
                all << editor->text();
                // the replacement holds the text looked for
                filled("select id, id", 13);
                editor->findText("id", "order_id", plain | Search::CaseSensitive | Search::ReplaceAll);
                all << editor->text();
                // matches side by side, a shorter text and none at all
                filled("abab ab", 3);
                editor->findText("ab", "b", plain | Search::ReplaceAll);
                all << editor->text();
                filled("x-x-x", 0);
                editor->findText("x", "", plain | Search::ReplaceAll);
                all << editor->text();
                // a regular expression that matches nothing of a length
                filled(QString::fromUtf8("select 1\nselect 2\ncaf\xc3\xa9"), 4);
                const bool emptyFound = editor->findText("^", QString(), Search::Regexp | Search::Forward | Search::Search);
                const QString emptyMarks = marked();
                editor->findText("^", "-- ", Search::Regexp | Search::Forward | Search::ReplaceAll);
                all << editor->text().replace('\n', '|');
                step("Search and replace: \"Replace all\" changes each match once, as one step of Undo, and a regular expression that matches nothing of a length ends",
                     all == QStringList({ "select ID, ID", "select id, id", "select order_id, order_id", "bb b", "--", QString::fromUtf8("-- select 1|-- select 2|-- caf\xc3\xa9") })
                     && emptyMarks.isEmpty(),
                     all.join(" / ") + QString("; \"^\" found: %1, bytes marked: [%2]").arg(emptyFound).arg(emptyMarks));

                // the bar: Enter in Find goes to a match, Enter in Replace changes that one and goes to the next
                toSearchReplaceDocklet &bar = toSearchReplaceDockletSingle::Instance();
                QComboBox *find = bar.findChild<QComboBox*>("SearchText"), *with = bar.findChild<QComboBox*>("ReplacementText");
                QComboBox *mode = bar.findChild<QComboBox*>("SearchMode");
                QCheckBox *words = bar.findChild<QCheckBox*>("WholeWords"), *capitals = bar.findChild<QCheckBox*>("MatchCase");
                QStringList steps;
                if (find && with && mode && words && capitals && find->lineEdit() && with->lineEdit())
                {
                    const int modeWas = mode->currentIndex();
                    const bool wordsWas = words->isChecked(), capitalsWas = capitals->isChecked();
                    mode->setCurrentIndex(0);
                    words->setChecked(false);
                    capitals->setChecked(true);
                    filled("select id, id", 0);
                    bar.registerEdit(editor);
                    find->setEditText("id");
                    with->setEditText("order_id");
                    const auto selection = [&]()
                    {
                        return QString("%1-%2").arg(editor->SendScintilla(QsciScintilla::SCI_GETSELECTIONSTART))
                               .arg(editor->SendScintilla(QsciScintilla::SCI_GETSELECTIONEND));
                    };
                    emit find->lineEdit()->returnPressed();
                    steps << editor->text() + " " + selection();
                    emit with->lineEdit()->returnPressed();
                    steps << editor->text() + " " + selection();
                    emit with->lineEdit()->returnPressed();
                    steps << editor->text() + " " + selection();
                    // with no match selected, the next one from the cursor on is the one changed
                    filled("id one, id two", 3);
                    emit with->lineEdit()->returnPressed();
                    steps << editor->text() + " " + selection();
                    mode->setCurrentIndex(modeWas);
                    words->setChecked(wordsWas);
                    capitals->setChecked(capitalsWas);
                    find->setEditText(QString());
                    with->setEditText(QString());
                }
                step("Search and replace: Enter in Replace changes the match that Find went to, then goes to the next one",
                     steps == QStringList({ "select id, id 7-9", "select order_id, id 17-19", "select order_id, order_id 13-15", "id one, order_id two 0-2" }),
                     steps.isEmpty() ? QString("the bar's fields were not found") : steps.join(" / "));

                // matches are marked where they are, also behind letters of more than one byte
                filled(QString::fromUtf8("caf\xc3\xa9 d\xc3\xa9j\xc3\xa0\nx"), 0);
                editor->findText(QString::fromUtf8("\xc3\xa9"), QString(), plain | Search::Search);
                const QString accents = marked();
                filled(QString::fromUtf8("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 x\nax"), 0);
                editor->findText("x", QString(), plain | Search::Search);
                const QString behind = marked();
                filled("a id, id", 0);
                editor->findText("id", QString(), plain | Search::Search);
                const QString simple = marked();
                step("Search: every match is marked, also a letter of two bytes and a match behind such letters",
                     accents == "3,4,7,8" && behind == "9,12" && simple == "2,3,6,7",
                     QString("\"\xc3\xa9\" in \"caf\xc3\xa9 d\xc3\xa9j\xc3\xa0\": bytes %1; \"x\" behind four of them: %2; \"id\" twice: %3").arg(accents, behind, simple));
                // Find Previous goes back a match at a time; a match without length
                // is left for the next one; the same text as replacement sets the case
                const auto at = [&]() { return QString::number(editor->SendScintilla(QsciScintilla::SCI_GETSELECTIONSTART)); };
                QStringList back, forth, lines, linesBack;
                filled("abc 1 abc 2 abc", 15);
                for (int i = 0; i < 4; ++i)
                {
                    editor->findText("abc", QString(), Search::Plaintext | Search::Backward | Search::Search);
                    back << at();
                }
                for (int i = 0; i < 3; ++i)
                {
                    editor->findText("abc", QString(), plain | Search::Search);
                    forth << at();
                }
                // (the cursor is at a line's beginning: the next one is the match to go to)
                filled("a\nb\nc", 0);
                for (int i = 0; i < 4; ++i)
                {
                    editor->findText("^", QString(), Search::Regexp | Search::Forward | Search::Search);
                    lines << at();
                }
                for (int i = 0; i < 3; ++i)
                {
                    editor->findText("^", QString(), Search::Regexp | Search::Backward | Search::Search);
                    linesBack << at();
                }
                filled("x = 1 or X = 2", 0);
                editor->findText("x", "x", plain | Search::ReplaceAll);
                const QString sameCase = editor->text();
                step("Search: Previous goes back one match at a time, a match without length is left behind in either direction, and the text itself as replacement sets its case",
                     back.join(",") == "12,6,0,12" && forth.join(",") == "0,6,12" && lines.join(",") == "2,4,0,2" && linesBack.join(",") == "0,4,2"
                     && sameCase == "x = 1 or x = 2",
                     QString("back %1; forward again %2; \"^\" forward %3, back %4; x by x: [%5]").arg(back.join(","), forth.join(","), lines.join(","), linesBack.join(","), sameCase));
                editor->findStop();
                editor->setText(QString());
                editor->setModified(false);
            }
            // text the assistant writes leaves no selection behind: Execute ran
            // the statement the last run had highlighted, now other text
            {
                toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                QStringList left;
                const QList<QPair<QString, toAssistantContext::WriteMode>> modes {
                    { "replace", toAssistantContext::ReplaceAll },
                    { "insert", toAssistantContext::InsertAtCursor },
                    { "replace_selection", toAssistantContext::ReplaceSelection } };
                for (const auto &mode : modes)
                {
                    sheet->editor()->setText("select 1 a" + dual + ";\n\nselect 2 b" + dual + ";\n");
                    sheet->editor()->setSelection(2, 0, 2, 10);
                    session->writeEditor("-- written\nselect 3 c" + dual + ";\n", mode.second);
                    if (sheet->editor()->hasSelectedText())
                        left << mode.first + ": [" + sheet->editor()->selectedText() + "]";
                }
                // and Execute right after a replace runs the new text's statement
                sheet->editor()->setText("select 1 a" + dual + ";\n\nselect 2 b" + dual + ";\n");
                sheet->editor()->setCursorPosition(2, 3);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                trigger(sheet, "Execute current statement");
                wait(1500);
                session->writeEditor("-- written\nselect 3 c" + dual + ";\n", toAssistantContext::ReplaceAll);
                QStringList row;
                const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &row);
                const QString status = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                left << QString("after replace: selected [%1] ran [%2] status [%3]")
                        .arg(sheet->editor()->selectedText(), row.join(" | "), status);
                delete session.data();
                sheet->editor()->setModified(false);
                step("Assistant: text written into the editor leaves no selection that Execute would run",
                     left.size() == 1 && ran && row.join(" ").contains("3"), left.join("; "));
            }
            // the steps after this one work on the statement the editor began with
            sheet->editor()->setText(m_mysql ? "select now(), current_user()" : m_pg ? "select now(), current_user" : "select sysdate, user from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            sheet->editor()->setModified(false);
            wait(500);
        }
        if (alive && m_oracle)
        {
            // an invalid synonym is compiled again; a public one by ALTER PUBLIC SYNONYM
            const toConnectionTraits &traits = m_connection->getTraits();
            const QString me = otherSession("select user from dual");
            const auto run = [&](const QString &sql) -> QString
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                    return QString();
                }
                catch (const QString &problem) { return problem; }
            };
            run("drop synonym TORA_SYN_S");
            run("drop table TORA_SYN_T");
            QString problem = run("create table TORA_SYN_T (X number)");
            problem += run("create synonym TORA_SYN_S for TORA_SYN_T");
            problem += run("drop table TORA_SYN_T");
            problem += run("create table TORA_SYN_T (X number)");
            const QString status = "select status from user_objects where object_name = 'TORA_SYN_S'";
            const QString before = otherSession(status);
            const QString sql = toInvalid::recompileSql(me, "TORA_SYN_S", "SYNONYM", traits);
            problem += run(sql);
            const QString after = otherSession(status);
            run("drop synonym TORA_SYN_S");
            run("drop table TORA_SYN_T");
            step("Invalid Objects: an invalid synonym is compiled again, a public one by ALTER PUBLIC SYNONYM",
                 problem.isEmpty() && before == "INVALID" && after == "VALID"
                 && toInvalid::recompileSql("PUBLIC", "Some Name", "SYNONYM", traits) == "ALTER PUBLIC SYNONYM \"Some Name\" COMPILE",
                 QString("%1 -> %2 by %3 %4").arg(before, after, sql, problem));
        }
        if (alive && m_mysql)
        {
            // EXPLAIN FORMAT=JSON read into the plan tree: the query above
            // has no table; a table's row says how it is read
            const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE");
            QStringList explained;
            for (const QString &sql : { QString("select now(), current_user()"),
                                        table.isEmpty() ? QString() : QString("select * from %1 where id = 2").arg(table) })
            {
                if (sql.isEmpty())
                    continue;
                sheet->editor()->setText(sql);
                sheet->editor()->setCursorPosition(0, 5);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                if (!trigger(sheet, "Explain plan of current statement") && !trigger(sheet, "Explain plan"))
                    break;
                QString text;
                const QString want = sql.contains(" where ") ? QString("TABLE") : QString("QUERY BLOCK");
                for (int waited = 0; waited < 10000 && !text.contains(want); waited += 500)
                {
                    wait(500);
                    text.clear();
                    for (const QStringList &line : toAssistantGui::readGrid(sheet, 20, "Operation").rows)
                        text += line.join(" ").simplified() + " / ";
                }
                alive = look("explain plan");
                explained << text;
                if (!alive)
                    break;
            }
            picture("sql-editor-plan");
            const bool ok = explained.size() == (table.isEmpty() ? 1 : 2) && explained.first().contains("QUERY BLOCK")
                            && (table.isEmpty() || (explained.last().contains("TABLE") && explained.last().contains("PRIMARY")));
            step("SQL Editor: explain plan", ok, explained.isEmpty() ? QString("the action was not found or is disabled") : explained.join(" || ").left(300));
            sheet->editor()->setModified(false);
        }
        if (alive && m_pg)
        {
            // EXPLAIN (FORMAT JSON) read into the plan tree: the query above
            // is a Result; a table's row names it; a DELETE is planned, not run
            const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE").toLower();
            const QString before = table.isEmpty() ? QString() : otherSession("select count(*) from " + table);
            QStringList explained;
            for (const QString &sql : { QString("select now(), current_user"),
                                        table.isEmpty() ? QString() : QString("select * from %1 where id = 2").arg(table),
                                        table.isEmpty() ? QString() : QString("delete from %1").arg(table) })
            {
                if (sql.isEmpty())
                    continue;
                sheet->editor()->setText(sql);
                sheet->editor()->setCursorPosition(0, 5);
                sheet->editor()->setFocus();
                QCoreApplication::processEvents();
                if (!trigger(sheet, "Explain plan of current statement") && !trigger(sheet, "Explain plan"))
                    break;
                QString text;
                const QString want = sql.startsWith("delete") ? QString("Delete") : sql.contains(" where ") ? table : QString("Result");
                for (int waited = 0; waited < 10000 && !text.contains(want); waited += 500)
                {
                    wait(500);
                    text.clear();
                    for (const QStringList &line : toAssistantGui::readGrid(sheet, 20, "Operation").rows)
                        text += line.join(" ").simplified() + " / ";
                }
                alive = look("explain plan");
                explained << text;
                if (!alive)
                    break;
            }
            picture("sql-editor-plan");
            const QString after = table.isEmpty() ? QString() : otherSession("select count(*) from " + table);
            const bool ok = explained.size() == (table.isEmpty() ? 1 : 3) && explained.first().contains("Result")
                            && (table.isEmpty() || (explained.at(1).contains(table) && explained.at(2).contains("Delete")
                                                    && before == after && !sheet->hasTransaction()));
            step("SQL Editor: explain plan (a DELETE is planned, not run)", ok,
                 explained.isEmpty() ? QString("the action was not found or is disabled")
                 : explained.join(" || ").left(300) + QString("; rows before %1, after %2").arg(before, after));
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            const bool explained = trigger(sheet, "Explain plan of current statement") || trigger(sheet, "Explain plan");
            wait(3000);
            picture("sql-editor-plan");
            alive = look("explain plan");
            const toAssistantContext::Grid plan = toAssistantGui::readGrid(sheet, 20);
            QString text;
            for (const QStringList &line : plan.rows)
                text += line.join(" ") + " / ";
            step("SQL Editor: explain plan", explained && text.contains("SELECT STATEMENT", Qt::CaseInsensitive),
                 !explained ? QString("the action was not found or is disabled") : text.isEmpty() ? QString("the plan is empty") : text);

            // an explain and a cursor's plan read in the same widget at once:
            // the cursor's end let the explain's session go, and the explain
            // then read its plan on none (TOra ended, SIGSEGV)
            {
                // run here, so the cursor is in the shared pool whatever its size
                otherSession("select sysdate, user from dual");
                QString sqlId = otherSession("select sql_id || ',' || child_number from v$sql "
                                             "where sql_text like 'select sysdate, user from dual%' and rownum = 1");
                toResultPlanAbstr *plan = nullptr;
                for (toResultPlanAbstr *each : sheet->findChildren<toResultPlanAbstr*>())
                    plan = plan ? plan : each;
                int rounds = 0;
                if (plan && sqlId.contains(','))
                    for (; rounds < 5 && alive; ++rounds)
                    {
                        plan->queryPlanTable(toQueryParams() << QString("select * from dual"));
                        plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                        wait(2500);
                        alive = look("explain with a cursor's plan read at the same time");
                    }
                // and a cursor's plan alone fills the tree
                int planRows = -1;
                if (plan && sqlId.contains(',') && alive)
                {
                    plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                    QTreeView *tree = nullptr;
                    for (QTreeView *each : plan->findChildren<QTreeView*>())
                        tree = tree ? tree : each;
                    waitUntil([&]() { planRows = tree && tree->model() ? tree->model()->rowCount() : -2; return planRows > 0; }, 10);
                }
                // a read of a plan that fails ends too: the pane waited for it for
                // good, blank, and the error was never said ("x" is no child number)
                if (plan && sqlId.contains(',') && alive)
                {
                    if (m_window && m_window->statusBar())
                        m_window->statusBar()->clearMessage();
                    // the message is taken as it is shown: under load another message
                    // may replace it before the status line is next looked at
                    QString said;
                    QMetaObject::Connection heard;
                    if (m_window && m_window->statusBar())
                        heard = QObject::connect(m_window->statusBar(), &QStatusBar::messageChanged, m_window->statusBar(),
                                                 [&said](const QString &text) { if (text.contains("ORA-")) said = text; });
                    // The error comes only while the cursor is in the shared pool: with
                    // no row of that SQL ID the database never looks at the child number
                    // and gives an empty plan, no error (the step failed so whenever the
                    // cursor had aged out, on a busy database). So the cursor is loaded
                    // again and its SQL ID read anew before the read, and once more
                    // should the read have ended with nothing said.
                    int primed = 0;
                    for (int round = 0; round < 3 && !said.contains("ORA-"); ++round)
                    {
                        otherSession("select sysdate, user from dual");
                        const QString now = otherSession("select sql_id || ',' || child_number from v$sql "
                                                         "where sql_text like 'select sysdate, user from dual%' and rownum = 1");
                        if (now.contains(','))
                            sqlId = now;
                        ++primed;
                        plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << QString("x"));
                        // (or in TOra's window of warnings: where it is said first is a matter of timing)
                        waitUntil([&]()
                        {
                            if (!said.contains("ORA-"))
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible() && message->Message->text().contains("ORA-01722"))
                                            said = message->Message->text().simplified().left(120);
                            return said.contains("ORA-");
                        }, 15);
                    }
                    QObject::disconnect(heard);
                    wait(600);
                    plan->grab();   // draws it: a pane still waiting puts its cover up here
                    bool covered = false;
                    for (toWorkingWidget *cover : plan->findChildren<toWorkingWidget*>())
                        covered = covered || cover->isVisible();
                    // and the next plan is shown
                    plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                    {
                        QTreeView *tree = nullptr;
                        for (QTreeView *each : plan->findChildren<QTreeView*>())
                            tree = tree ? tree : each;
                        waitUntil([&]() { return tree && tree->model() && tree->model()->rowCount() > 0; }, 10);
                        wait(300);
                    }
                    plan->grab();
                    bool coveredAfter = false;
                    for (toWorkingWidget *cover : plan->findChildren<toWorkingWidget*>())
                        coveredAfter = coveredAfter || cover->isVisible();
                    step("Plan pane: a read of a plan that fails says its error and leaves the pane ready",
                         said.contains("ORA-") && !covered && !coveredAfter,
                         QString("status [%1]; still covered after the failure: %2; after the next plan: %3; cursor loaded %4 time(s)").arg(said.left(80), covered ? "yes" : "no", coveredAfter ? "yes" : "no").arg(primed));
                    // the error the step asked for, in TOra's window of warnings: taken away
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (toMessage *message = qobject_cast<toMessage*>(top))
                            if (message->isVisible() && message->Message->text().contains("ORA-01722"))
                            {
                                message->Message->clear();
                                message->hide();
                            }
                    alive = look("a plan read that fails");
                    // an explain that fails says the database's error, not that
                    // its session was closed (the explain's end, which follows
                    // the error, said that over it)
                    if (m_window && m_window->statusBar())
                        m_window->statusBar()->clearMessage();
                    plan->queryPlanTable(toQueryParams() << QString("select * from tora_no_such_table_x"));
                    QString failed;
                    waitUntil([&]() { failed = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString(); return failed.contains("ORA-00942"); }, 30);
                    wait(1500);
                    const QString later = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                    // and the next explain shows its plan
                    plan->queryPlanTable(toQueryParams() << QString("select * from dual"));
                    QTreeView *tree = nullptr;
                    for (QTreeView *each : plan->findChildren<QTreeView*>())
                        tree = tree ? tree : each;
                    int next = -1;
                    waitUntil([&]() { next = tree && tree->model() ? tree->model()->rowCount() : -2; return next > 0; }, 30);
                    step("Plan pane: an explain that fails says the database's error, and the next explain shows its plan",
                         failed.contains("ORA-00942") && !later.contains("session was closed") && next > 0,
                         QString("status [%1], then [%2]; next plan: %3 rows").arg(failed.left(80), later.left(80)).arg(next));
                    alive = look("an explain that fails");
                }
                if (plan && sqlId.contains(','))
                    step("SQL Editor: an explain and a cursor's plan read at once in the same plan widget leave TOra running, and a cursor's plan fills the tree",
                         alive && rounds == 5 && planRows > 0, QString("%1 rounds; cursor %2: %3 rows in the tree").arg(rounds).arg(sqlId).arg(planRows));
                else
                    printf("SKIP  SQL Editor: an explain and a cursor's plan read at once: %s\n", plan ? "no cursor of the test's statement in V$SQL" : "no plan widget");
            }

            // a statement never run is explained, not the one last executed
            // (the plan of that one came, or nothing)
            sheet->editor()->setText("select table_name from user_tables where table_name like 'X%'");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Explain plan of current statement") || trigger(sheet, "Explain plan");
            // a plan of a dictionary view can take more than a few seconds
            // on a cold database
            QString other, front;
            for (int waited = 0; waited < 20000 && !other.contains("SELECT STATEMENT", Qt::CaseInsensitive); waited += 1000)
            {
                wait(1000);
                other.clear();
                for (const QStringList &line : toAssistantGui::readGrid(sheet, 40, "Operation").rows)
                    other += line.join(" ") + " / ";
            }
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                if (tabs->isVisible() && tabs->count() > 3)
                    front = tabs->tabText(tabs->currentIndex()).remove('&');
            step("SQL Editor: explain plan of a statement not run, not of the last one",
                 other.contains("SELECT STATEMENT", Qt::CaseInsensitive) && !other.contains("FAST DUAL", Qt::CaseInsensitive),
                 (other.isEmpty() ? QString("the plan is empty") : other.left(200)) + " (in front: " + front + ")");
            sheet->editor()->setModified(false);
        }
    }
    else if (alive)
        step("SQL Editor: execute a query", false, "no SQL Editor window was opened");

    // ---- the Schema Browser: the list of tables, one table, its data
    if (alive && browser)
    {
        m_doing = "Schema Browser";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        // the names of a schema of some thousand objects, over a slow line, take their time
        const bool listed = waitForRows(browser, 120);
        QString why;
        if (!listed)
        {
            // what there is to see, for the one who reads the failure
            const toAssistantContext::Grid seen = toAssistantGui::readGrid(browser, 3);
            int views = 0, showing = 0, withRows = 0;
            for (QTableView *view : browser->findChildren<QTableView*>())
            {
                ++views;
                showing += view->isVisible() ? 1 : 0;
                withRows += view->model() && view->model()->rowCount() > 0 ? 1 : 0;
            }
            why = QString("no table was listed in 2 minutes (%1; %2 grids, %3 showing, %4 with rows; the browser shows: %5; in front: %6)")
                  .arg(seen.problem.isEmpty() ? QString("the grid read has %1 rows").arg(seen.rows.size()) : seen.problem)
                  .arg(views).arg(showing).arg(withRows).arg(browser->isVisible() ? "yes" : "no")
                  .arg(toWorkSpaceSingle::Instance().currentTool() == browser ? "the browser" : "another tool");
            QStringList combos;
            for (const QComboBox *combo : browser->findChildren<QComboBox*>())
                if (combo->isVisible())
                    combos << QString("%1 of %2").arg(combo->currentText().left(30)).arg(combo->count());
            why += QString("; its schema: \"%1\"; the connection's: \"%2\"; drop-downs: %3; the cache of names is being read: %4")
                   .arg(browser->schema(), m_connection->defaultSchema(), combos.join(", "),
                        m_connection->getCache().cacheRefreshRunning() ? "yes" : "no");
        }
        step("Schema Browser: the list of tables", listed, why);
        alive = look("the list of tables");
        picture("schema-browser-tables");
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
                // until its columns are listed
                waitUntil([&]
                {
                    for (toResultCols *cols : browser->findChildren<toResultCols*>("columnsWidget"))
                        if (cols->isVisible())
                            for (toResultTableView *view : cols->findChildren<toResultTableView*>())
                                if (view->model() && view->model()->rowCount() > 0)
                                    return true;
                    return false;
                }, 30);
                wait(500);
                alive = look("choose a table");
                step("Schema Browser: choose a table", alive, list->model()->index(0, 1).data().toString());
                // its Columns tab, in front after the choice: the columns of the
                // table under the headings of TOra's grid, not a dictionary view's
                {
                    int rows = -1;
                    QString heading;
                    for (toResultCols *cols : browser->findChildren<toResultCols*>("columnsWidget"))
                        if (cols->isVisible())
                            for (toResultTableView *view : cols->findChildren<toResultTableView*>())
                                if (view->model())
                                {
                                    rows = view->model()->rowCount();
                                    heading = view->model()->headerData(1, Qt::Horizontal).toString();
                                }
                    step("Schema Browser: the Columns tab", rows > 0 && heading == "Column Name",
                         QString("%1 columns, the first heading \"%2\"").arg(rows).arg(heading));
                }
                // its Indexes tab: the list, and below it the parameters of the first index
                {
                    bool there = false;
                    // of the table's own tabs - the ones with a Data tab -, not the browser's tab of all indexes
                    for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    {
                        bool ofTable = false;
                        for (int i = 0; i < tabs->count(); ++i)
                            ofTable = ofTable || tabs->tabText(i).remove('&') == "Data";
                        for (int i = 0; i < tabs->count() && ofTable && !there; ++i)
                            if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Indexes")
                            {
                                tabs->setCurrentIndex(i);
                                there = true;
                            }
                    }
                    int listed = -1, parameters = -1;
                    auto read = [&]
                    {
                        listed = parameters = -1;
                        // MySQL and PostgreSQL: one list of the indexes, no parameters
                        if (!m_oracle)
                            for (toResultTableView *view : browser->findChildren<toResultTableView*>("indexView"))
                                if (view->isVisible() && view->model())
                                    listed = parameters = view->model()->rowCount() > 0 ? 100 : 0;
                        for (toResultTableIndexes *indexes : browser->findChildren<toResultTableIndexes*>())
                            if (indexes->isVisible())
                                for (toResultTableView *view : indexes->findChildren<toResultTableView*>())
                                {
                                    const int rows = view->model() ? view->model()->rowCount() : 0;
                                    if (view->objectName() == "tableIndexes")
                                        listed = rows;
                                    else if (view->objectName() == "tableIndexParameters")
                                        parameters = rows;
                                }
                    };
                    // a table without an index never lists one: that much is
                    // waited for at most; with one, its parameters are
                    waitUntil([&] { read(); return listed > 0; }, 4);
                    if (listed > 0)
                        waitUntil([&] { read(); return parameters > 20; }, 30);
                    alive = look("the Indexes tab");
                    read();
                    // a table without an index has nothing in either part; with one, the lower part is filled
                    step("Schema Browser: the Indexes tab", there && alive && listed >= 0 && (listed == 0 || parameters > 20),
                         QString("%1 index columns, %2 parameters of the first index").arg(listed).arg(parameters));
                }
                // its Data tab
                bool shown = false;
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count() && !shown; ++i)
                        if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                        {
                            tabs->setCurrentIndex(i);
                            shown = true;
                        }
                waitQuiet(30);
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

    // ---- the Code tab: a package's spec read after its body. The two tabs
    // once went by one name, and the spec stayed empty. MySQL has no packages.
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, Code";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        toBrowserCodeWidget *code = browser->findChild<toBrowserCodeWidget*>();
        if (!code)
            step("Schema Browser: a package's spec and body", false, "no code view in the browser");
        else if (package.isEmpty() || package == "(none)")
            step("Schema Browser: a package's spec and body", true, "skipped: the user owns no package body");
        else
        {
            auto shown = [code](const char *view)
            {
                QWidget *page = code->findChild<QWidget*>(QLatin1String(view));
                toSqlText *text = page ? page->findChild<toSqlText*>() : nullptr;
                return text ? text->text().trimmed() : QString();
            };
            code->setCurrentIndex(toBrowserCodeWidget::BodyTab);
            code->changeParams(browser->schema(), package, "PACKAGE");
            // each waited for until its text is there: the body first, since
            // the spec is asked for through the same session behind it
            waitUntil([&] { return !shown("bodyView").isEmpty(); }, 60);
            code->setCurrentIndex(toBrowserCodeWidget::SpecTab);
            waitUntil([&] { return !shown("declarationView").isEmpty(); }, 60);
            const QString body = shown("bodyView"), spec = shown("declarationView");
            const bool ok = body.startsWith("PACKAGE BODY", Qt::CaseInsensitive)
                            && spec.startsWith("PACKAGE", Qt::CaseInsensitive) && !spec.startsWith("PACKAGE BODY", Qt::CaseInsensitive);
            step("Schema Browser: a package's spec and body", ok,
                 QString("%1: spec \"%2\", body \"%3\"").arg(package, spec.left(40).simplified(), body.left(40).simplified()));
        }
    }

    // ---- the DDL tab with the BODY row of a package chosen in the Code tree:
    // the tree names the part "BODY", which is no object type ("Unsupported
    // object type to handle BODY" before)
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, DDL of a package body";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        toBrowserCodeWidget *code = browser->findChild<toBrowserCodeWidget*>();
        toResultCode *ddl = code ? code->findChild<toResultCode*>("extractView") : nullptr;
        if (!code || !ddl)
            step("Schema Browser: the DDL of a package chosen by its body", false, "no DDL tab in the browser");
        else if (package.isEmpty() || package == "(none)")
            step("Schema Browser: the DDL of a package chosen by its body", true, "skipped: the user owns no package body");
        else
        {
            // a warning shown now is the DDL tab's
            auto warning = []()
            {
                QString seen;
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            seen += message->Message->text().simplified().left(200);
                            message->Message->clear();
                            message->hide();
                        }
                return seen;
            };
            warning();
            ddl->clear();
            code->setCurrentWidget(ddl);
            code->changeParams(browser->schema(), package, "BODY");
            waitUntil([ddl] { return !ddl->text().trimmed().isEmpty(); }, 60);
            wait(500);
            const QString text = ddl->text(), shown = warning();
            const bool ok = text.contains(QRegularExpression("PACKAGE\\s+BODY", QRegularExpression::CaseInsensitiveOption)) && shown.isEmpty();
            step("Schema Browser: the DDL of a package chosen by its body", ok,
                 QString("%1: %2 lines").arg(package).arg(text.count('\n')) + (shown.isEmpty() ? QString() : "; warning: " + shown));
        }
    }

    // ---- the Code tab's toolbar: a package chosen in the list, loaded into the PL/SQL Editor
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, Load in PL/SQL Editor";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        QAction *load = browser->findChild<QAction*>("browserLoadCode");
        toBrowserSchemaCodeBrowser *list = browser->findChild<toBrowserSchemaCodeBrowser*>();
        QTabWidget *tabs = nullptr;
        for (QTabWidget *each : browser->findChildren<QTabWidget*>(Qt::FindDirectChildrenOnly))
            tabs = tabs ? tabs : each;
        if (package.isEmpty() || package == "(none)")
            step("Schema Browser: Load in PL/SQL Editor", true, "skipped: the user owns no package body");
        else if (!load || !list || !tabs)
            step("Schema Browser: Load in PL/SQL Editor", false, "no Code tab, list or button");
        else
        {
            // as the user does: "Packages" in the drop-down of object kinds, or the code tab
            QComboBox *kinds = browser->findChild<QComboBox*>("browserObjectType");
            const int packages = kinds ? kinds->findText("Packages") : -1;
            if (kinds && kinds->isVisible() && packages >= 0)
            {
                kinds->setCurrentIndex(packages);
                emit kinds->activated(packages);
            }
            else
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->widget(i)->isAncestorOf(list))
                        tabs->setCurrentIndex(i);
            QModelIndex found;
            for (int tries = 0; tries < 40 && !found.isValid(); ++tries)
            {
                wait(500);
                const QModelIndexList hits = list->model()->match(list->model()->index(0, 0), Qt::DisplayRole, package, 1,
                                                                  Qt::MatchExactly | Qt::MatchRecursive);
                if (!hits.isEmpty())
                    found = hits.first();
            }
            QString text;
            QStringList seen;
            toToolWidget *opened = nullptr;
            if (found.isValid())
            {
                list->setCurrentIndex(found);
                wait(2000);
                picture("schema-browser-packages");
                {
                    // Refresh makes the list anew: the package stays chosen
                    bool emptied = false;
                    const QMetaObject::Connection reset = connect(list->model(), &QAbstractItemModel::modelReset, this, [&emptied]() { emptied = true; });
                    QMetaObject::invokeMethod(browser, "refresh");
                    waitUntil([&] { return emptied && list->currentIndex().isValid(); }, 20);
                    wait(1000);
                    disconnect(reset);
                    const QString again = list->currentIndex().data().toString();
                    step("Schema Browser: the code chosen is chosen again after Refresh", again == package,
                         QString("chosen before: %1; after the list was read anew: %2%3").arg(package, again.isEmpty() ? "nothing" : again,
                                                                                         emptied ? "" : " (the list was not made anew)"));
                }
                load->trigger();
                // until the editor it opens holds the package
                waitUntil([&]
                {
                    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                        if (tool->metaObject()->className() == QByteArray("toPLSQL"))
                            for (toSqlText *editor : tool->findChildren<toSqlText*>())
                                if (editor->text().contains(package, Qt::CaseInsensitive))
                                    return true;
                    return false;
                }, 30);
                wait(500);
                for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                    if (tool->metaObject()->className() == QByteArray("toPLSQL"))
                    {
                        opened = tool;
                        for (toSqlText *editor : tool->findChildren<toSqlText*>())
                        {
                            // the editor writes the code as it is to be run: CREATE OR REPLACE PACKAGE ...
                            const QString first = editor->text().trimmed().section('\n', 0, 0);
                            if (first.contains("PACKAGE", Qt::CaseInsensitive) && first.contains(package, Qt::CaseInsensitive))
                                text = editor->text().trimmed();
                            else if (text.isEmpty() && !first.isEmpty())
                                seen << first.left(60);
                        }
                    }
            }
            step("Schema Browser: Load in PL/SQL Editor", !text.isEmpty(),
                 !found.isValid() ? QString("%1 is not in the Code list").arg(package)
                 : !opened ? QString("no PL/SQL Editor opened") : text.isEmpty() ? QString("the editor shows no package; it shows: %1").arg(seen.join(" | "))
                 : QString("%1: \"%2\"").arg(package, text.left(40).simplified()));
            if (opened)
                toWorkSpaceSingle::Instance().closeToolWidget(opened);
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
        }
    }

    // PostgreSQL folds unquoted names to lower case: its scratch table is tora_edit_test
    m_editTable = m_pg ? QString::fromLocal8Bit(qgetenv("TORA_TEST_EDIT_TABLE")).toLower()
                                   : QString::fromLocal8Bit(qgetenv("TORA_TEST_EDIT_TABLE")).toUpper();
    const QString &editTable = m_editTable;
    if (alive && browser && !editTable.isEmpty())
        editTest(browser, editTable);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        editTypesTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        binaryKeyTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        editWholeTest(browser);
    if (alive && browser && !editTable.isEmpty())
        recordViewTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        recordFormRefreshTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        binaryNotTextTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        editPasteTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        memoNullTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        keyTimeTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        postWarningsTest(browser);
    if (alive && browser && !editTable.isEmpty())
        readBackTest(browser);
    if (alive && browser && !editTable.isEmpty())
        addedStaysTest(browser);
    if (alive && browser && !editTable.isEmpty())
        afterPostTest(browser);
    if (alive && browser && !editTable.isEmpty())
        refusedOnceTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        keyTypesTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        addAfterEditTest(browser);
    if (alive && browser && !editTable.isEmpty())
        addTwiceTest(browser);
    if (alive && browser && !editTable.isEmpty())
        newRowDefaultsTest(browser);
    if (alive && browser && !editTable.isEmpty())
        duplicateXmlTest(browser);
    if (alive && browser && !editTable.isEmpty())
        duplicateStoredTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        duplicateSourceTest(browser);
    if (alive && browser && !editTable.isEmpty())
        duplicateAsShownTest(browser);
    if (alive && browser && !editTable.isEmpty())
    {
        keyMeetsTwoRowsTest(browser);
        ruleWritesRowsTest(browser);
        copyNullKeyTest(browser);
        assistantKeyKindsTest(browser);
        assistantLongValueTest(browser);
    }
    if (alive && browser && !editTable.isEmpty())
        duplicateKeyPartsTest(browser);
    if (alive && browser && !editTable.isEmpty())
        deleteUnchosenTest(browser);
    if (alive && browser && !editTable.isEmpty())
        dragOverCellsTest(browser);
    if (alive && browser && !editTable.isEmpty())
        pageOfTableTest(browser);
    if (alive && browser && !editTable.isEmpty())
        pageStaysTest(browser);
    if (alive && browser && !editTable.isEmpty())
        postedElsewhereTest(browser);
    if (alive && browser && !editTable.isEmpty())
        untouchedRowTest(browser);
    if (alive && browser && !editTable.isEmpty())
        untouchedClickTest(browser);
    if (alive && browser && !editTable.isEmpty())
        refreshAllPagesTest(browser);
    if (alive && browser && !editTable.isEmpty())
        endElsewhereTest(browser);
    if (alive && browser && !editTable.isEmpty())
        gridRefreshTest(browser);
    if (alive && browser && !editTable.isEmpty())
        runAgainTest();
    if (alive && browser && !editTable.isEmpty())
        nullInNewRowTest(browser);
    if (alive && browser && !editTable.isEmpty())
        keyChangedTest(browser);
    if (alive && browser && !editTable.isEmpty())
        backslashModeTest(browser);
    if (alive && browser && !editTable.isEmpty())
        commitWhileReadingTest(browser);
    if (alive && browser && !editTable.isEmpty())
        recordNoKeyTest(browser);
    if (alive && browser && !editTable.isEmpty())
        recordKeyBackTest(browser);
    if (alive && browser && !editTable.isEmpty())
        changeCheckTest(browser);
    if (alive && browser && !editTable.isEmpty())
    {
        exactNamesTest(browser);
        exactTablesTest(browser);
    }
    if (alive && browser && !editTable.isEmpty())
        postReadsCommittedTest(browser);
    if (alive && browser)
        errorAtEventTest();
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        lostSessionTest(browser);
    if (alive && browser && !editTable.isEmpty())
        dataFailuresTest(browser);
    // TORA_SMOKE_ONLY=datatab: the steps up to here, which end with the Data tab's
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("datatab"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
}
