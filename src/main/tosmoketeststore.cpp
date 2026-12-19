// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Exports of all rows of a kept PostgreSQL result read the rows TOra kept
// (the result store), not the grid: every row and the count checked, the
// file or the clipboard left as it was when anything is not right.

#include "main/tosmoketestparts.h"
#include "tools/toresultstoreexport.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCryptographicHash>
#include <QtGui/QClipboard>

void toSmokeTest::storeExportTest()
{
    toWorksheet *sheet = m_sheet;
    if (!sheet)
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    if (!sheet)
    {
        step("Export of all rows from the kept rows: a SQL Editor", false, "no SQL Editor opened");
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    m_doing = "Export of all rows from the kept rows";

    // the export window remembers what it was given: the steps after these
    // find it as it was
    const QStringList ownKeys = { "Export/Format", "Export/ColumnHeaders", "Export/RowNumbers", "Export/CsvByteOrderMark" };
    QMap<QString, QVariant> ownWas;
    {
        QSettings own;
        for (const QString &key : ownKeys)
            if (own.contains(key))
                ownWas.insert(key, own.value(key));
    }
    const QList<ToConfiguration::Global::OptionTypeEnum> clipKeys = { ToConfiguration::Global::DefaultListFormatInt,
                                                                      ToConfiguration::Global::ClipboardCHeadersBool,
                                                                      ToConfiguration::Global::ClipboardRHeadersBool };
    QList<QVariant> clipWas;
    for (const auto key : clipKeys)
        clipWas << toConfigurationNewSingle::Instance().option(key);
    const auto putBack = [&]()
    {
        QSettings own;
        for (const QString &key : ownKeys)
            if (ownWas.contains(key))
                own.setValue(key, ownWas.value(key));
            else
                own.remove(key);
        for (int i = 0; i < clipKeys.size(); ++i)
            toConfigurationNewSingle::Instance().setOption(clipKeys.at(i), clipWas.at(i));
    };

    const QString t = QString("public.tora_smoke_export_%1").arg(QCoreApplication::applicationPid());
    const int rows = 80000;
    otherSession("drop table if exists " + t);
    otherSession("create table " + t + " (id int, txt text)");
    // 256 characters a row: some 21 MiB, past the 16 MiB kept in memory
    otherSession("insert into " + t + " select g, repeat(md5(g::text), 8) from generate_series(1, " + QString::number(rows) + ") g");
    const auto txtOf = [](int id)
    {
        return QString::fromLatin1(QCryptographicHash::hash(QByteArray::number(id), QCryptographicHash::Md5).toHex()).repeated(8);
    };

    const auto grid = [&]() -> toResultTableView *
    {
        for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                return view;
        return nullptr;
    };
    const auto storeOf = [&]() -> toResultStorePtr
    {
        toResultTableView *view = grid();
        return view && view->model() ? view->model()->keptStore() : nullptr;
    };
    const auto stateOf = [&]()
    {
        toResultTableView *view = grid();
        return view && view->model() ? view->model()->fetchInfo().state : toEventQuery::Fetch::None;
    };
    // a statement run as F9 runs it; true when its first rows are shown
    const auto run = [&](const QString &sql)
    {
        sheet->editor()->setText(sql);
        sheet->editor()->setCursorPosition(0, 3);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        return trigger(sheet, "Execute current statement") && waitForRows(sheet, 60);
    };
    const auto complete = [&]()
    {
        return waitUntil([&] { return stateOf() == toEventQuery::Fetch::Complete; }, 120);
    };
    // the status line and TOra's message windows, emptied; what an action
    // says comes through the event loop, after the action has returned
    const auto read = [&]()
    {
        QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    text += " " + message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto said = [&]()
    {
        QString text;
        waitUntil([&] { text += read(); return !text.isEmpty(); }, 5);
        return text.simplified();
    };
    // before an action: what earlier ones said is gone
    const auto quiet = [&]()
    {
        wait(200);
        read();
    };

    QTemporaryDir folder;
    const QByteArray sentinel("the file that was there\n");
    const auto bytesOf = [](const QString &file)
    {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(no file)");
    };
    const auto plant = [&](const QString &file)
    {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(sentinel);
    };
    // what is in the folder besides the files named: a staged file left over
    const auto leftOver = [&](const QStringList &known)
    {
        QStringList left;
        for (const QString &name : QDir(folder.path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot))
            if (!known.contains(name))
                left << name;
        return left;
    };

    // The export window answered as its user would: a destination, a format,
    // all rows, the columns shown, the headings; then the file name.
    struct Choice
    {
        bool toFile = true;
        int format = 2;          // 0 text, 1 tab, 2 CSV, 3 HTML, 4 SQL, 5 XML, 6 workbook
        bool rowNumbers = false;
        bool selectedColumns = false;
        bool csvMark = false;
    };
    const auto exportAll = [&](toResultTableView *view, const Choice &choice, const QString &file)
    {
        QTimer::singleShot(300, view, [view, choice]()
        {
            for (toResultListFormat *open : view->findChildren<toResultListFormat*>())
                if (open->isVisible())
                {
                    (choice.toFile ? open->fileRadio : open->clipboardRadio)->setChecked(true);
                    open->formatCombo->setCurrentIndex(choice.format);
                    open->allRowsRadio->setChecked(true);
                    (choice.selectedColumns ? open->selectedColumnsRadio : open->allColumnsRadio)->setChecked(true);
                    open->includeColumnHeaderCheck->setChecked(true);
                    open->includeRowHeaderCheck->setChecked(choice.rowNumbers);
                    open->csvByteOrderMarkCheck->setChecked(choice.csvMark);
                    open->accept();
                }
        });
        qputenv("TORA_TEST_SAVE_FILE_AS", file.isEmpty() ? QByteArray("<cancel>") : file.toUtf8());
        m_answersFormat = true;
        const bool went = view->editSave(false);
        m_answersFormat = false;
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        return went;
    };
    // a CSV of id and txt: every row in order, as the server has it
    // lines of a text written with the system's line ends (CR LF on Windows)
    const auto linesOf = [](QByteArray bytes)
    {
        bytes.replace("\r\n", "\n");
        return bytes.split('\n');
    };
    const auto csvRight = [&](const QByteArray &bytes, int from, int to, bool numbered, QString *why)
    {
        const QList<QByteArray> lines = linesOf(bytes);
        // a heading, the rows, and the empty piece after the last line end
        if (lines.size() != to - from + 3)
        {
            *why = QString("%1 lines, not %2").arg(lines.size() - 2).arg(to - from + 1);
            return false;
        }
        for (int id = from; id <= to; ++id)
        {
            const QString want = (numbered ? QString("\"%1\",").arg(id - from + 1) : QString()) + QString("\"%1\",\"%2\"").arg(id).arg(txtOf(id));
            if (QString::fromLatin1(lines.at(id - from + 1)) != want)
            {
                *why = QString("row %1 reads [%2]").arg(id).arg(QString::fromLatin1(lines.at(id - from + 1).left(60)));
                return false;
            }
        }
        return true;
    };

    // 1. Every format from the kept rows, the grid left on its first page
    {
        QStringList wrong, done;
        if (!run(QString("select id, txt from %1 order by id").arg(t)) || !complete())
            wrong << "the result was not read to its end";
        toResultStorePtr store = storeOf();
        toResultTableView *view = grid();
        const int shownBefore = view && view->model() ? view->model()->rowCount() : -1;
        if (!store || !store->onDisk() || store->rows() != rows)
            wrong << QString("the kept rows: %1, on disk %2").arg(store ? store->rows() : -1).arg(store && store->onDisk());
        const QStringList extensions = { "txt", "tab", "csv", "html", "sql", "xml", "xlsx" };
        QStringList names;
        for (const auto &extension : extensions)
            names << QStringLiteral("all.") + extension;
        for (int format = 0; format < names.size() && view && wrong.isEmpty(); ++format)
        {
            if (format == 6 && !toXlsxWriter::available())
                continue;
            const QString file = folder.filePath(names.at(format));
            quiet();
            Choice choice;
            choice.format = format;
            const bool went = exportAll(view, choice, file);
            const QString status = said();
            QString why;
            bool right = went && status.contains(QString("Exported %1 rows").arg(QLocale().toString(rows)));
            if (format == 6)
            {
                toXlsxReader reader;
                int count = 0;
                QString last;
                if (reader.open(file) && reader.select(0))
                {
                    toImportRow row;
                    while (reader.next(row))
                        if (++count > 1 && row.values.size() == 2)
                            last = row.values.at(0).text + "," + row.values.at(1).text;
                }
                right = right && count == rows + 1 && last == QString("%1,%2").arg(rows).arg(txtOf(rows));
                why = QString("%1 rows in the sheet, the last [%2]").arg(count).arg(last.left(40));
            }
            else
            {
                const QByteArray bytes = bytesOf(file);
                if (format == 2)
                    right = right && csvRight(bytes, 1, rows, false, &why);
                else
                {
                    // the rows counted by what each format writes once a row
                    const QByteArray each[] = { "\n", "\n", "", "<tr>", "insert into ", "<row>" };
                    int count = int(bytes.toLower().count(each[format]));
                    int want = format == 0 ? rows + 2 : format == 4 ? rows : rows + 1;
                    const QString last = QString::number(rows);
                    const bool lastThere = bytes.contains(QString("%1\t%2").arg(rows).arg(txtOf(rows)).toLatin1())
                                           || bytes.contains(QString("%1, '%2'").arg(rows).arg(txtOf(rows)).toLatin1())
                                           || bytes.contains(QString("%1 %2").arg(rows).arg(txtOf(rows)).toLatin1())
                                           || bytes.contains(QString("\t\t%1").arg(txtOf(rows)).toLatin1())
                                           || bytes.contains(QString(">%1</Data>").arg(txtOf(rows)).toLatin1());
                    right = right && count == want && lastThere;
                    why = QString("%1 counted, %2 wanted; the last row there: %3").arg(count).arg(want).arg(lastThere);
                    Q_UNUSED(last);
                }
            }
            if (!right)
                wrong << QString("%1: %2; said [%3]").arg(names.at(format), why, status.left(120));
            else
                done << names.at(format);
            QFile::remove(file);
        }
        view = grid();
        const int shownAfter = view && view->model() ? view->model()->rowCount() : -1;
        if (shownAfter != shownBefore || shownAfter >= rows)
            wrong << QString("the grid held %1 rows before and %2 after").arg(shownBefore).arg(shownAfter);
        if (!leftOver({}).isEmpty())
            wrong << "left in the folder: " + leftOver({}).join(' ');
        step("Export of all rows (PostgreSQL): every format is written from the kept rows, every row checked, the grid keeps only what it showed",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 rows in %2; the grid holds %3").arg(rows).arg(done.join(' ')).arg(shownAfter) : wrong.join(" | "));

        // the choice of columns: the row numbers, a hidden column, the selection
        wrong.clear();
        if (view)
        {
            const QString file = folder.filePath("numbered.csv");
            Choice choice;
            choice.rowNumbers = true;
            exportAll(view, choice, file);
            QString why;
            if (!csvRight(bytesOf(file), 1, rows, true, &why))
                wrong << "with row numbers: " + why;
            QFile::remove(file);
            view->hideColumn(2);
            exportAll(view, Choice(), file);
            QList<QByteArray> lines = linesOf(bytesOf(file));
            if (lines.size() != rows + 2 || lines.value(rows) != QString("\"%1\"").arg(rows).toLatin1())
                wrong << QString("with txt hidden: %1 lines, the last [%2]").arg(lines.size() - 2).arg(QString::fromLatin1(lines.value(rows).left(40)));
            view->showColumn(2);
            QFile::remove(file);
            view->clearSelection();
            view->setCurrentIndex(view->model()->index(0, 2));
            view->selectionModel()->select(view->model()->index(0, 2), QItemSelectionModel::ClearAndSelect);
            choice = Choice();
            choice.selectedColumns = true;
            exportAll(view, choice, file);
            lines = linesOf(bytesOf(file));
            if (lines.size() != rows + 2 || lines.value(rows) != QString("\"%1\"").arg(txtOf(rows)).toLatin1())
                wrong << QString("txt chosen: %1 lines, the last [%2]").arg(lines.size() - 2).arg(QString::fromLatin1(lines.value(rows).left(40)));
            QFile::remove(file);
            view->clearSelection();
        }
        step("Export of all rows (PostgreSQL): row numbers, hidden columns and chosen columns are as the grid gives them",
             wrong.isEmpty(), wrong.join(" | "));

        // The clipboard: all rows up to its limit, exactly; over it, refused,
        // and the clipboard keeps what it had
        wrong.clear();
        if (view)
        {
            Choice choice;
            choice.toFile = false;
            qApp->clipboard()->setText("the clipboard as it was");
            exportAll(view, choice, QString());
            const QString whole = qApp->clipboard()->text();
            QString why;
            if (!csvRight(whole.toLatin1(), 1, rows, false, &why))
                wrong << "copied: " + why;
            const qint64 bytes = qint64(whole.size()) * 2;
            for (const qint64 limit : { bytes, bytes - 2 })
            {
                qputenv("TORA_TEST_CLIPBOARD_LIMIT", QByteArray::number(limit));
                qApp->clipboard()->setText("the clipboard as it was");
                quiet();
                exportAll(view, choice, QString());
                const QString now = qApp->clipboard()->text();
                const QString status = said();
                if (limit == bytes && now != whole)
                    wrong << QString("at the limit of %1 bytes: %2 characters copied").arg(limit).arg(now.size());
                if (limit < bytes && (now != "the clipboard as it was" || !status.contains("clipboard")))
                    wrong << QString("one character over the limit: the clipboard holds %1 characters; said [%2]").arg(now.size()).arg(status.left(120));
            }
            qunsetenv("TORA_TEST_CLIPBOARD_LIMIT");
        }
        step("Copy of all rows (PostgreSQL): the clipboard takes the text up to its limit exactly, and over it keeps what it had",
             wrong.isEmpty(), wrong.join(" | "));

        // A write that fails half way, and Cancel while it writes: the file
        // that was there stays, and nothing staged is left
        wrong.clear();
        if (view)
        {
            const QString file = folder.filePath("kept.csv");
            plant(file);
            qputenv("TORA_TEST_EXPORT_FAIL_AT_BYTE", "1000000");
            quiet();
            exportAll(view, Choice(), file);
            QString status = said();
            qunsetenv("TORA_TEST_EXPORT_FAIL_AT_BYTE");
            if (bytesOf(file) != sentinel || !status.contains("No space left"))
                wrong << QString("a full disk: the file holds %1 bytes; said [%2]").arg(bytesOf(file).size()).arg(status.left(120));
            for (const int format : { 2, 6 })
            {
                if (format == 6 && !toXlsxWriter::available())
                    continue;
                const QString name = folder.filePath(format == 6 ? "kept.xlsx" : "kept.csv");
                plant(name);
                qputenv("TORA_TEST_EXPORT_ROW_MS", "1");
                QString pressed;
                QTimer cancel;
                connect(&cancel, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QProgressDialog *progress = qobject_cast<QProgressDialog*>(top))
                            if (progress->objectName() == "storeExportProgress" && progress->isVisible() && progress->value() > 100)
                                if (QPushButton *button = progress->findChild<QPushButton*>())
                                {
                                    pressed = QString("at row %1").arg(progress->value());
                                    button->click();
                                    cancel.stop();
                                }
                });
                cancel.start(100);
                Choice choice;
                choice.format = format;
                quiet();
                const bool went = exportAll(view, choice, name);
                cancel.stop();
                status = said();
                qunsetenv("TORA_TEST_EXPORT_ROW_MS");
                if (went || pressed.isEmpty() || bytesOf(name) != sentinel || !status.contains("canceled"))
                    wrong << QString("Cancel while writing %1 (%2): written %3, the file holds %4 bytes; said [%5]")
                             .arg(name.section('/', -1), pressed.isEmpty() ? QString("never pressed") : pressed).arg(went)
                             .arg(bytesOf(name).size()).arg(status.left(120));
            }
            const QStringList left = leftOver({ "kept.csv", "kept.xlsx" });
            if (!left.isEmpty())
                wrong << "left in the folder: " + left.join(' ');
            QFile::remove(folder.filePath("kept.csv"));
            QFile::remove(folder.filePath("kept.xlsx"));
        }
        step("Export of all rows (PostgreSQL): a write that fails half way, or Cancel while writing a text or a workbook, leaves the file that was there",
             wrong.isEmpty(), wrong.join(" | "));

        // a sorted grid, and one sorted then read on: its own order, from
        // the grid (all rows read into it), not from the kept rows
        wrong.clear();
        if (run(QString("select id, txt from %1 where id <= 3000 order by id").arg(t)) && complete() && (view = grid()))
        {
            const int first = view->model()->rowCount();
            view->model()->sort(1, Qt::DescendingOrder);
            view->model()->fetchMore(QModelIndex());
            waitUntil([&] { toResultTableView *v = grid(); return v && v->model()->rowCount() > first; }, 20);
            const QString file = folder.filePath("sorted.csv");
            quiet();
            exportAll(view, Choice(), file);
            const QString status = said();
            const QList<QByteArray> lines = linesOf(bytesOf(file));
            toResultTableView *now = grid();
            const int held = now && now->model() ? now->model()->rowCount() : -1;
            // the order the grid shows, which the kept rows do not have
            QStringList order;
            for (int row = 0; now && row < 3; ++row)
                order << now->model()->index(row, 1).data().toString();
            QStringList written;
            for (int line = 1; line <= 3 && line < lines.size(); ++line)
                written << QString::fromLatin1(lines.at(line)).section(',', 0, 0).remove('"');
            if (status.contains("Exported") || held != 3000 || lines.size() != 3002 || written != order)
                wrong << QString("said [%1]; the grid holds %2 rows; %3 lines, the first ids %4, the grid's %5")
                         .arg(status.left(80)).arg(held).arg(lines.size() - 2).arg(written.join(' '), order.join(' '));
            QFile::remove(file);
        }
        else
            wrong << "the result was not read";
        step("Export of all rows (PostgreSQL): a grid sorted, even before more rows came, is exported in its own order from the grid",
             wrong.isEmpty(), wrong.join(" | "));
    }

    // 2. While the rows are still being read: the export waits; Cancel
    // while it waits writes nothing; after a Stop it is refused
    {
        QStringList wrong;
        const QString slow = "select g as id, md5(g::text) as m from generate_series(1, %1) g, lateral (select pg_sleep(0.0005 + 0 * g)) s";
        const QString slowBusy = "select count(*) from pg_stat_activity where pid <> pg_backend_pid() "
                                 "and query like '%generate_series(1, %1) g, lateral%' and state <> 'idle'";
        if (run(slow.arg(4000)) && stateOf() == toEventQuery::Fetch::Reading)
        {
            toResultTableView *view = grid();
            const QString file = folder.filePath("waited.csv");
            quiet();
            const bool went = exportAll(view, Choice(), file);
            const QString status = said();
            const QList<QByteArray> lines = linesOf(bytesOf(file));
            toResultTableView *now = grid();
            const int held = now && now->model() ? now->model()->rowCount() : -1;
            if (!went || lines.size() != 4002 || lines.value(4000) != QString("\"4000\",\"%1\"").arg(QString::fromLatin1(QCryptographicHash::hash("4000", QCryptographicHash::Md5).toHex())).toLatin1()
                    || held >= 4000)
                wrong << QString("waited: written %1, %2 lines, the last [%3], the grid holds %4; said [%5]").arg(went).arg(lines.size() - 2)
                         .arg(QString::fromLatin1(lines.value(4000).left(50))).arg(held).arg(status.left(100));
            QFile::remove(file);
        }
        else
            wrong << "the slow statement was not still being read";

        const auto stopOn = [&]()
        {
            for (QAction *action : sheet->findChildren<QAction*>())
                if (action->text() == "Stop execution")
                    return action->isEnabled();
            return false;
        };
        if (run(slow.arg(100000)) && stateOf() == toEventQuery::Fetch::Reading)
        {
            // the result before this one had rows not shown when it was
            // replaced: the end of its reading is not this statement's end
            waitUntil([&] { return grid() && grid()->fetchLineText().contains("still reading"); }, 20);
            wait(500);
            const bool stopBefore = stopOn();
            step("SQL Editor (PostgreSQL): Stop stays on for a statement run after a result whose rows were not all shown",
                 stopBefore && stateOf() == toEventQuery::Fetch::Reading,
                 QString("Stop %1; the line says [%2]").arg(stopBefore ? "on" : "greyed").arg(grid() ? grid()->fetchLineText() : QString()));
            toResultTableView *view = grid();
            const QString file = folder.filePath("waiting.csv");
            plant(file);
            QString pressed;
            QTimer cancel;
            connect(&cancel, &QTimer::timeout, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QProgressDialog *progress = qobject_cast<QProgressDialog*>(top))
                        if (progress->objectName() == "storeExportWait" && progress->isVisible())
                            if (QPushButton *button = progress->findChild<QPushButton*>())
                            {
                                pressed = progress->labelText();
                                button->click();
                                cancel.stop();
                            }
            });
            cancel.start(500);
            quiet();
            const bool went = exportAll(view, Choice(), file);
            cancel.stop();
            const QString status = said();
            if (went || pressed.isEmpty() || bytesOf(file) != sentinel || !status.contains("canceled"))
                wrong << QString("Cancel while waiting: written %1, pressed [%2], the file holds %3 bytes; said [%4]")
                         .arg(went).arg(pressed, QString::number(bytesOf(file).size()), status.left(100));
            // Stop: what was kept is not the result, and is not exported
            const bool stopAfter = stopOn();
            const bool stopped = waitUntil([&] { return trigger(sheet, "Stop execution"); }, 10);
            if (!stopped)
                wrong << QString("Stop was not enabled (before the export %1, after it %2); the reading: %3, the line says [%4]")
                         .arg(stopBefore).arg(stopAfter).arg(int(stateOf()))
                         .arg(grid() ? grid()->fetchLineText() : QString());
            waitUntil([&] { return stateOf() == toEventQuery::Fetch::Stopped; }, 20);
            if (!waitUntil([&] { return otherSession(slowBusy.arg(100000)) == "0"; }, 20))
                wrong << "after Stop the session still runs the statement";
            quiet();
            const bool afterStop = exportAll(grid(), Choice(), file);
            const QString refused = said();
            qApp->clipboard()->setText("the clipboard as it was");
            Choice copy;
            copy.toFile = false;
            quiet();
            exportAll(grid(), copy, QString());
            const QString clipRefused = said();
            if (afterStop || bytesOf(file) != sentinel || !refused.contains("not complete")
                    || qApp->clipboard()->text() != "the clipboard as it was" || !clipRefused.contains("not complete"))
                wrong << QString("after Stop: written %1, the file holds %2 bytes, said [%3]; the clipboard [%4], said [%5]")
                         .arg(afterStop).arg(bytesOf(file).size()).arg(refused.left(100), qApp->clipboard()->text().left(30), clipRefused.left(100));
            QFile::remove(file);
        }
        else
            wrong << "the long statement was not still being read";
        if (!leftOver({}).isEmpty())
            wrong << "left in the folder: " + leftOver({}).join(' ');
        step("Export of all rows (PostgreSQL): while the rows come it waits, Cancel while waiting writes nothing, and after Stop it is refused",
             wrong.isEmpty(), wrong.join(" | "));
    }

    // 2b. Cancel pressed in the moment the last row comes; another result
    // shown while the file is being chosen; the tab closed while the export
    // waits for its rows
    {
        QStringList wrong;
        const QString slow = "select g as id, md5(g::text) as m from generate_series(1, %1) g, lateral (select pg_sleep(0.0005 + 0 * g)) s";
        const auto waitDialog = []() -> QProgressDialog *
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QProgressDialog *progress = qobject_cast<QProgressDialog*>(top))
                    if (progress->objectName() == "storeExportWait" && progress->isVisible())
                        return progress;
            return nullptr;
        };
        if (run(slow.arg(4000)) && stateOf() == toEventQuery::Fetch::Reading)
        {
            toResultTableView *view = grid();
            const QString file = folder.filePath("canceled-at-end.csv");
            plant(file);
            bool pressed = false;
            const QMetaObject::Connection atEnd = connect(view->model(), &toResultModel::fetchChanged, this, [&]()
            {
                if (pressed || view->model()->fetchInfo().state != toEventQuery::Fetch::Complete)
                    return;
                if (QProgressDialog *progress = waitDialog())
                    if (QPushButton *button = progress->findChild<QPushButton*>())
                    {
                        button->click();
                        pressed = true;
                    }
            });
            quiet();
            const bool went = exportAll(view, Choice(), file);
            disconnect(atEnd);
            const QString status = said();
            if (!pressed || went || bytesOf(file) != sentinel || !status.contains("canceled"))
                wrong << QString("Cancel with the last row: pressed %1, written %2, the file holds %3 bytes; said [%4]")
                         .arg(pressed).arg(went).arg(bytesOf(file).size()).arg(status.left(100));
            QFile::remove(file);
        }
        else
            wrong << "the slow statement was not still being read";

        if (run(QString("select id, txt from %1 order by id limit 50").arg(t)) && complete())
        {
            toResultTableView *view = grid();
            const QString file = folder.filePath("replaced.csv");
            plant(file);
            bool replaced = false;
            QTimer::singleShot(800, this, [&]()
            {
                sheet->editor()->setText("select 'another' as other");
                sheet->editor()->setCursorPosition(0, 3);
                replaced = trigger(sheet, "Execute current statement");
            });
            qputenv("TORA_TEST_SAVE_DIALOG_MS", "3000");
            quiet();
            const bool went = exportAll(view, Choice(), file);
            qunsetenv("TORA_TEST_SAVE_DIALOG_MS");
            // the statement run meanwhile says its own line too
            QString status;
            waitUntil([&] { status += read(); return status.contains("another result"); }, 5);
            status = status.simplified();
            if (!replaced || went || bytesOf(file) != sentinel || !status.contains("another result"))
                wrong << QString("another result while choosing the file: run %1, written %2, the file holds %3 bytes [%4]; said [%5]")
                         .arg(replaced).arg(went).arg(bytesOf(file).size()).arg(QString::fromLatin1(bytesOf(file).left(40)), status.left(100));
            QFile::remove(file);
        }
        else
            wrong << "the short result was not read";

        toWorksheet *first = sheet;
        toWorksheet *second = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                second = qobject_cast<toWorksheet*>(tool->createWindow());
        QPointer<toWorksheet> secondLeft(second);
        if (second)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(second);
            sheet = second;
            const QString busy = "select count(*) from pg_stat_activity where pid <> pg_backend_pid() "
                                 "and query like '%generate_series(1, 100001) g, lateral%' and state <> 'idle'";
            if (run(slow.arg(100001)) && stateOf() == toEventQuery::Fetch::Reading)
            {
                const QString file = folder.filePath("tab-closed.csv");
                plant(file);
                QPointer<toWorksheet> closing(second);
                bool closed = false;
                QTimer watch;
                connect(&watch, &QTimer::timeout, this, [&]()
                {
                    if (!closing || !waitDialog())
                        return;
                    watch.stop();
                    closing->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(closing);
                    closed = true;
                });
                watch.start(300);
                quiet();
                const bool went = exportAll(grid(), Choice(), file);
                watch.stop();
                waitUntil([&] { return !closing; }, 10);
                if (!closed || went || closing || bytesOf(file) != sentinel)
                    wrong << QString("tab closed while waiting: closed %1, written %2, the tab %3, the file holds %4 bytes")
                             .arg(closed).arg(went).arg(closing ? "is still there" : "is gone").arg(bytesOf(file).size());
                if (!waitUntil([&] { return otherSession(busy) == "0"; }, 30))
                    wrong << "after the tab closed its statement still runs";
                QFile::remove(file);
            }
            else
                wrong << "the statement of the second tab was not still being read";
            sheet = first;
            if (secondLeft)
            {
                secondLeft->editor()->setModified(false);
                toWorkSpaceSingle::Instance().closeToolWidget(secondLeft);
            }
            toWorkSpaceSingle::Instance().setCurrentTool(first);
        }
        else
            wrong << "no second SQL Editor opened";
        // The tab closed while the format dialog is open, and while the
        // question whether to replace a file is open: each ends the export
        for (const bool atQuestion : { false, true })
        {
            toWorksheet *other = nullptr;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                    other = qobject_cast<toWorksheet*>(tool->createWindow());
            if (!other)
            {
                wrong << "no further SQL Editor opened";
                break;
            }
            toWorkSpaceSingle::Instance().setCurrentTool(other);
            QPointer<toWorksheet> closing(other);
            sheet = other;
            const bool ran = run(QString("select id, txt from %1 order by id limit 50").arg(t)) && complete();
            toResultTableView *view = grid();
            sheet = first;
            const QString what = atQuestion ? "the question whether to replace the file" : "the Copy or Export window";
            if (!ran || !view)
                wrong << "the result for closing the tab at " + what + " was not read";
            else
            {
                // without its extension: the name with it is asked about
                const QString typed = folder.filePath(atQuestion ? "asked" : "formatting");
                const QString file = typed + ".csv";
                plant(file);
                bool closed = false;
                QTimer watch;
                connect(&watch, &QTimer::timeout, this, [&]()
                {
                    if (!closing)
                        return;
                    bool open = false;
                    for (QWidget *top : QApplication::topLevelWidgets())
                    {
                        if (!top->isVisible())
                            continue;
                        if (atQuestion)
                        {
                            QMessageBox *box = qobject_cast<QMessageBox*>(top);
                            open = open || (box && box->text().contains("already exists"));
                        }
                        else
                            open = open || qobject_cast<toResultListFormat*>(top);
                    }
                    if (atQuestion)
                        for (toResultListFormat *format : view->findChildren<toResultListFormat*>())
                            if (format->isVisible())
                            {
                                format->fileRadio->setChecked(true);
                                format->formatCombo->setCurrentIndex(Choice().format);
                                format->allRowsRadio->setChecked(true);
                                format->accept();
                            }
                    if (!open)
                        return;
                    watch.stop();
                    closing->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(closing);
                    closed = true;
                });
                watch.start(200);
                qputenv("TORA_TEST_SAVE_FILE_AS", typed.toUtf8());
                m_answersFormat = true;
                m_answersOwn = true;
                const bool went = view->editSave(false);
                m_answersOwn = false;
                m_answersFormat = false;
                qunsetenv("TORA_TEST_SAVE_FILE_AS");
                watch.stop();
                waitUntil([&] { return !closing; }, 10);
                if (!closed || went || closing || bytesOf(file) != sentinel)
                    wrong << QString("tab closed at %1: closed %2, written %3, the tab %4, the file holds %5 bytes")
                             .arg(what).arg(closed).arg(went).arg(closing ? "is still there" : "is gone").arg(bytesOf(file).size());
                QFile::remove(file);
            }
            if (closing)
            {
                closing->editor()->setModified(false);
                toWorkSpaceSingle::Instance().closeToolWidget(closing);
            }
            toWorkSpaceSingle::Instance().setCurrentTool(first);
        }
        if (!leftOver({}).isEmpty())
            wrong << "left in the folder: " + leftOver({}).join(' ');
        step("Export of all rows (PostgreSQL): Cancel with the last row writes nothing; another result shown while the file is chosen "
             "is not written in its place; a tab closed while the export waits, or while its window or question is open, ends it",
             wrong.isEmpty(), wrong.join(" | "));
    }

    // 3. A kept row that does not read back as it was written (its record
    // damaged on disk): refused, the file that was there stays
    {
        QStringList wrong;
        if (run(QString("select id, txt from %1 order by id").arg(t)) && complete())
        {
            toResultStorePtr store = storeOf();
            QString damaged;
            if (store && store->onDisk())
            {
                // the larger of the two files holds the records
                QFileInfoList files = QDir(store->folder()).entryInfoList(QDir::Files, QDir::Size);
                if (!files.isEmpty())
                {
                    QFile records(files.first().absoluteFilePath());
                    if (records.open(QIODevice::ReadWrite))
                    {
                        records.seek(records.size() / 2);
                        QByteArray middle = records.read(64);
                        for (char &c : middle)
                            c = char(~c);
                        records.seek(records.size() / 2);
                        records.write(middle);
                        damaged = files.first().fileName();
                    }
                }
            }
            if (damaged.isEmpty())
                wrong << "no kept rows on disk to damage";
            for (const int format : { 2, 6 })
            {
                if (format == 6 && !toXlsxWriter::available())
                    continue;
                const QString file = folder.filePath(format == 6 ? "damaged.xlsx" : "damaged.csv");
                plant(file);
                Choice choice;
                choice.format = format;
                quiet();
                const bool went = exportAll(grid(), choice, file);
                const QString status = said();
                if (went || bytesOf(file) != sentinel || !status.contains("could not be read"))
                    wrong << QString("%1: written %2, the file holds %3 bytes; said [%4]").arg(file.section('/', -1)).arg(went)
                             .arg(bytesOf(file).size()).arg(status.left(140));
                QFile::remove(file);
            }
        }
        else
            wrong << "the result was not read to its end";
        // the same from a sorted grid, which reads the kept rows into
        // itself first: the damaged row ends that reading, and the rows
        // before it are not the result
        if (toResultTableView *view = grid())
        {
            const QString file = folder.filePath("damaged-sorted.csv");
            plant(file);
            view->model()->sort(1, Qt::DescendingOrder);
            quiet();
            const bool went = exportAll(view, Choice(), file);
            const QString status = said();
            if (went || bytesOf(file) != sentinel || !status.contains("could not be read"))
                wrong << QString("sorted: written %1, the file holds %2 bytes; said [%3]").arg(went).arg(bytesOf(file).size()).arg(status.left(140));
            QFile::remove(file);
        }
        if (!leftOver({}).isEmpty())
            wrong << "left in the folder: " + leftOver({}).join(' ');
        step("Export of all rows (PostgreSQL): a kept row that does not check stops a text or a workbook, and the file that was there stays",
             wrong.isEmpty(), wrong.join(" | "));
    }

    // 4. The file encoding cannot hold a character of the last row: the
    // file is begun again as UTF-8 with one mark, every row in it
    {
        QStringList wrong;
        toConfiguration &configuration = toConfigurationNewSingle::Instance();
        const QVariant encodingWas = configuration.option(ToConfiguration::Main::Encoding);
        const QVariant endsWas = configuration.option(ToConfiguration::Main::LineEnd);
        configuration.setOption(ToConfiguration::Main::Encoding, QVariant(QString("ISO-8859-1")));
        configuration.setOption(ToConfiguration::Main::LineEnd, QVariant(QString("Windows")));
        const QString chinese = QString::fromUtf8("\xe4\xb8\xad\xe6\x96\x87");
        if (run(QString("select id, case when id = 3000 then txt || '%2' else txt end as txt from %1 where id <= 3000 order by id").arg(t, chinese))
                && complete())
        {
            const QString file = folder.filePath("wide.csv");
            quiet();
            const bool went = exportAll(grid(), Choice(), file);
            const QString status = said();
            const QByteArray bytes = bytesOf(file);
            QString text = QString::fromUtf8(bytes.mid(3));
            const bool oneMark = bytes.startsWith("\xef\xbb\xbf") && bytes.indexOf("\xef\xbb\xbf", 1) < 0;
            const bool crlf = text.count("\r\n") == 3001 && text.count('\n') == 3001;
            text.replace("\r\n", "\n");
            QString why;
            const bool lastRight = text.contains(txtOf(3000) + chinese);
            const bool rowsRight = csvRight(QString(text).remove(chinese).toLatin1(), 1, 3000, false, &why);
            if (!went || !oneMark || !crlf || !rowsRight || !lastRight || !status.contains("UTF-8"))
                wrong << QString("written %1, one mark %2, Windows line ends %3, rows %4 (%5); said [%6]").arg(went).arg(oneMark).arg(crlf)
                         .arg(rowsRight).arg(why, status.left(120));
            QFile::remove(file);
        }
        else
            wrong << "the result was not read to its end";
        configuration.setOption(ToConfiguration::Main::Encoding, encodingWas);
        configuration.setOption(ToConfiguration::Main::LineEnd, endsWas);
        step("Export of all rows (PostgreSQL): a character the file encoding cannot hold begins the file again as UTF-8 with one mark, every row in it",
             wrong.isEmpty(), wrong.join(" | "));
    }

    // 5. A workbook of all rows holds every value whole, or is not written:
    // a long text, a long binary value, a control character
    if (toXlsxWriter::available())
    {
        QStringList wrong;
        const QString odd = t + "_odd";
        otherSession("drop table if exists " + odd);
        otherSession("create table " + odd + " (id int, txt text, bin bytea)");
        otherSession("insert into " + odd + " values (1, repeat('x', 32767), null), (2, repeat('x', 32768), null), "
                     "(3, 'a' || chr(1) || 'b', null), (4, 'short', decode(repeat('ab', 16383), 'hex')), (5, 'short', decode(repeat('ab', 16384), 'hex'))");
        const auto workbookOf = [&](const QString &where, const QString &name)
        {
            const QString file = folder.filePath(name);
            plant(file);
            if (!run(QString("select id, txt, bin from %1 where %2 order by id").arg(odd, where)) || !complete())
                return QString("not read");
            Choice choice;
            choice.format = 6;
            quiet();
            const bool went = exportAll(grid(), choice, file);
            const QString status = said();
            const bool kept = bytesOf(file) == sentinel;
            QFile::remove(file);
            return QString("%1|%2|%3").arg(went ? "written" : "not written", kept ? "kept" : "replaced", status);
        };
        const QString fits = workbookOf("id in (1, 4)", "fits.xlsx");
        if (!fits.startsWith("written|replaced"))
            wrong << "32,767 characters and 16,383 bytes: " + fits.left(140);
        for (const auto &[where, word] : { std::pair<QString, QString>("id = 2", "32,767"), std::pair<QString, QString>("id = 3", "control"),
                                           std::pair<QString, QString>("id = 5", "16,383") })
        {
            const QString result = workbookOf(where, "odd.xlsx");
            if (!result.startsWith("not written|kept") || !result.contains(word))
                wrong << where + ": " + result.left(160);
        }
        otherSession("drop table if exists " + odd);
        step("Export of all rows to a workbook (PostgreSQL): a value a cell cannot hold whole stops it, and the file that was there stays",
             wrong.isEmpty(), wrong.join(" | "));
    }

    otherSession("drop table if exists " + t);
    putBack();
    read();
}
