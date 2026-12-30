// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "core/toquestion.h"
#include "main/tosmoketestparts.h"

#include <QDoubleSpinBox>

void toSmokeTest::runPart7()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    // Check syntax (Ctrl+F9) says what it found: it said nothing, error or none
    if (alive && m_oracle && sheet)
    {
        m_doing = "SQL Editor: Check syntax";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        const auto check = [&](const QString &text)
        {
            sheet->editor()->setText(text);
            sheet->editor()->setCursorPosition(0, 0);
            wait(1000);   // the editor reads its statements a moment after the text changes
            QMetaObject::invokeMethod(sheet, "slotParse");
            return sheet->syntaxChecked();
        };
        const QString bad = check("select * from where dual");
        int line = 0, column = 0;
        sheet->editor()->getCursorPosition(&line, &column);
        const QString good = check("select * from dual");
        const QString ddl = check("create table zz_tora_never_made (n number)");
        const QString made = otherSession("select count(*) from user_tables where table_name = 'ZZ_TORA_NEVER_MADE'");
        sheet->editor()->setText(QString());
        sheet->editor()->setModified(false);
        step("SQL Editor: Check syntax names the error and goes to it, says when there is none, and runs no DDL",
             bad.contains("ORA-") && column > 0 && good.contains("No error") && ddl.contains("only") && made == "0",
             QString("an error: %1 (cursor at column %2); none: %3; a CREATE TABLE: %4 (tables made: %5)")
             .arg(bad.left(60), QString::number(column + 1), good, ddl.left(40), made));
    }

    // Saving to a file: the dialog starts in the folder last used, without the
    // name of the file last used there; and a file that exists under the
    // name with its extension added is asked about (it was replaced unasked)
    {
        QTemporaryDir folder;
        const QString there = folder.path() + "/f1.xlsx";
        QFile made(there);
        const bool written = made.open(QIODevice::WriteOnly) && made.write("x") == 1;
        made.close();
        const bool asked = Utils::toSaveReplacesUnasked(folder.path() + "/f1", there);
        const bool notTwice = !Utils::toSaveReplacesUnasked(there, there);   // the dialog asked about that one itself
        const bool notNew = !Utils::toSaveReplacesUnasked(folder.path() + "/f2", folder.path() + "/f2.xlsx");
        const QString base = folder.path() + "/n";
        const bool names = Utils::toSaveName(base, "Spec & Body (*.pls)") == base + ".pls"
                           && Utils::toSaveName(base, "SQL (*.sql *.pkg)") == base + ".sql"
                           && Utils::toSaveName(base, "All (*)") == base
                           && Utils::toSaveName(base, "All files (*.*)") == base
                           && Utils::toSaveName(base, QString()) == base
                           && Utils::toSaveName(base, "All (All)") == base
                           && Utils::toSaveName(base + ".txt", "SQL (*.sql)") == base + ".txt"
                           && Utils::toSaveName(base, "*.sql;;*.txt") == base + ".sql";
        step("Save to a file: a name without an extension takes that of the type chosen, and none with \"All\"; one with an extension is kept",
             names, QString("pls: %1, all: %2").arg(Utils::toSaveName(base, "Spec & Body (*.pls)"), Utils::toSaveName(base, "All (*)")));
        step("Save to a file: starts in the last folder without the last name; asks before replacing a file whose extension it added",
             written && Utils::toSaveFolder(there) == folder.path() && Utils::toSaveFolder(folder.path()) == folder.path() && asked && notTwice && notNew,
             QString("folder of %1: %2; asked %3, not twice %4, not for a new file %5").arg(there, Utils::toSaveFolder(there)).arg(asked).arg(notTwice).arg(notNew));
        // an export's own extension, added to a name that ends otherwise
        {
            QDir(folder.path()).mkdir("dir.v1");
            for (const QString &name : { QString("report.v2.xlsx"), QString("REPORT.XLSX") })
            {
                QFile file(folder.filePath(name));
                if (file.open(QIODevice::WriteOnly))
                    file.write("the workbook that was there");
            }
            m_answersOwn = true;
            int questions = 0;
            const auto ask = [&](const QString &given, QMessageBox::StandardButton answer)
            {
                QTimer timer;
                connect(&timer, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->button(answer))
                        {
                            ++questions;
                            box->button(answer)->click();
                        }
                });
                timer.start(150);
                return Utils::toExportFilename(folder.filePath(given), ".xlsx", m_window);
            };
            const QString refusedName = ask("report.v2", QMessageBox::No);
            const int afterNo = questions;
            const QString acceptedName = ask("report.v2", QMessageBox::Yes);
            const int afterYes = questions;
            const QString upper = ask("REPORT.XLSX", QMessageBox::No);
            const QString fresh = ask("budget.2026", QMessageBox::No);
            const QString inDotted = ask("dir.v1/report", QMessageBox::No);
            m_answersOwn = false;
            step("Export to a workbook: a name that gains \".xlsx\" is asked about when a file of the full name is there, and only then",
                 refusedName.isEmpty() && afterNo == 1 && acceptedName == folder.filePath("report.v2.xlsx") && afterYes == 2
                 && upper == folder.filePath("REPORT.XLSX") && fresh == folder.filePath("budget.2026.xlsx")
                 && inDotted == folder.filePath("dir.v1/report.xlsx") && questions == 2,
                 QString("No gave [%1], Yes gave [%2], upper case [%3], a new name [%4], a dot in the folder only [%5]; questions: %6")
                 .arg(refusedName, QFileInfo(acceptedName).fileName(), QFileInfo(upper).fileName(), QFileInfo(fresh).fileName(),
                      QFileInfo(inDotted).fileName()).arg(questions));
        }
    }

    // A click on the number of a row selects the row (a grid that numbers its rows)
    {
        toResultTableView *numbered = nullptr;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            for (toResultTableView *each : tool->findChildren<toResultTableView*>())
                if (!numbered && each->model() && each->model()->rowCount() >= 2 && each->model()->columnCount() >= 2 && !each->isColumnHidden(0)
                        && !qobject_cast<toResultTableViewEdit*>(each))
                    numbered = each;
        if (!numbered)
            step("Result grid: a click on a row's number selects the row: skipped", true, "no grid with numbered rows is open");
        else
        {
            // real presses on the cells: the grid's own handling of them is part of what is tested
            auto press = [&](int row, Qt::KeyboardModifiers keys)
            {
                numbered->scrollTo(numbered->model()->index(row, 0));
                const QPoint at = numbered->visualRect(numbered->model()->index(row, 0)).center();
                QMouseEvent down(QEvent::MouseButtonPress, at, numbered->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, keys);
                QApplication::sendEvent(numbered->viewport(), &down);
                QMouseEvent up(QEvent::MouseButtonRelease, at, numbered->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, keys);
                QApplication::sendEvent(numbered->viewport(), &up);
            };
            numbered->clearSelection();
            press(1, Qt::NoModifier);
            const QModelIndexList one = numbered->selectionModel()->selectedIndexes();
            bool whole = !one.isEmpty();
            for (const QModelIndex &index : one)
                whole = whole && index.row() == 1;
            step("Result grid: a click on a row's number selects the row", whole && one.size() == numbered->model()->columnCount(),
                 QString("%1 cells selected of %2 columns").arg(one.size()).arg(numbered->model()->columnCount()));
            // Ctrl adds a row that is not beside it, and takes it out again
            bool ctrl = numbered->model()->rowCount() >= 4;
            if (ctrl)
            {
                const int columns = numbered->model()->columnCount();
                press(3, Qt::ControlModifier);
                const int two = numbered->selectionModel()->selectedIndexes().size();
                press(1, Qt::ControlModifier);
                const QModelIndexList left = numbered->selectionModel()->selectedIndexes();
                bool onlyThird = left.size() == columns;
                for (const QModelIndex &index : left)
                    onlyThird = onlyThird && index.row() == 3;
                step("Result grid: Ctrl and a click on a row's number adds that row, and takes it out again", two == 2 * columns && onlyThird,
                     QString("%1 cells after adding, %2 after taking one out (%3 columns)").arg(two).arg(left.size()).arg(columns));
            }
            // Shift extends from the number last pressed to the one pressed now, and nothing else stays
            if (numbered->model()->rowCount() >= 6)
            {
                const int columns = numbered->model()->columnCount();
                press(1, Qt::NoModifier);
                press(4, Qt::ShiftModifier);
                QSet<int> rows;
                for (const QModelIndex &index : numbered->selectionModel()->selectedIndexes())
                    rows << index.row();
                const int cells = numbered->selectionModel()->selectedIndexes().size();
                step("Result grid: Shift and a click on a row's number selects the rows from the last one clicked",
                     rows == QSet<int>({1, 2, 3, 4}) && cells == 4 * columns,
                     QString("%1 rows, %2 cells").arg(rows.size()).arg(cells));
            }
            // Save, with the keyboard in the grid of a tool that has an editor, saves the editor (as Toad does)
            {
                QWidget *editor = nullptr;
                toResultTableView *inTool = nullptr;
                toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
                for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                {
                    if (editor)
                        break;
                    const QList<toResultTableView*> grids = tool->findChildren<toResultTableView*>();
                    if (grids.isEmpty() || QString(tool->metaObject()->className()) != "toWorksheet")
                        continue;
                    toWorkSpaceSingle::Instance().setCurrentTool(tool);     // its editor is on screen then
                    wait(200);
                    for (QWidget *child : tool->findChildren<QWidget*>())
                        if (!editor && child->inherits("QsciScintilla") && child->isVisible())
                        {
                            editor = child;
                            inTool = grids.first();
                        }
                }
                toEditWidget *target = inTool ? toFileMenu::saveTarget(inTool) : nullptr;
                step("Save with the keyboard in a result grid saves the editor of its tool, not the grid",
                     editor && target && dynamic_cast<QWidget*>(target) == editor && toFileMenu::saveTarget(editor) == target
                     && toFileMenu::saveTarget(numbered) != nullptr,
                     !editor ? QString("no tool with a grid and an editor on screen is open")
                             : QString("target is %1").arg(target ? dynamic_cast<QWidget*>(target)->metaObject()->className() : "nothing"));
                if (front)
                    toWorkSpaceSingle::Instance().setCurrentTool(front);
            }
            // An export's "Include Row Numbers" is its own choice, not the clipboard's
            {
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ClipboardRHeadersBool, false);
                {
                    toResultListFormat exporting(numbered, toResultListFormat::TypeExport);
                    exporting.includeRowHeaderCheck->setChecked(true);
                    exporting.accept();
                }
                const bool clipboard = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ClipboardRHeadersBool).toBool();
                toResultListFormat again(numbered, toResultListFormat::TypeExport);
                const bool kept = again.includeRowHeaderCheck->isChecked();
                toResultListFormat copying(numbered, toResultListFormat::TypeCopy);
                step("Export: Include Row Numbers is remembered for exports and leaves copies alone",
                     !clipboard && kept && !copying.includeRowHeaderCheck->isChecked(),
                     QString("clipboard setting %1, next export %2").arg(clipboard).arg(kept));
                again.includeRowHeaderCheck->setChecked(false);
                again.accept();
                // A CSV file starts with a byte order mark unless the box is unticked;
                // a copy to the clipboard never does
                {
                    QTemporaryDir folder;
                    const auto bytesOf = [&](bool mark)
                    {
                        toResultListFormat csv(numbered, toResultListFormat::TypeExport);
                        csv.formatCombo->setCurrentIndex(2);
                        csv.csvByteOrderMarkCheck->setChecked(mark);
                        const QString name = folder.filePath(mark ? "marked.csv" : "plain.csv");
                        Utils::toWriteFile(name, numbered->exportAsText(csv.exportSettings()));
                        QFile file(name);
                        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
                    };
                    toResultListFormat fresh(numbered, toResultListFormat::TypeExport);
                    const bool byDefault = fresh.csvByteOrderMarkCheck->isChecked();
                    // the box follows the format however it is set: a change not
                    // made by a click (the assistant's tools) left it greyed
                    fresh.formatCombo->setCurrentIndex(0);
                    const bool greyedText = !fresh.csvByteOrderMarkCheck->isEnabled();
                    fresh.formatCombo->setCurrentIndex(2);
                    const bool activeCsv = fresh.csvByteOrderMarkCheck->isEnabled();
                    step("Export: the CSV box follows the format chosen, also when it is set without a click",
                         greyedText && activeCsv, QString("greyed for text: %1; active for CSV: %2").arg(greyedText).arg(activeCsv));
                    const QByteArray marked = bytesOf(true), plain = bytesOf(false);
                    toResultListFormat copy(numbered, toResultListFormat::TypeCopy);
                    copy.formatCombo->setCurrentIndex(2);
                    const bool clip = copy.exportSettings().byteOrderMark;
                    step("Export: a CSV file starts with a UTF-8 byte order mark by default, and without it when unticked",
                         byDefault && marked.startsWith("\xef\xbb\xbf") && !marked.mid(3).startsWith("\xef\xbb\xbf")
                         && !plain.isEmpty() && !plain.startsWith("\xef\xbb\xbf") && marked.mid(3) == plain && !clip,
                         QString("default %1; marked file starts %2; plain starts %3; copy %4").arg(byDefault)
                         .arg(QString::fromLatin1(marked.left(4).toHex()), QString::fromLatin1(plain.left(4).toHex())).arg(clip));
                }
            }
            // Copy As and Export are one dialog with a destination; each
            // destination has its own formats and remembers its own choices
            {
                QSettings own;
                const QVariant fileFormat = own.value("Export/Format");
                const int clipFormat = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DefaultListFormatInt).toInt();
                int clipCount = 0, fileCount = 0;
                bool presets = false, rows = false;
                {
                    toResultListFormat dialog(numbered, toResultListFormat::TypeCopy);
                    presets = dialog.clipboardRadio->isChecked() && dialog.selectedRowsRadio->isChecked();
                    clipCount = dialog.formatCombo->count();
                    dialog.fileRadio->setChecked(true);
                    fileCount = dialog.formatCombo->count();
                    rows = dialog.allRowsRadio->isChecked() && dialog.destination() == toResultListFormat::TypeExport;
                    dialog.formatCombo->setCurrentIndex(3);     // HTML, for files
                    dialog.accept();
                }
                {
                    toResultListFormat dialog(numbered, toResultListFormat::TypeCopy);
                    dialog.formatCombo->setCurrentIndex(1);     // tab delimited, for the clipboard
                    dialog.accept();
                }
                toResultListFormat asFile(numbered, toResultListFormat::TypeExport);
                toResultListFormat asCopy(numbered, toResultListFormat::TypeCopy);
                const bool own2 = asFile.fileRadio->isChecked() && asFile.formatCombo->currentIndex() == 3 && asCopy.formatCombo->currentIndex() == 1;
                step("Copy As and Export are one dialog: a destination, its formats, its own remembered format",
                     presets && rows && clipCount == 5 && fileCount > clipCount && own2,
                     QString("formats for the clipboard %1, for a file %2; file format %3, clipboard format %4")
                     .arg(clipCount).arg(fileCount).arg(asFile.formatCombo->currentIndex()).arg(asCopy.formatCombo->currentIndex()));

                // Export, changed to the clipboard in the dialog, copies and asks for no file
                qApp->clipboard()->setText(QStringLiteral("nothing yet"));
                QTimer::singleShot(300, numbered, [numbered]()
                {
                    for (toResultListFormat *open : numbered->findChildren<toResultListFormat*>())
                        if (open->isVisible())
                        {
                            open->clipboardRadio->setChecked(true);
                            open->formatCombo->setCurrentIndex(2);  // CSV
                            open->includeColumnHeaderCheck->setChecked(true);
                            open->displayedRowsRadio->setChecked(true);
                            open->allColumnsRadio->setChecked(true);
                            open->accept();
                        }
                });
                m_answersFormat = true;
                const bool went = numbered->editSave(false);
                m_answersFormat = false;
                const QString copied = qApp->clipboard()->text();
                step("Export with the destination changed to the clipboard copies, with no file asked for",
                     went && copied != "nothing yet" && copied.contains('\n') && !toQuestion::open(),
                     QString("%1 characters on the clipboard").arg(copied.size()));
                numbered->clearSelection();

                if (fileFormat.isValid())
                    own.setValue("Export/Format", fileFormat);
                else
                    own.remove("Export/Format");
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DefaultListFormatInt, clipFormat);
            }
            // Ctrl and Shift add a range to what is selected
            if (numbered->model()->rowCount() >= 9)
            {
                press(1, Qt::NoModifier);
                press(4, Qt::ControlModifier);
                press(7, Qt::ControlModifier | Qt::ShiftModifier);
                QSet<int> rows;
                for (const QModelIndex &index : numbered->selectionModel()->selectedIndexes())
                    rows << index.row();
                step("Result grid: Ctrl, Shift and a click on a row's number adds the rows from the last one clicked",
                     rows == QSet<int>({1, 4, 5, 6, 7}), QString("%1 rows").arg(rows.size()));
            }
            numbered->clearSelection();
        }
    }

    // The Directory pane lists TOra's own .pls files among the SQL files
    {
        toDocklet *directory = toDocklet::docklet(QStringLiteral("Directory"));
        QFileSystemModel *files = directory ? directory->findChild<QFileSystemModel*>() : nullptr;
        QToolButton *all = nullptr;
        if (directory)
            for (QToolButton *button : directory->findChildren<QToolButton*>())
                if (button->isCheckable())
                    all = button;
        const bool was = all && all->isChecked();
        if (was)
            all->click();
        step("Directory pane: .pls files are listed with the SQL files",
             files && all && files->nameFilters().contains("*.pls") && files->nameFilters().contains("*.sql"),
             files ? files->nameFilters().join(' ') : QString("no Directory pane"));
        if (was)
            all->click();
    }

    // PL/SQL Profiler: the times of its lists, kept in nanoseconds, are shown as times
    step("PL/SQL Profiler: the times of units and lines are shown as times, not as nanoseconds",
         toProfiler::timeText("5210170") == "5 ms" && toProfiler::timeText("") == "0" && toProfiler::timeText("62500000000") == "1:02.50",
         QString("5210170 -> %1, 62500000000 -> %2").arg(toProfiler::timeText("5210170"), toProfiler::timeText("62500000000")));

    // Statistics Manager on Oracle
    if (alive && m_oracle && !editTable.isEmpty())
    {
        toToolWidget *analyze = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toAnalyze")
                analyze = w;
        if (!analyze)
            step("Statistics Manager: a table named in mixed case is named in quotes", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(analyze);
    // Oracle: a table named in mixed case is named in quotes in the
    // statement (without them it is another table, the one in upper case)
    {
        m_doing = "Statistics Manager: a name in mixed case";
        otherSession("drop table \"Tora_Stat_Mixed\"");
        otherSession("create table \"Tora_Stat_Mixed\" (x number)");
        QMetaObject::invokeMethod(analyze, "slotRefresh");
        wait(3000);
        waitUntil([&]
        {
            for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
                if (QAbstractItemModel *model = view->model())
                    for (int r = 0; r < model->rowCount(); ++r)
                        for (int c = 0; c < model->columnCount(); ++c)
                            if (model->index(r, c).data().toString() == "Tora_Stat_Mixed")
                                return true;
            return false;
        }, 30);
        bool chosen = false;
        for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
        {
            QAbstractItemModel *model = view->model();
            if (!model || !view->selectionModel())
                continue;
            for (int r = 0; r < model->rowCount() && !chosen; ++r)
                for (int c = 0; c < model->columnCount(); ++c)
                    if (model->index(r, c).data().toString() == "Tora_Stat_Mixed")
                    {
                        view->selectionModel()->select(model->index(r, c), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                        chosen = true;
                        break;
                    }
        }
        const QStringList statements = chosen ? static_cast<toAnalyze*>(analyze)->getSQL() : QStringList();
        otherSession("drop table \"Tora_Stat_Mixed\"");
        step("Statistics Manager: a table named in mixed case is named in quotes",
             chosen && statements.size() == 1 && statements.first().contains(".\"Tora_Stat_Mixed\" "),
             !chosen ? QString("the table is not in the list") : statements.join(" | "));
    }
        }
    }

    // Statistics Manager on MySQL: each table with its schema, which the
    // ANALYZE TABLE statements are made from (it read SHOW TABLE STATUS,
    // whose third column is the engine)
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *analyze = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toAnalyze")
                analyze = w;
        if (!analyze)
            step("Statistics Manager: tables with their schema", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(analyze);
            // PostgreSQL: a table of the step's own, which nothing else analyzes
            const QString anTable = QString("tora_smoke_an_%1_%2").arg(QCoreApplication::applicationPid()).arg(QRandomGenerator::global()->generate());
            // only a table this step has made is filled, and dropped at the end
            QString anMade;
            bool anCreated = false;
            if (m_pg)
            {
                QString said = qEnvironmentVariable("TORA_TEST_ANALYZE_TABLE_FAILS") == "create" ? QString("error: made to fail")
                               : otherSession("create table public." + anTable + " (g integer primary key) with (autovacuum_enabled = false)");
                anCreated = !said.startsWith("error");
                if (anCreated)
                    said = otherSession("insert into public." + anTable + " select g from generate_series(1, 200) g");
                if (said.startsWith("error"))
                    anMade = said;
            }
            QMetaObject::invokeMethod(analyze, "slotRefresh");
            const bool listed = waitForRows(analyze, 20, nullptr) && qEnvironmentVariable("TORA_TEST_ANALYZE_TABLE_FAILS") != "list";
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(analyze, 500);
            const qsizetype schema = grid.columns.indexOf("Schema"), table = grid.columns.indexOf("Table");
            QString found;
            for (const QStringList &row : grid.rows)
                if (schema >= 0 && table >= 0 && !row.value(schema).isEmpty() && !row.value(table).isEmpty())
                {
                    found = row.value(schema) + "." + row.value(table);
                    break;
                }
            step("Statistics Manager: tables with their schema", listed && !found.isEmpty(),
                 !listed ? QString("no tables listed") : found.isEmpty() ? QString("columns: ") + grid.columns.join(", ")
                 : QString("%1 tables, the first %2").arg(grid.rows.size()).arg(found));

            // PostgreSQL: ANALYZE and REINDEX of a table, run by the tool on a
            // session of the pool: what they did is there afterwards. Read
            // where a rollback would take it away: the statistics' rows, and
            // the file of the index (the counters of pg_stat_all_tables move
            // whether the transaction is kept or not).
            if (m_pg && listed)
            {
                m_doing = "Statistics Manager: analyze a table";
                const QString stats = "select count(*) from pg_stats where schemaname = 'public' and tablename = '" + anTable + "'";
                const QString file = "select relfilenode from pg_class where oid = 'public." + anTable + "_pkey'::regclass";
                // a number another session reads; -1 for anything else, an error's text among it
                const auto number = [this](const QString &sql)
                {
                    bool ok = false;
                    const qlonglong value = otherSession(sql).toLongLong(&ok);
                    return ok ? value : -1;
                };
                const auto operate = [&](const QString &name, const QString &onTable)
                {
                    bool chosen = false, operation = false;
                    for (QComboBox *combo : analyze->findChildren<QComboBox*>())
                        if (combo->findText("Analyze") >= 0 && combo->findText("Vacuum") >= 0)
                            for (int i = 0; i < combo->count(); ++i)
                                if (combo->itemText(i).startsWith(name))
                                {
                                    combo->setCurrentIndex(i);
                                    operation = true;
                                    break;
                                }
                    for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
                    {
                        QAbstractItemModel *model = view->model();
                        if (!model || !view->selectionModel())
                            continue;
                        for (int r = 0; r < model->rowCount() && !chosen; ++r)
                            for (int c = 0; c < model->columnCount(); ++c)
                                if (model->headerData(c, Qt::Horizontal).toString() == "Table" && model->index(r, c).data().toString() == onTable)
                                {
                                    view->selectionModel()->select(model->index(r, c), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                    chosen = true;
                                    break;
                                }
                    }
                    if (chosen && operation)
                        QMetaObject::invokeMethod(analyze, "slotExecute");
                    return chosen && operation;
                };
                const QString analyzeStep = "Statistics Manager: the statistics of ANALYZE are there after the tool has run it";
                const QString reindexStep = "Statistics Manager: the index REINDEX has built is the table's index after the tool has run it";
                const qlonglong statsBefore = number(stats), fileFirst = number(file);
                if (!anMade.isEmpty() || statsBefore != 0 || fileFirst <= 0)
                {
                    const QString why = !anMade.isEmpty() ? "the table of the step was not made: " + anMade.simplified()
                                        : QString("the table of the step is not as it was made: %1 rows of statistics, index file %2").arg(statsBefore).arg(fileFirst);
                    step(analyzeStep, false, "not tried: " + why);
                    step(reindexStep, false, "not tried: " + why);
                }
                else
                {
                    const bool analyzeRun = operate("Analyze", anTable);
                    qlonglong statsAfter = 0;
                    for (int waited = 0; analyzeRun && waited < 10000 && statsAfter <= 0; waited += 250)
                    {
                        wait(250);
                        statsAfter = number(stats);
                    }
                    // the tool's session is back in the pool, with what a pool does to it
                    waitQuiet();
                    const qlonglong statsKept = number(stats);
                    step(analyzeStep, analyzeRun && statsAfter > 0 && statsKept == statsAfter,
                         !analyzeRun ? QString("no Analyze in the operations, or the table %1 is not in the list").arg(anTable)
                         : QString("rows of pg_stats for %1: 0 before, %2 after, %3 with the tool's session given back").arg(anTable).arg(statsAfter).arg(statsKept));
                    const qlonglong fileBefore = number(file);
                    const bool reindexRun = fileBefore > 0 && operate("Reindex", anTable);
                    qlonglong fileAfter = fileBefore;
                    for (int waited = 0; reindexRun && waited < 10000 && (fileAfter == fileBefore || fileAfter <= 0); waited += 250)
                    {
                        wait(250);
                        fileAfter = number(file);
                    }
                    waitQuiet();
                    const qlonglong fileKept = number(file);
                    step(reindexStep, reindexRun && fileAfter > 0 && fileAfter != fileBefore && fileKept == fileAfter,
                         fileBefore <= 0 ? QString("the index's file could not be read")
                         : !reindexRun ? QString("no Reindex in the operations, or the table %1 is not in the list").arg(anTable)
                         : QString("file of %1_pkey: %2 before, %3 after, %4 with the tool's session given back").arg(anTable).arg(fileBefore).arg(fileAfter).arg(fileKept));
                }
                waitQuiet();
                // a name in capitals is quoted as the server needs it
                if (!editTable.isEmpty())
                {
                    const QString name = "Statistics Manager: Analyze runs ANALYZE on a table named in capitals";
                    const QString count = "select coalesce(max(analyze_count), 0) from pg_stat_all_tables where relname = '" + editTable + "'";
                    // whether the login may: asked of the server, not of the tool's list
                    const QString may = otherSession("select bool_or(pg_has_role(c.relowner, 'USAGE') or (select rolsuper from pg_roles where rolname = current_user))"
                                                     " from pg_class c where c.relkind = 'r' and c.relname = '" + editTable + "'");
                    const bool eligible = may == "true" || may == "t" || may == "1";
                    const qlonglong before = number(count);
                    const bool run = operate("Analyze", editTable);
                    qlonglong after = before;
                    for (int waited = 0; run && waited < 10000 && after <= before; waited += 500)
                    {
                        wait(500);
                        after = number(count);
                    }
                    waitQuiet();
                    if (may.startsWith("error") || before < 0)
                        step(name, false, "not tried: " + (before < 0 ? QString("the count could not be read") : may.simplified()));
                    else if (eligible)
                        step(name, run && after > before,
                             !run ? QString("the table %1 is the login's to maintain, and is not in the tool's list").arg(editTable)
                             : QString("analyze_count of %1: %2 before, %3 after").arg(editTable).arg(before).arg(after));
                    else
                        // a login that does not own the table has it left out by the tool: not in the list to choose
                        step(name, !run, run ? QString("the table %1 is not the login's to maintain, and the tool offered it").arg(editTable)
                             : QString("the table %1 is not the login's to maintain: left out").arg(editTable));
                }
            }
            if (anCreated)
            {
                waitQuiet();
                const QString dropped = otherSession("drop table public." + anTable);
                const QString left = otherSession("select count(*) from pg_class c join pg_namespace n on n.oid = c.relnamespace "
                                                  "where n.nspname = 'public' and c.relname = '" + anTable + "'");
                if (left != "0")
                    step("Statistics Manager: the table of the step is dropped", false, QString("%1 left; the drop said: %2").arg(left, dropped.simplified()));
            }
        }
    }

    // Security Manager on Oracle: the statement for a privilege ticked on
    // another schema's object names the object with its owner, in quotes
    // (it named the object alone, and so one of the login's schema). The
    // statement is read, never run
    if (alive && m_oracle)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toSecurity")
                security = w;
        toSecurityTreeModel *model = security ? security->findChild<toSecurityTreeModel*>() : nullptr;
        const QString name = "Security Manager: a grant on another schema's object names it as \"OWNER\".\"OBJECT\"";
        if (!model)
            step(name, false, security ? "no tree of object privileges in the tool" : "the tool did not open");
        else
        {
            m_doing = "Security Manager, object privileges";
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            QString problem;
            try
            {
                model->setupModelData("TORA_SMOKE_NO_SUCH_USER");
            }
            catch (const QString &text)
            {
                problem = text;
            }
            // owner, kind, object, privilege: the first of each
            QModelIndex owner, kind, object, right;
            for (int row = 0; row < model->rowCount() && !right.isValid(); ++row)
            {
                owner = model->index(row, 0);
                if (owner.data().toString() == m_connection->user().toUpper())
                    continue;
                kind = model->index(0, 0, owner);
                object = model->index(0, 0, kind);
                right = model->index(0, 0, object);
            }
            if (!problem.isEmpty())
                step(name, true, "not tested: the login may not read the privileges (" + problem.simplified().left(80) + ")");
            else if (!right.isValid())
                step(name, true, "not tested: no object of another schema is in the cache of names");
            else
            {
                model->setData(right, Qt::Checked, Qt::CheckStateRole);
                const QList<QString> statements = model->sql("Tora%2Smoke");
                const QString expected = "GRANT " + right.data().toString() + " ON \"" + owner.data().toString() + "\".\"" + object.data().toString() + "\" TO \"Tora%2Smoke\"";
                step(name, statements.size() == 1 && statements.first() == expected,
                     statements.isEmpty() ? QString("no statement") : statements.first() == expected ? expected : "it says: " + statements.first() + "; expected: " + expected);
                // nothing left ticked
                model->setupModelData("TORA_SMOKE_NO_SUCH_USER");
            }
        }
        // the list of users and roles: its two headings and the first entry
        // of each chosen. A heading has no schema: its empty name was read
        // past its end when quoted (an abort in a build with assertions)
        if (security)
        {
            m_doing = "Security Manager, users and roles";
            QTreeWidget *list = nullptr;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem() && tree->headerItem()->text(0) == "Users/Roles")
                    list = tree;
            int chosen = 0;
            for (int i = 0; list && i < list->topLevelItemCount(); ++i)
            {
                QTreeWidgetItem *heading = list->topLevelItem(i);
                list->clearSelection();
                list->setCurrentItem(heading);
                heading->setSelected(true);
                wait(500);
                ++chosen;
                if (heading->childCount())
                {
                    list->clearSelection();
                    list->setCurrentItem(heading->child(0));
                    heading->child(0)->setSelected(true);
                    wait(1000);
                    ++chosen;
                }
            }
            const QString none = m_connection->getTraits().quote(QString());
            step("Security Manager: the headings Users and Roles and an entry of each chosen; an empty name quoted is empty",
                 list && chosen >= 2 && none.isEmpty() && security->isVisible(),
                 !list ? QString("no list of users and roles") : QString("%1 entries chosen; an empty name gave \"%2\"").arg(chosen).arg(none));
        }
    }

    // Security Manager on PostgreSQL: the roles, the definition of the one
    // chosen (the login's own) and what it owns or may do in this database
    if (alive && m_pg)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toPgSecurity")
                security = w;
        if (!security)
            step("Security Manager: the roles, a definition and its privileges", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            int roles = 0;
            QString chosen, definition;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem()->text(0) == "Role")
                {
                    roles = tree->topLevelItemCount();
                    if (tree->currentItem())
                        chosen = tree->currentItem()->text(0);
                }
            for (QPlainTextEdit *text : security->findChildren<QPlainTextEdit*>())
                definition = text->toPlainText();
            int privileges = 0;
            for (int waited = 0; waited < 5000 && privileges == 0; waited += 250)
            {
                wait(250);
                for (QAbstractItemView *view : security->findChildren<QAbstractItemView*>())
                    for (int c = 0; view->model() && c < view->model()->columnCount(); ++c)
                        if (view->model()->headerData(c, Qt::Horizontal).toString() == "Object")
                            privileges = view->model()->rowCount();
            }
            step("Security Manager: the roles, a definition and its privileges",
                 roles > 0 && chosen == m_connection->user() && definition.startsWith("CREATE ROLE ") && privileges > 0,
                 QString("%1 roles, %2 chosen; %3; %4 privileges").arg(roles).arg(chosen, definition.section('\n', 0, 0)).arg(privileges));
            // What the tool changes is there afterwards: it runs on a session
            // of the pool, which rolls back when it is given back. A role of
            // the step's own is locked, an Unlock is declined, and it is dropped.
            {
                m_doing = "Security Manager: lock and drop a role";
                const QString role = QString("tora_smoke_role_%1_%2").arg(QCoreApplication::applicationPid())
                                     .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
                const QString roleStep = "Security Manager: a role locked and dropped by the tool stays so, seen from another session; a declined Unlock changes nothing";
                const QString there = "select count(*) from pg_roles where rolname = '" + role + "'";
                const QString locked = there + " and not rolcanlogin";
                // skipped for a login that may not create roles, and for that alone
                const QString may = otherSession("select rolcreaterole or rolsuper from pg_roles where rolname = current_user");
                const QString taken = otherSession(there);
                const QString made = may == "true" && taken == "0" ? otherSession("create role " + role + " login") : QString();
                if (may == "false")
                    step(roleStep, true, "skipped: the login may not create roles");
                else if (may != "true" || taken != "0" || made.startsWith("error") || otherSession(there) != "1")
                    step(roleStep, false, QString("not tried: may create roles: %1; roles of the name before: %2; the creation said: %3")
                         .arg(may.simplified().left(80), taken.simplified().left(80), made.simplified().left(120)));
                else
                {
                    QMetaObject::invokeMethod(security, "refresh");
                    const auto choose = [&]()
                    {
                        for (int waited = 0; waited < 5000; waited += 250)
                        {
                            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                                if (tree->headerItem()->text(0) == "Role")
                                    for (int i = 0; i < tree->topLevelItemCount(); ++i)
                                        if (tree->topLevelItem(i)->text(0) == role)
                                        {
                                            tree->setCurrentItem(tree->topLevelItem(i));
                                            return true;
                                        }
                            wait(250);
                        }
                        return false;
                    };
                    QStringList asked, unexpected;
                    QString answer = "Yes";
                    QTimer presser;
                    int strange = 0;
                    QObject::connect(&presser, &QTimer::timeout, [&]
                    {
                        // (a question of TOra's is a window with a loop of its own, not a modal one)
                        QWidget *open = toQuestion::open();
                        if (!open)
                        {
                            strange = 0;
                            return;
                        }
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(open))
                            for (QAbstractButton *button : box->buttons())
                                if (button->text().remove('&') == answer)
                                {
                                    asked << box->text().simplified().left(60);
                                    strange = 0;
                                    button->click();
                                    return;
                                }
                        // a window the step does not know: named and closed after two seconds, the step fails
                        if (++strange < 20)
                            return;
                        strange = 0;
                        const QMessageBox *box = qobject_cast<QMessageBox*>(open);
                        unexpected << (box ? box->text() : open->windowTitle()).simplified().left(120);
                        if (QDialog *dialog = qobject_cast<QDialog*>(open))
                            dialog->reject();
                        else
                            open->close();
                    });
                    const auto press = [&](const QString &start)
                    {
                        if (!choose())
                            return false;
                        for (QAction *action : security->findChildren<QAction*>())
                            if (action->text().startsWith(start) && action->isEnabled())
                            {
                                action->trigger();
                                wait(200);
                                return true;
                            }
                        return false;
                    };
                    m_answersOwn = true;
                    presser.start(100);
                    const bool lockPressed = press("Lock:");
                    const QString afterLock = otherSession(locked);
                    answer = "No";
                    const bool unlockPressed = press("Unlock:");
                    const QString afterNo = otherSession(locked);
                    answer = "Yes";
                    const bool dropPressed = press("Drop the role");
                    const QString afterDrop = otherSession(there);
                    presser.stop();
                    m_answersOwn = false;
                    otherSession("drop role if exists " + role);
                    const QString left = otherSession(there);
                    step(roleStep,
                         lockPressed && afterLock == "1" && unlockPressed && afterNo == "1" && dropPressed && afterDrop == "0" && asked.size() == 3
                         && unexpected.isEmpty() && left == "0",
                         QString("Lock pressed %1: locked %2; Unlock declined (pressed %3): locked %4; Drop pressed %5: roles of the name %6; questions: %7%8; left at the end: %9")
                         .arg(lockPressed).arg(afterLock).arg(unlockPressed).arg(afterNo).arg(dropPressed).arg(afterDrop).arg(asked.join(" / "),
                                 unexpected.isEmpty() ? QString() : "; not expected: " + unexpected.join(" / "), left));
                }
            }
        }
    }

    // Security Manager on MySQL: the accounts, and the grants of the one chosen
    if (alive && m_mysql)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toMySqlSecurity")
                security = w;
        if (!security)
            step("Security Manager: the accounts and their grants", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            int accounts = 0;
            QString chosen, grants;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem()->text(0) == "User")
                {
                    accounts = tree->topLevelItemCount();
                    if (tree->currentItem())
                        chosen = tree->currentItem()->text(0) + "@" + tree->currentItem()->text(1);
                }
            for (QPlainTextEdit *text : security->findChildren<QPlainTextEdit*>())
                grants = text->toPlainText();
            step("Security Manager: the accounts and their grants", accounts > 0 && grants.startsWith("GRANT "),
                 QString("%1 accounts, %2 chosen; grants: %3").arg(accounts).arg(chosen, grants.section('\n', 0, 0)));
        }
    }

    // Server Tuning on MySQL: the overview, every status counter, the
    // variables, InnoDB's report (or why there is none) and the reports;
    // on PostgreSQL: overview, statistics, settings and reports
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *server = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == (m_pg ? "toPgServer" : "toMySqlServer"))
                server = w;
        const QString tuningStep = m_pg ? QString("Server Tuning: overview, statistics, settings and reports")
                                        : QString("Server Tuning: overview, status, variables, InnoDB and reports");
        if (!server)
            step(tuningStep, false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(server);
            QStringList problems, seen;
            QString version;
            for (QTreeWidget *tree : server->findChildren<QTreeWidget*>())
                for (int i = 0; i < tree->topLevelItemCount(); ++i)
                    if (tree->topLevelItem(i)->text(0).trimmed() == "Version")
                        version = tree->topLevelItem(i)->text(1).trimmed();
            if (version.isEmpty())
                problems << "the overview has no version";
            QTabWidget *tabs = nullptr;
            for (QTabWidget *t : server->findChildren<QTabWidget*>())
                if (t->count() > 0 && t->tabText(0).remove('&') == "Overview")
                    tabs = t;
            for (int i = 0; tabs && i < tabs->count(); ++i)
            {
                const QString name = tabs->tabText(i).remove('&');
                tabs->setCurrentIndex(i);
                int count = 0;
                for (int waited = 0; waited < 5000 && count == 0; waited += 250)
                {
                    wait(250);
                    if (toQuestion::open())
                    {
                        problems << name + ": a dialog came up";
                        toQuestion::open()->close();
                        break;
                    }
                    QWidget *page = tabs->widget(i);
                    if (QPlainTextEdit *text = qobject_cast<QPlainTextEdit*>(page))
                        count = text->toPlainText().size();
                    else if (QLabel *label = qobject_cast<QLabel*>(page))
                        count = label->text().size();
                    else
                        for (QAbstractItemView *view : page->findChildren<QAbstractItemView*>())
                            if (view->model())
                                count = qMax(count, view->model()->rowCount());
                    if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(page))
                        count = view->model() ? view->model()->rowCount() : 0;
                }
                seen << QString("%1 %2").arg(name).arg(count);
                if (count == 0)
                    problems << name + ": empty";
            }
            step(tuningStep, tabs && problems.isEmpty(),
                 !tabs ? QString("no tabs") : !problems.isEmpty() ? problems.join("; ")
                 : QString("%1; %2").arg(version, seen.join(", ")));
        }
    }

    // The pictures of the help manual, while the tools are open
    const QString helpFolder = QString::fromLocal8Bit(qgetenv("TORA_HELP_PICTURES"));
    if (alive && !helpFolder.isEmpty())
        helpPictures(sheet, browser, helpFolder);

    // The assistant's panel opens a quarter of the window wide and no wider
    // than 400 pixels (it took more than half), and once sized by the user
    // it comes back as it was left
    if (alive)
    {
        m_doing = "assistant panel width";
        toDocklet *panel = toDocklet::docklet(QStringLiteral("Assistant"));
        QAction *view = nullptr;
        for (QAction *top : m_window->menuBar()->actions())
            if (panel && top->menu())
                for (QAction *action : top->menu()->actions())
                    if (!action->menu() && QString(action->text()).remove(QChar('&')) == panel->name())
                        view = action;
        if (panel && view)
        {
            const auto open = [&]()
            {
                panel->hide();
                wait(300);
                view->trigger();
                wait(700);
                return panel->isVisible() ? panel->width() : -1;
            };
            // a window with room for it beside any tool (the SQL Editor
            // for Oracle needs some 1,000 pixels for its toolbars)
            const QSize before = m_window->size();
            m_window->resize(1800, before.height());
            wait(500);
            // (never narrower than what is in it needs: the Windows 11 style's buttons are wider)
            const int wanted = qMax(qMin(400, m_window->width() / 4), panel->minimumSizeHint().width());
            // as on a computer where it never showed
            QSettings().remove("Assistant/PanelPlaced");
            const int first = open();
            m_window->resizeDocks({ panel }, { first + 90 }, Qt::Horizontal);   // as the user drags its edge
            wait(500);
            const int sized = panel->width();
            const int again = open();
            panel->hide();
            const int in = m_window->width();
            m_window->resize(before);
            wait(300);
            step("Assistant panel: it opens a quarter of the window wide, 400 pixels at most, and a width the user gave it is kept",
                 first > 0 && qAbs(first - wanted) <= 20 && sized > first + 40 && qAbs(again - sized) <= 20,
                 QString("window %1 wide; opened %2 wide (wanted %3), sized to %4, opened again %5")
                 .arg(in).arg(first).arg(wanted).arg(sized).arg(again));
        }
        else
            step("Assistant panel: it opens a quarter of the window wide, 400 pixels at most, and a width the user gave it is kept",
                 false, panel ? "no entry for it in the View menu" : "no such panel");
    }

    // The window of what the assistant did: "Only what did something" leaves
    // the lookups out, and unticked brings them back
    if (alive)
    {
        m_doing = "assistant: the list of what it did";
        toAssistantLog &log = toAssistantLog::instance();
        log.end(log.begin("smoke test", "describe_table", QJsonObject { { "name", "TORA_SMOKE" } }), QJsonObject(), false);
        log.end(log.begin("smoke test", "write_editor", QJsonObject { { "text", "select 1" } }), QJsonObject(), false);
        toAssistantLogView view;
        view.show();
        wait(300);
        QTableView *table = view.findChild<QTableView*>();
        QCheckBox *only = view.findChild<QCheckBox*>();
        const auto count = [&](bool acts)
        {
            int rows = 0;
            for (int r = 0; table && r < table->model()->rowCount(); ++r)
                if (table->model()->index(r, 0).data(Qt::UserRole).toBool() == acts)
                    ++rows;
            return rows;
        };
        const int lookups = count(false), acts = count(true);
        if (only)
            only->setChecked(true);
        wait(300);
        const int lookupsOnly = count(false), actsOnly = count(true);
        if (only)
            only->setChecked(false);
        wait(300);
        step("Assistant: \"Only what did something\" leaves the lookups out of the list of what it did, and unticked shows them again",
             table && only && lookups >= 1 && acts >= 1 && lookupsOnly == 0 && actsOnly == acts && count(false) == lookups,
             !table || !only ? QString("no list or no box in the window")
             : QString("%1 lookups and %2 others; ticked %3 and %4; unticked %5 lookups").arg(lookups).arg(acts).arg(lookupsOnly).arg(actsOnly).arg(count(false)));
        view.close();
    }

    // A schema chosen in one tool is that tool's: a SQL Editor opened after
    // it runs in the user's own (it ran in the other, without a word)
    if (alive && browser)
    {
        m_doing = "schema drop-down of one tool, then a new SQL Editor";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        // Oracle: the user's own schema, and SYSTEM; MySQL: the database
        // connected to, and information_schema
        // PostgreSQL: public, and information_schema
        const QString ownSchema = m_mysql ? m_connection->database() : m_pg ? QString("public") : m_connection->user().toUpper();
        const QString otherSchema = m_oracle ? QString("SYSTEM") : QString("information_schema");
        QString other;
        // Room for the browser's toolbar: with the side panels the steps
        // before opened (the assistant's is wide on Windows and macOS) what
        // does not fit, the schema box at its end, is behind the arrow
        for (const QToolBar *bar : browser->findChildren<QToolBar*>())
            if (bar->isVisible() && bar->sizeHint().width() > bar->width())
            {
                m_window->resize(m_window->width() + bar->sizeHint().width() - bar->width() + 50, m_window->height());
                wait(500);
            }
        QStringList seenLists;  // for the report, if the schema is not found
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            if (control.kind == "drop-down")
                seenLists << control.id + ": " + control.options.mid(0, 8).join(", ");
        // and those that do not show, or hold nothing
        for (const QComboBox *box : browser->findChildren<QComboBox*>())
            if (!box->isVisible() || box->count() == 0)
                seenLists << QString("%1 %2: %3 entries, %4 wide at %5").arg(box->objectName(), box->isVisible() ? "shows" : "hidden")
                          .arg(box->count()).arg(box->width()).arg(box->x());
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            if (control.kind == "drop-down" && control.options.contains(ownSchema, Qt::CaseInsensitive))
                for (const QString &option : control.options)
                    if (other.isEmpty() && option.compare(ownSchema, Qt::CaseInsensitive) != 0 && option.compare(otherSchema, Qt::CaseInsensitive) == 0)
                    {
                        other = option;
                        const QString refusedBy = toAssistantGui::setControl(browser, control.id, option);
                        if (!refusedBy.isEmpty())
                            seenLists.prepend("choosing it: " + refusedBy.left(120));
                    }
        wait(1500);
        toWorksheet *fresh = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                fresh = qobject_cast<toWorksheet*>(tool->createWindow());
        // its schema list is read from the database first
        for (int waited = 0; fresh && fresh->schema().isEmpty() && waited < 10000; waited += 250)
            wait(250);
        // the main toolbar's schema box shows the schema of the tab in front,
        // and a choice there changes that tab alone
        QStringList box;
        QComboBox *mainBox = nullptr;
        mainBox = m_window->findChild<QComboBox*>("mainSchemaBox");
        if (mainBox && fresh)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
            wait(50);
            box << "browser " + mainBox->currentText();
            for (const QComboBox *own : browser->findChildren<QComboBox*>())
                if (own->inherits("toResultSchema"))
                    seenLists << QString("the browser's own list stands on %1 (%2 entries)").arg(own->currentText()).arg(own->count());
            toWorkSpaceSingle::Instance().setCurrentTool(fresh);
            for (int waited = 0; mainBox->currentText().isEmpty() && waited < 5000; waited += 250)
                wait(250);
            box << "editor " + mainBox->currentText();
        }
        const bool follows = mainBox && fresh && box.value(0) == "browser " + other
                             && box.value(1).compare("editor " + ownSchema, Qt::CaseInsensitive) == 0;
        step("The main toolbar's schema box shows the schema of the tab in front", follows,
             !mainBox ? QString("no schema box in the main toolbar") : box.join("; ") + (follows ? QString() : "; " + seenLists.mid(0, 1).join("; ") + "; " + seenLists.filter("own list").join("; ")));

        // what a new tool starts in: the connection's schema, which the choice
        // in the browser must not have moved; and the new editor's own
        const QString start = m_connection->defaultSchema().toUpper();
        const QString in = fresh ? fresh->schema().toUpper() : QString();
        const QString own = ownSchema.toUpper();
        step("A schema chosen in the Schema Browser stays there: a new SQL Editor starts in the user's own",
             !other.isEmpty() && fresh && (start.isEmpty() || start == own) && (in.isEmpty() || in == own),
             other.isEmpty() ? otherSchema + " was not in the browser's schema list (" + seenLists.join("; ") + ")"
             : QString("connection's schema %1, the new SQL Editor's %2").arg(start, in.isEmpty() ? QString("(its list not read yet)") : in));
        if (fresh)
            toWorkSpaceSingle::Instance().closeToolWidget(fresh);
        // the browser back on the user's own, for the steps after
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(50);
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            for (const QString &option : control.options)
                if (control.kind == "drop-down" && option.compare(ownSchema, Qt::CaseInsensitive) == 0)
                    toAssistantGui::setControl(browser, control.id, option);
        waitQuiet(15);
    }


    // The assistant chooses in the browser as a user does: the kind of
    // object, an object of the list, a tab of what it shows
    if (alive && browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        const auto find = [&](const std::function<bool(const toAssistantContext::Control &)> &which)
        {
            for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 20))
                if (which(control))
                    return control;
            return toAssistantContext::Control();
        };
        QString why = toAssistantGui::setControl(browser, "browserObjectType", "Tables");
        waitQuiet(15);
        waitUntil([&]
        {
            return !find([](const toAssistantContext::Control &c)
            {
                return c.kind == "list" && !c.options.isEmpty() && c.label.startsWith("Table Name", Qt::CaseInsensitive);
            }).id.isEmpty();
        }, 30);
        const toAssistantContext::Control list = find([](const toAssistantContext::Control &c)
        {
            return c.kind == "list" && !c.options.isEmpty() && c.label.startsWith("Table Name", Qt::CaseInsensitive);
        });
        if (why.isEmpty())
            why = list.id.isEmpty() ? QString("no list of tables shows") : toAssistantGui::setControl(browser, list.id, list.options.value(0));
        waitQuiet(15);
        if (why.isEmpty())
            waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("DDL"); }).id.isEmpty(); }, 30);
        const toAssistantContext::Control tabs = find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("DDL"); });
        if (why.isEmpty())
            why = tabs.id.isEmpty() ? QString("no tabs with DDL show") : toAssistantGui::setControl(browser, tabs.id, "DDL");
        wait(300);
        const QString chosen = find([&](const toAssistantContext::Control &c) { return c.id == list.id; }).current;
        const QString tab = find([&](const toAssistantContext::Control &c) { return c.id == tabs.id; }).current;
        step("Assistant: chooses Tables, a table and its DDL tab in the Schema Browser",
             why.isEmpty() && chosen == list.options.value(0) && tab == "DDL",
             why.isEmpty() ? QString("list %1, row %2, tab %3").arg(list.id, chosen, tab) : why);

        // MySQL writes the DDL itself (SHOW CREATE TABLE): the tab shows the
        // statement, not the table's name
        if (m_mysql)
        {
            QString ddl;
            int waited = 0;
            for (; ddl.isEmpty() && waited < 10000; waited += 250)
            {
                wait(250);
                if (QWidget *view = browser->findChild<QWidget *>("createView"))
                    if (toSqlText *text = view->findChild<toSqlText *>())
                        ddl = text->text().trimmed();
            }
            step("Schema Browser: the DDL tab shows the table's CREATE TABLE",
                 ddl.startsWith("CREATE TABLE", Qt::CaseInsensitive) && ddl.contains(chosen),
                 (ddl.isEmpty() ? QString("empty") : ddl.section('\n', 0, 0)) + QString(" after %1 ms").arg(waited));
        }

        // MySQL has no packages
        if (m_oracle)
        {
            // As the testing assistant went when TOra fell over: Packages, a
            // package, its Declaration, then another package. The list gives the
            // packages (the branch the tree shows), not the kinds of code.
            why = toAssistantGui::setControl(browser, "browserObjectType", "Packages");
            waitQuiet(15);
            // a user with one package or none never has two: that much is waited for at most
            waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "list" && c.options.size() >= 2; }).id.isEmpty(); }, 10);
            const toAssistantContext::Control code = find([](const toAssistantContext::Control &c) { return c.kind == "list" && c.options.size() >= 2; });
            const bool packages = !code.options.isEmpty() && !code.options.contains("Procedure");
            if (why.isEmpty())
                why = code.id.isEmpty() ? QString("no list of packages shows") : toAssistantGui::setControl(browser, code.id, code.options.value(0));
            waitQuiet(15);
            if (why.isEmpty())
                waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("Declaration"); }).id.isEmpty(); }, 30);
            const toAssistantContext::Control parts = find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("Declaration"); });
            if (why.isEmpty())
                why = parts.id.isEmpty() ? QString("no Declaration tab shows") : toAssistantGui::setControl(browser, parts.id, "Declaration");
            wait(500);
            if (why.isEmpty())
                why = toAssistantGui::setControl(browser, code.id, code.options.value(1));
            waitQuiet(15);
            if (why.isEmpty() && code.options.size() >= 2)
                waitUntil([&] { return find([&](const toAssistantContext::Control &c) { return c.id == code.id; }).current == code.options.value(1); }, 30);
            const QString second = find([&](const toAssistantContext::Control &c) { return c.id == code.id; }).current;
            if (code.id.isEmpty() || code.options.size() < 2)
                step("Assistant: a package, its Declaration, then another package", true, "not tested: the user owns fewer than two packages");
            else
            step("Assistant: a package, its Declaration, then another package",
                 why.isEmpty() && packages && second == code.options.value(1),
                 why.isEmpty() ? QString("rows %1; chosen %2").arg(code.options.mid(0, 3).join(", "), second) : why);
        }
    }

    // Closed as a user closes it: its grids go in the middle of the widgets
    // around them, which once took the program down (the Data tab heard from
    // its grid after its own buttons were gone)
    // And closed while its lists are read again: a read under way said
    // "done" to its grid as it went, and the grid went to the browser's
    // filter, gone a moment before (that took the program down too).
    if (alive && browser)
    {
        browser->refresh();
        const bool closed = toWorkSpaceSingle::Instance().closeToolWidget(browser);
        browser = nullptr;
        wait(500);
        step("Schema Browser: close it, its lists being read", closed, closed ? QString() : QString("it would not close"));
    }

    // The connection closed while the assistant holds a session of it, as
    // when TOra is closed with the assistant running: that session goes back
    // before the connection is gone, which once took the program down
    if (alive && m_connection)
    {
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        bool answered = false, told = false;
        QString said;
        const toAssistantStatement *any = toAssistantTools::statement("ddl_no_schema");
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &rows)
        {
            answered = true;
            said = rows.ok ? rows.rows.value(0).value(0) : rows.error;
        });
        for (int waited = 0; !answered && waited < 15000; waited += 100)
            wait(100);
        // and one that waits when the connection goes: it is told so
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &) { told = true; });
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &) { told = true; });
        // what the test typed into its editors is not to be kept
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            for (QsciScintilla *editor : tool->findChildren<QsciScintilla*>())
                editor->setModified(false);
        const bool closed = m_connection->closeWidgets();
        if (closed)
        {
            toConnectionRegistrySing::Instance().removeConnection(m_connection);
            m_connection = nullptr;
        }
        wait(200);
        delete session.data();
        step("Assistant: the connection closes while the assistant holds a session of it", answered && closed && told,
             QString("the assistant's query said %1%2").arg(said, closed ? QString() : QString("; the connection's tools would not close")));
        // With the connection gone its sessions are gone: the idle ones of
        // its pool stayed open on the server until TOra was closed
        if (closed)
        {
            waitUntil([] { return toConnectionSub::open() == 0; }, 20);
            QString where;
            for (const QPointer<toConnection> &left : toConnectionRegistrySing::Instance().closedInUse())
                if (left)
                    where += "; a closed connection: " + left->sessionsWhere();
            for (toConnection *still : toConnectionRegistrySing::Instance().connections())
                where += "; still registered: " + still->description(false) + ": " + still->sessionsWhere();
            step("Disconnect: no session of the connection stays open", toConnectionSub::open() == 0,
                 QString("%1 sessions still open%2").arg(toConnectionSub::open()).arg(where));
        }
    }

    printf("%d of %d steps failed\n", m_failed, m_steps);
    fflush(stdout);
    // without the questions of a program that is closed with work open
    leave(m_failed ? 1 : 0);
}

// A quota is what the user made it: a look at a tablespace changes nothing,
// and the unit counts as the number does. The statements are read, never run.
void toSmokeTest::securityQuotaTest()
{
    m_doing = "Security Manager, quotas";
    const QString name = "Security Manager, Quota: a tablespace chosen again keeps its size, a change of the unit changes it, and the statements say what the list says";
    toToolWidget *security = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!security && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Security Manager")
            security = tool->createWindow();
    waitQuiet(15);
    toSecurityQuota *page = security ? security->findChild<toSecurityQuota*>() : nullptr;
    const QString user = "TORA_SMOKE_NO_SUCH_USER";
    if (page)
        page->changeUser(user);
    QDoubleSpinBox *number = page ? page->Size->findChild<QDoubleSpinBox*>() : nullptr;
    QRadioButton *inKb = nullptr;
    for (QRadioButton *each : page ? page->Size->findChildren<QRadioButton*>() : QList<QRadioButton*>())
        if (each->text() == "KB")
            inKb = each;
    QTreeWidgetItem *one = page ? page->Tablespaces->topLevelItem(0) : nullptr, *two = page ? page->Tablespaces->topLevelItem(1) : nullptr;
    if (!one || !two || !number || !inKb)
    {
        step(name, !page || page->Tablespaces->topLevelItemCount() < 2 ? false : true, QString("the page %1, %2 tablespaces").arg(page != nullptr)
             .arg(page ? page->Tablespaces->topLevelItemCount() : 0));
        return;
    }
    const auto choose = [&](QTreeWidgetItem *item)
    {
        page->Tablespaces->clearSelection();
        page->Tablespaces->setCurrentItem(item);
        item->setSelected(true);
        wait(100);
    };
    const auto sql = [&] { return QStringList(page->sql(user)).join("; ").remove("ALTER USER \"" + user + "\" "); };
    const QString on = " ON \"" + one->text(0) + "\"";
    choose(one);
    page->Value->click();
    number->setValue(5000);
    const QString typed = one->text(1), typedSql = sql();
    choose(two);
    choose(one);
    const QString again = one->text(1), againSql = sql();
    const int shown = int(number->value());
    // more KB than an int holds
    number->setValue(5000000);
    const QString large = one->text(1), largeSql = sql();
    choose(two);
    choose(one);
    const QString largeShown = QString::number(qint64(number->value())), largeAgain = sql();
    step("Security Manager, Quota: a quota past 2 TB is shown and written as it is",
         large == "5120000000 KB" && largeSql == "QUOTA 5120000000 K" + on && largeShown == "5000000" && largeAgain == largeSql,
         QString("5000000 MB typed: %1, [%2]; after a look at another: the field %3, [%4]").arg(large, largeSql, largeShown, largeAgain));
    number->setValue(5000);
    inKb->click();
    const QString unit = one->text(1), unitSql = sql();
    page->None->click();
    const QString none = one->text(1), noneSql = sql();
    page->Unlimited->click();
    const QString limitless = one->text(1), limitlessSql = sql();
    step(name, typed == "5120000 KB" && typedSql == "QUOTA 5120000 K" + on && again == typed && againSql == typedSql && shown == 5000
               && unit == "5000 KB" && unitSql == "QUOTA 5000 K" + on && none == "None" && noneSql.isEmpty()
               && limitless == "Unlimited" && limitlessSql == "QUOTA UNLIMITED" + on,
         QString("5000 MB typed: %1, [%2]; after a look at another: %3, [%4], the field %5; KB pressed: %6, [%7]; None: %8, [%9]")
         .arg(typed, typedSql, again, againSql).arg(shown).arg(unit, unitSql, none, noneSql) + QString("; Unlimited: %1, [%2]").arg(limitless, limitlessSql));
    page->changeUser(user);
    toWorkSpaceSingle::Instance().closeToolWidget(security);
    waitQuiet(15);
}
