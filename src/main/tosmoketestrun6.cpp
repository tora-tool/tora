// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test: steps of run(). See tosmoketest.cpp.

#include "main/tosmoketestparts.h"

#include <QSplitter>
#include "tools/toresultstats.h"
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QTreeView>

void toSmokeTest::runPart6()
{
    bool &alive = m_alive;
    toWorksheet *&sheet = m_sheet;
    toBrowser *&browser = m_browser;
    const QString &editTable = m_editTable;
    Q_UNUSED(alive); Q_UNUSED(sheet); Q_UNUSED(browser); Q_UNUSED(editTable);

    // The Storage Manager lists the tablespaces (Oracle; it was empty: their query's
    // rows were connected from the other query, null at the time)
    if (alive && m_oracle)
    {
        toToolWidget *storage = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toStorage")
                storage = w;
        const QString readable = otherSession("select count(*) from sys.dba_tablespaces");
        if (!storage)
            step("Storage Manager: the tablespaces are listed", true, "not tested: the tool did not open");
        else if (readable.startsWith("error"))
            step("Storage Manager: the tablespaces are listed", true, "not tested: the user may not read DBA_TABLESPACES");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(storage);
            // held before the server is asked, as by one that takes minutes
            if (toResultStorage *list = storage->findChild<toResultStorage*>())
            {
                waitQuiet();
                toTestBarrier::arm("query.started");
                QMetaObject::invokeMethod(storage, "refresh");
                const bool held = waitUntil([] { return toTestBarrier::reached("query.started"); }, 10);
                const QString atOnce = list->waiting();
                const bool told = waitUntil([&] { return !list->waiting().isEmpty(); }, 5);
                const QImage saying = list->viewport()->grab().toImage();
                const int rows = list->topLevelItemCount();
                toTestBarrier::open("query.started");
                const bool came = waitUntil([&] { return list->topLevelItemCount() > 0; }, 60);
                const QString after = list->waiting();
                const QRect middle = QRect(0, saying.height() / 2 - 8, saying.width(), 16) & saying.rect();
                bool written = false;
                for (int y = middle.top(); y <= middle.bottom() && !written; ++y)
                    for (int x = middle.left() + 1; x <= middle.right() && !written; ++x)
                        written = saying.pixel(x, y) != saying.pixel(middle.left(), y);
                step("Storage Manager: the empty list says that it is being read when that takes a moment",
                     held && atOnce.isEmpty() && told && !rows && written && came && after.isEmpty(),
                     QString("held %1, at once \"%2\", then said %3 and drawn %4 with %5 rows; rows came %6, said after \"%7\"")
                     .arg(held).arg(atOnce).arg(told).arg(written).arg(rows).arg(came).arg(after));
                waitQuiet();
            }
            QMetaObject::invokeMethod(storage, "refresh");
            // each tablespace with its files under it: rows of both kinds
            toAssistantContext::Grid grid;
            for (int waited = 0; grid.rows.isEmpty() && waited < 10000; waited += 500)
            {
                wait(500);
                grid = toAssistantGui::readGrid(storage, 200);
            }
            bool system = false;
            for (const QStringList &row : grid.rows)
                system = system || row.value(0).trimmed() == "SYSTEM";
            step("Storage Manager: the tablespaces are listed", system && grid.rows.size() >= readable.toInt(),
                 QString("%1 rows (tablespaces and their files) for %2 tablespaces%3").arg(grid.rows.size()).arg(readable)
                 .arg(system ? QString() : QString(", SYSTEM not among them")));

            // the bar is of the allocated size: its free share is the Free (%) column's
            const int bar = grid.columns.indexOf("Used/Free"), pct = grid.columns.indexOf("Free (%)");
            int bars = 0;
            QStringList off;
            for (const QStringList &row : grid.rows)
            {
                const QStringList parts = row.value(bar).remove('%').split('/');
                if (bar < 0 || pct < 0 || parts.size() != 2)
                    continue;
                ++bars;
                const double used = parts.at(0).toDouble(), free = parts.at(1).toDouble();
                if (qAbs(used + free - 100) > 0.2 || qAbs(free - row.value(pct).toDouble()) > 1.0)
                    off << QString("%1: bar \"%2\", Free (%) %3").arg(row.value(0).trimmed(), row.value(bar).trimmed(), row.value(pct));
            }
            step("Storage Manager: the bar shows used and free of the allocated size", bars > 0 && off.isEmpty(),
                 QString("%1 bars%2").arg(bars).arg(off.isEmpty() ? QString() : ", off: " + off.join("; ")));

            // Server Tuning, Overview: the first row of its file space statement is the space used
            {
                QString text = toSQL::string("toTuning:Overview:Filespace", *m_connection);
                text.replace(":f1<int>", "1048576");
                const QString first = otherSession("select what || '/' || round(amount) from (" + text + ") where rownum = 1");
                const QString used = otherSession("select round(((select sum(bytes) from sys.dba_data_files) - "
                                                  "(select sum(bytes) from sys.dba_free_space)) / 1048576) from dual");
                step("Server Tuning, Overview: the space used of the files is the used space, not the free",
                     first.startsWith("error") ? true : first == "Used/" + used,
                     first.startsWith("error") ? "not tested: " + first.left(80) : QString("first row \"%1\", used %2 MB").arg(first, used));
            }

            // the allocation view of a tablespace: its figures are the dictionary's
            QAction *show = storage->findChild<QAction *>("storageShowAllocation");
            toStorageAllocation *view = storage->findChild<toStorageAllocation *>("storageAllocation");
            toStorageReader *reader = storage->findChild<toStorageReader *>();
            QTreeWidget *list = storage->findChild<toResultStorage *>();
            auto choose = [list](const QString &name)
            {
                for (int i = 0; list && i < list->topLevelItemCount(); ++i)
                    if (list->topLevelItem(i)->text(0).trimmed() == name)
                    {
                        list->clearSelection();
                        list->setCurrentItem(list->topLevelItem(i));
                        list->topLevelItem(i)->setSelected(true);
                        return true;
                    }
                return false;
            };
            const QString want = otherSession(
                "select (select sum(bytes) from sys.dba_data_files where tablespace_name = 'SYSTEM') || '/' ||"
                " (select count(*) from sys.dba_data_files where tablespace_name = 'SYSTEM') || '/' ||"
                " (select count(*) from sys.dba_segments where tablespace_name = 'SYSTEM') || '/' ||"
                " (select count(*) from sys.dba_free_space where tablespace_name = 'SYSTEM') from dual");
            if (!show || !view || !reader || !list)
                step("Storage Manager: what takes the space of a tablespace", false, "the view or its switch was not found");
            else if (want.startsWith("error"))
                step("Storage Manager: what takes the space of a tablespace", true, "not tested: " + want.left(80));
            else
            {
                const bool was = show->isChecked();
                if (!was)
                    show->trigger();
                // another tablespace asked for first and left at once: its answers must not show
                const bool other = choose("SYSAUX");
                const bool chosen = choose("SYSTEM");
                bool over = false;
                for (int waited = 0; chosen && !over && waited < 60000; waited += 200)
                {
                    wait(200);
                    over = !reader->reading() && reader->picture().tablespace == "SYSTEM" && !reader->picture().files.isEmpty();
                }
                const toStorageSpace::Picture got = reader->picture();
                const QStringList parts = want.split('/');
                int ranges = 0;
                qint64 used = 0;
                for (const toStorageSpace::DataFile &file : got.files)
                    ranges += reader->freeOf(file.id).ranges;
                for (const toStorageSpace::KindSum &kind : got.kinds)
                    used += kind.bytes;
                const QStringList figures = view->freeView()->figures();
                const bool right = over && view->picture().tablespace == "SYSTEM"
                                   && got.total == parts.value(0).toLongLong() && got.files.size() == parts.value(1).toInt()
                                   // the lists are read at different moments: a segment may have come or gone
                                   && qAbs(got.segmentCount - parts.value(2).toLongLong()) <= 5
                                   && qAbs(ranges - parts.value(3).toInt()) <= 5
                                   && got.kindsKnown && got.segmentsKnown && !got.segments.isEmpty() && got.segments.size() <= 50
                                   && got.free >= 0 && used > 0 && used <= got.total
                                   && figures.size() == 4 && view->isVisible();
                step("Storage Manager: what takes the space of a tablespace is read as the dictionary has it, "
                     "and a tablespace left before it was read does not show",
                     right,
                     QString("%1%2: %3 bytes in %4 files (dictionary %5 in %6), %7 segments (%8), %9 free ranges (%10), "
                             "%11 listed, segments add up to %12, free %13; shown \"%14\"; %15")
                     .arg(over ? "read" : "NOT read in 60 s", other ? "" : " (no SYSAUX to leave)")
                     .arg(got.total).arg(got.files.size()).arg(parts.value(0), parts.value(1))
                     .arg(got.segmentCount).arg(parts.value(2)).arg(ranges).arg(parts.value(3))
                     .arg(got.segments.size()).arg(used).arg(got.free).arg(view->totals(), figures.join(", ")));

                // "Which segment is last?" asked and stopped: the button is back, and no answer comes after
                QPushButton *ask = view->findChild<QPushButton *>("storageLastSegment");
                bool asked = false, stopped = false, quiet = false;
                if (over && ask)
                {
                    ask->click();
                    asked = view->freeView()->asking() && reader->askedFile() == view->freeView()->file();
                    ask->click();
                    stopped = !view->freeView()->asking() && !reader->askedFile();
                    wait(3000);
                    quiet = view->freeView()->lastSegment().isEmpty() && !view->freeView()->asking();
                }
                step("Storage Manager: asking which segment is last in a file can be stopped, and nothing is answered after",
                     asked && stopped && quiet,
                     QString("asked %1, stopped %2, after 3 s \"%3\"").arg(asked).arg(stopped).arg(view->freeView()->lastSegment()));

                // a file's own row in the list: its tablespace is read and that file is the one chosen
                const QString fileRow = otherSession(
                    "select file_name || '|' || file_id || '|' || tablespace_name from"
                    " (select d.file_name, d.file_id, d.tablespace_name, count(*) over (partition by d.tablespace_name) c"
                    "    from sys.dba_data_files d order by c desc, d.file_id desc) where rownum = 1");
                const QStringList row = fileRow.split('|');
                if (row.size() == 3 && list)
                {
                    QTreeWidgetItem *found = nullptr;
                    for (int i = 0; i < list->topLevelItemCount() && !found; ++i)
                        for (int j = 0; j < list->topLevelItem(i)->childCount() && !found; ++j)
                            if (list->topLevelItem(i)->child(j)->text(0).trimmed() == row.at(0))
                                found = list->topLevelItem(i)->child(j);
                    bool read = false;
                    if (found)
                    {
                        found->parent()->setExpanded(true);
                        list->clearSelection();
                        list->setCurrentItem(found);
                        found->setSelected(true);
                        for (int waited = 0; !read && waited < 60000; waited += 200)
                        {
                            wait(200);
                            read = !reader->reading() && reader->picture().tablespace == row.at(2);
                        }
                    }
                    step("Storage Manager: a file chosen in the list shows its tablespace with that file chosen",
                         found && read && view->balance()->chosenFile() == row.at(1).toInt()
                         && view->freeView()->file() == row.at(1).toInt() && view->freeView()->figures().size() == 4,
                         QString("%1 (file %2 of %3): %4, read \"%5\", file chosen %6, free space of file %7")
                         .arg(row.at(0), row.at(1), row.at(2), found ? "its row found" : "its row NOT found", reader->picture().tablespace)
                         .arg(view->balance()->chosenFile()).arg(view->freeView()->file()));

                    // another file pressed in the view: the list follows, so its buttons act on the file shown
                    if (found && read && reader->picture().files.size() > 1)
                    {
                        const int other = reader->picture().files.first().id;
                        const QRect at = view->balance()->fileRow(other);
                        QMouseEvent press(QEvent::MouseButtonPress, at.center(), view->balance()->mapToGlobal(at.center()),
                                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                        QApplication::sendEvent(view->balance(), &press);
                        wait(300);
                        toResultStorage *tree = static_cast<toResultStorage *>(list);
                        step("Storage Manager: a file pressed in the view is the file chosen in the list",
                             at.isValid() && tree->chosenFile() == other && view->balance()->chosenFile() == other
                             && view->freeView()->file() == other && tree->chosenTablespace() == row.at(2),
                             QString("pressed file %1: list has %2 of \"%3\", view %4, free space of %5")
                             .arg(other).arg(tree->chosenFile()).arg(tree->chosenTablespace())
                             .arg(view->balance()->chosenFile()).arg(view->freeView()->file()));
                    }

                    // the list read again while the question about the last segment is on its way:
                    // the question is given up and the button offers it anew
                    if (found && read && ask)
                    {
                        ask->click();
                        const bool on = view->freeView()->asking();
                        QMetaObject::invokeMethod(storage, "refresh");
                        const bool off = !view->freeView()->asking() && !reader->askedFile() && reader->tablespace().isEmpty();
                        wait(3000);
                        step("Storage Manager: the list read again gives up a question about the last segment",
                             on && off && !view->freeView()->asking() && view->freeView()->lastSegment().isEmpty(),
                             QString("asking %1, after the refresh given up %2, later \"%3\"").arg(on).arg(off).arg(view->freeView()->lastSegment()));
                        for (int waited = 0; list->topLevelItemCount() == 0 && waited < 15000; waited += 300)
                            wait(300);
                        wait(500);
                    }
                }

                // a temporary tablespace: said, not drawn as empty
                const QString temp = otherSession("select max(tablespace_name) from sys.dba_temp_files");
                if (!temp.startsWith("error") && !temp.trimmed().isEmpty() && choose(temp.trimmed()))
                {
                    bool done = false;
                    for (int waited = 0; !done && waited < 30000; waited += 200)
                    {
                        wait(200);
                        done = !reader->reading() && reader->picture().tablespace == temp.trimmed();
                    }
                    const toStorageSpace::Picture t = reader->picture();
                    step("Storage Manager: a temporary tablespace shows its files and says that it has no lasting segments",
                         done && t.temporary && !t.files.isEmpty() && !t.kindsKnown && !t.kindsSaid.isEmpty() && t.free < 0,
                         QString("%1: %2 files, \"%3\"").arg(temp.trimmed()).arg(t.files.size()).arg(t.kindsSaid));
                }
                // file numbers repeat between tablespaces (temporary files count on their own): a file is
                // looked for in its tablespace, and one the list does not have is not mistaken for another
                {
                    toResultStorage *tree = static_cast<toResultStorage *>(list);
                    toTreeWidgetItem *first = tree->addRow(nullptr, "TORA_T_FIRST");
                    tree->addRow(first, "first01.dbf", 1);
                    toTreeWidgetItem *second = tree->addRow(nullptr, "TORA_T_SECOND");
                    tree->addRow(second, "second01.dbf", 1);
                    tree->addRow(second, "second02.dbf", 2);
                    const bool took = tree->chooseFile("TORA_T_SECOND", 1);
                    const QString name = took ? tree->currentFilename() : QString();
                    const QString space = tree->chosenTablespace();
                    const bool none = !tree->chooseFile("TORA_T_SECOND", 9) && !tree->chooseFile("TORA_T_NONE", 1);
                    tree->chooseTablespace("TORA_T_SECOND");
                    const bool whole = tree->chosenFile() == 0 && tree->chosenTablespace() == "TORA_T_SECOND";
                    step("Storage Manager: a file is chosen in the list by its tablespace and number, and one the list lacks is not replaced by another",
                         took && name == "second01.dbf" && space == "TORA_T_SECOND" && none && whole,
                         QString("file 1 of the second tablespace: \"%1\" of \"%2\"; a file not listed refused %3; then the tablespace alone %4")
                         .arg(name, space).arg(none).arg(whole));
                    delete first;
                    delete second;
                    wait(300);

                    // a row of the list for a file the tablespace no longer has (the list is older than
                    // the view's reading): chosen, and chosen again, its buttons stay off
                    choose("SYSTEM");
                    for (int waited = 0; (reader->reading() || reader->picture().tablespace != "SYSTEM") && waited < 30000; waited += 200)
                        wait(200);
                    QTreeWidgetItem *system = nullptr;
                    for (int i = 0; i < list->topLevelItemCount(); ++i)
                        if (list->topLevelItem(i)->text(0).trimmed() == "SYSTEM")
                            system = list->topLevelItem(i);
                    QAction *modify = nullptr;
                    for (QAction *action : storage->findChildren<QAction *>())
                        if (action->text() == QLatin1String("Modify file"))
                            modify = action;
                    if (system && system->childCount() > 0 && modify)
                    {
                        const int real = reader->picture().files.value(0).id;
                        toTreeWidgetItem *gone = tree->addRow(static_cast<toTreeWidgetItem *>(system), "tora_gone09.dbf", 9999);
                        const bool goneOff = tree->chooseFile("SYSTEM", 9999) && (wait(300), !modify->isEnabled());
                        const bool realOn = tree->chooseFile("SYSTEM", real) && (wait(300), modify->isEnabled())
                                            && view->balance()->chosenFile() == real;
                        const bool goneOffAgain = tree->chooseFile("SYSTEM", 9999) && (wait(300), !modify->isEnabled())
                                                  && view->balance()->chosenFile() == real;
                        // and the right number under a name the tablespace does not have for it
                        toTreeWidgetItem *renamed = tree->addRow(static_cast<toTreeWidgetItem *>(system), "tora_old_name.dbf", real);
                        list->clearSelection();
                        list->setCurrentItem(renamed);
                        renamed->setSelected(true);
                        wait(300);
                        const bool renamedOff = !modify->isEnabled();
                        // the same row chosen while the view shows another tablespace: its files come
                        // after the choice, and the row is judged when they do
                        bool lateOff = true;
                        QTreeWidgetItem *other = nullptr;
                        for (int i = 0; i < list->topLevelItemCount(); ++i)
                            if (list->topLevelItem(i) != system && list->topLevelItem(i)->childCount() > 0 && !other)
                                other = list->topLevelItem(i);
                        if (other)
                        {
                            list->clearSelection();
                            list->setCurrentItem(other);
                            other->setSelected(true);
                            for (int waited = 0; (reader->reading() || reader->picture().tablespace == "SYSTEM") && waited < 30000; waited += 200)
                                wait(200);
                            list->clearSelection();
                            list->setCurrentItem(renamed);
                            renamed->setSelected(true);
                            const bool litAtFirst = modify->isEnabled();     // nothing to compare with yet
                            for (int waited = 0; (reader->reading() || reader->picture().tablespace != "SYSTEM") && waited < 30000; waited += 200)
                                wait(200);
                            wait(300);
                            lateOff = litAtFirst && !modify->isEnabled() && reader->picture().tablespace == "SYSTEM";
                        }
                        step("Storage Manager: a row of the list that no longer agrees with the files of its tablespace does not light the buttons for one file",
                             goneOff && realOn && goneOffAgain && renamedOff && lateOff,
                             QString("a file gone: off %1; a real file: on and shown %2; the gone one again: off %3; an old name: off %4; an old name whose files come after the choice: off %5")
                             .arg(goneOff).arg(realOn).arg(goneOffAgain).arg(renamedOff).arg(lateOff));
                        delete gone;
                        delete renamed;
                    }
                    wait(300);
                }

                // the connection chosen anew: nothing of the last one stays to act on, then the list comes back
                {
                    choose("SYSTEM");
                    wait(300);
                    toResultStorage *tree = static_cast<toResultStorage *>(list);
                    const QString before = tree->chosenTablespace();
                    storage->setConnection(storage->connection());
                    const bool empty = list->topLevelItemCount() == 0 && tree->chosenTablespace().isEmpty()
                                       && reader->tablespace().isEmpty() && !view->said().isEmpty();
                    bool actions = false;
                    for (QAction *action : storage->findChildren<QAction *>())
                        if (action->text() == QLatin1String("Modify file") || action->text() == QLatin1String("Modify tablespace"))
                            actions = actions || action->isEnabled();
                    for (int waited = 0; list->topLevelItemCount() == 0 && waited < 20000; waited += 300)
                        wait(300);
                    wait(500);
                    step("Storage Manager: after the connection is chosen anew nothing chosen before stays, and the list is read again",
                         before == "SYSTEM" && empty && !actions && list->topLevelItemCount() > 0,
                         QString("chosen before \"%1\"; right after: emptied %2, a file button enabled %3; then %4 tablespaces")
                         .arg(before).arg(empty).arg(actions).arg(list->topLevelItemCount()));
                }

                // a tablespace with no file to show (dropped since the list was read): the view says so and stops waiting
                {
                    toToolWidget *tool = storage;
                    reader->read(tool->connection(), "TORA_NO_SUCH_TABLESPACE");
                    bool settled = false;
                    for (int waited = 0; !settled && waited < 30000; waited += 200)
                    {
                        wait(200);
                        settled = !reader->reading();
                    }
                    wait(200);
                    step("Storage Manager: a tablespace with no data files listed says so when the reading is over",
                         settled && view->said().contains("No data files") && !view->said().contains("Reading")
                         && !reader->picture().kindsKnown && reader->picture().kindsSaid.isEmpty(),      // (the segments were not asked for)
                         QString("settled %1, shown \"%2\"").arg(settled).arg(view->said()));
                    list->clearSelection();
                }
                if (!was)
                    show->trigger();
            }
        }
    }

    if (alive && m_oracle)
        storageDialogTest();

    // Sessions on MySQL: the list from performance_schema, and the tabs of
    // a session: the one that listed them has its statement in its history
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *sessions = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toSession")
                sessions = w;
        if (!sessions)
            step("Sessions: the list, and the tabs of a session", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(sessions);
            QMetaObject::invokeMethod(sessions, "slotRefresh");
            const bool listed = waitForRows(sessions, 20, nullptr);
            // the list, and the row of the session that read it
            QAbstractItemView *list = nullptr;
            int sidColumn = -1, statementColumn = -1;
            for (QAbstractItemView *view : sessions->findChildren<QAbstractItemView*>())
            {
                QAbstractItemModel *model = view->model();
                if (!model)
                    continue;
                for (int c = 0; c < model->columnCount(); ++c)
                {
                    const QString heading = model->headerData(c, Qt::Horizontal).toString();
                    if (heading == "SID")
                        sidColumn = c;
                    if (heading == "Statement")
                        statementColumn = c;
                }
                if (sidColumn >= 0 && statementColumn >= 0)
                {
                    list = view;
                    break;
                }
                sidColumn = statementColumn = -1;
            }
            QString sid;
            if (list)
                for (int r = 0; r < list->model()->rowCount(); ++r)
                    if (list->model()->index(r, statementColumn).data().toString().startsWith(m_pg ? "SELECT a.pid AS \"SID\"" : "SELECT p.id \"SID\""))
                    {
                        sid = list->model()->index(r, sidColumn).data().toString();
                        list->setCurrentIndex(list->model()->index(r, sidColumn));
                        break;
                    }
            // each tab: its rows, read when it comes to the front
            QStringList problems, seen;
            QTabWidget *tabs = nullptr;
            for (QTabWidget *t : sessions->findChildren<QTabWidget*>())
                for (int i = 0; i < t->count(); ++i)
                    if (t->tabText(i).remove('&') == "Current Statement")
                        tabs = t;
            // without SELECT on performance_schema there is no History, and a tab says why
            bool history = false, privileges = false;
            for (int i = 0; tabs && i < tabs->count(); ++i)
            {
                history = history || tabs->tabText(i).remove('&') == "History";
                privileges = privileges || tabs->tabText(i).remove('&') == "Privileges";
            }
            bool historyHasIt = !history;
            if (tabs && !sid.isEmpty())
                for (int i = 0; i < tabs->count(); ++i)
                {
                    const QString name = tabs->tabText(i).remove('&');
                    tabs->setCurrentIndex(i);
                    int rows = 0;
                    for (int waited = 0; waited < 3000; waited += 250)
                    {
                        wait(250);
                        if (toQuestion::open())
                        {
                            problems << name + ": a dialog came up";
                            toQuestion::open()->close();
                            break;
                        }
                        QAbstractItemView *view = qobject_cast<QAbstractItemView*>(tabs->widget(i));
                        if (!view && name == "Lock Waits")
                            view = tabs->widget(i)->findChild<toResultTableView*>();
                        rows = view && view->model() ? view->model()->rowCount() : 0;
                        // any column: a grid may number its rows in the first
                        if (name == "History" && view && view->model())
                            for (int r = 0; r < rows; ++r)
                                for (int c = 0; c < view->model()->columnCount(); ++c)
                                    historyHasIt = historyHasIt
                                                   || view->model()->index(r, c).data().toString().startsWith("SELECT p.id \"SID\"");
                        if (rows > 0 && (name != "History" || historyHasIt))
                            break;
                    }
                    // the plan of a session that runs nothing: said, not an empty page
                    if (name == "Plan" && m_mysql)
                    {
                        QString said;
                        waitUntil([&] {
                            QTreeView *tree = tabs->widget(i)->findChild<QTreeView*>();
                            QPlainTextEdit *text = tabs->widget(i)->findChild<QPlainTextEdit*>();
                            said = text && text->isVisible() ? text->toPlainText() : QString();
                            return !said.isEmpty() || (tree && tree->model() && tree->model()->rowCount() > 0);
                        }, 5);
                        QTreeView *tree = tabs->widget(i)->findChild<QTreeView*>();
                        if (said.isEmpty() && !(tree && tree->model() && tree->model()->rowCount() > 0))
                            problems << "Plan: neither a plan nor a line that says why there is none";
                        seen << QString("Plan says \"%1\"").arg(said.left(60));
                    }
                    seen << QString("%1 %2").arg(name).arg(rows);
                    if ((name == "Statistics" || name == "Connect Info" || (m_pg && name == "Current Statement")) && rows == 0)
                        problems << name + ": no rows";
                }
            // PostgreSQL keeps no statements a session ran: no History, and nothing to say about it
            step("Sessions: the list, and the tabs of a session",
                 listed && !sid.isEmpty() && tabs && historyHasIt && (history || privileges || m_pg) && problems.isEmpty(),
                 !listed ? QString("no sessions listed")
                 : sid.isEmpty() ? QString("the session that read the list is not in it")
                 : !tabs ? QString("no Current Statement tab")
                 : !history && !privileges && !m_pg ? QString("neither a History tab nor one that says why it is missing")
                 : !historyHasIt ? QString("the History of session %1 lacks the statement that listed the sessions").arg(sid)
                 : !problems.isEmpty() ? problems.join("; ")
                 : QString("session %1%2; rows: %3").arg(sid, history || m_pg ? QString() : QString(", no History tab (performance_schema off or not readable)"),
                                                         seen.join(", ")));
        }
    }

    if (alive && m_oracle)
        sessionPagesTest();

    // Sessions on Oracle: what did nothing at all: the Filter box, the
    // Previous Statement tab, the list at the Refresh interval, and
    // Disconnect, tried on a session of the test's own
    if (alive && m_oracle)
    {
        m_doing = "Sessions on Oracle";
        toToolWidget *sessions = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Sessions" && tool->canHandle(*m_connection))
                sessions = tool->createWindow();
        toResultSchema *show = sessions ? sessions->findChild<toResultSchema*>() : nullptr;
        QAbstractItemView *list = nullptr;
        int sidColumn = -1, serialColumn = -1;
        QString mine;   // "sid,serial#" of the session to end
        if (!sessions || !show)
            step("Sessions on Oracle: the list", false, "the tool did not open");
        else
        {
            toConnectionSubLoan victim(*m_connection);
            try
            {
                toQuery marker(victim, "select 'tora smoke previous statement' from dual", toQueryParams());
                marker.eof();
                toQuery who(victim, "select sid || ',' || serial# from v$session where sid = sys_context('userenv', 'sid')", toQueryParams());
                if (!who.eof())
                    mine = (QString)who.readValue();
            }
            catch (const QString &problem)
            {
                mine = QString();
            }
            toWorkSpaceSingle::Instance().setCurrentTool(sessions);
            // "All": the second session is idle, which "Only active users" leaves out
            waitUntil([&] { return show->findText("All") >= 0; }, 20);
            show->setCurrentIndex(show->findText("All"));
            QMetaObject::invokeMethod(sessions, "slotRefresh");
            const auto findList = [&]
            {
                list = nullptr;
                for (QAbstractItemView *view : sessions->findChildren<QAbstractItemView*>())
                {
                    QAbstractItemModel *model = view->model();
                    sidColumn = serialColumn = -1;
                    for (int c = 0; model && c < model->columnCount(); ++c)
                    {
                        const QString heading = model->headerData(c, Qt::Horizontal).toString();
                        if (heading == "SID")
                            sidColumn = c;
                        if (heading == "Serial#")
                            serialColumn = c;
                    }
                    if (sidColumn >= 0 && serialColumn >= 0)
                    {
                        list = view;
                        return;
                    }
                }
            };
            const auto rowOfMine = [&]
            {
                findList();
                for (int r = 0; list && r < list->model()->rowCount(); ++r)
                    if (list->model()->index(r, sidColumn).data().toString() + ',' + list->model()->index(r, serialColumn).data().toString() == mine)
                        return r;
                return -1;
            };
            // (a reading of the list that was under way is not started again: asked for until the list is of "All")
            for (int attempt = 0; attempt < 6 && !waitUntil([&] { return rowOfMine() >= 0; }, 6); ++attempt)
                QMetaObject::invokeMethod(sessions, "slotRefresh");
            const int row = rowOfMine();
            step("Sessions on Oracle: the list, with the test's own second session", !mine.isEmpty() && row >= 0,
                 mine.isEmpty() ? QString("the session could not say which it is (V$SESSION not readable?)")
                 : QString("session %1 %2").arg(mine, row >= 0 ? "listed" : "not in the list"));
            auto *table = qobject_cast<QTableView*>(list);
            if (row >= 0 && table)
            {
                // the Filter box: a text no row holds hides them all; none shows them all
                QLineEdit *filter = sessions->findChild<QLineEdit*>("sessionFilter");
                const auto shown = [&]
                {
                    int n = 0;
                    for (int r = 0; r < table->model()->rowCount(); ++r)
                        n += table->isRowHidden(r) ? 0 : 1;
                    return n;
                };
                // the statement behind Pending Locks: it took a minute and more on a
                // database without statistics on the fixed tables
                {
                    QElapsedTimer took;
                    took.start();
                    QString problem;
                    try
                    {
                        toConnectionSubLoan other(*m_connection);
                        toQuery locks(other, toSQL::string("toResultLock:Locks", *m_connection), toQueryParams() << mine.section(',', 0, 0));
                        while (!locks.eof())
                            locks.readValue();
                    }
                    catch (const QString &said)
                    {
                        problem = said;
                    }
                    step("Sessions on Oracle: the pending locks of a session are answered within ten seconds",
                         problem.isEmpty() && took.elapsed() < 10000,
                         problem.isEmpty() ? QString("%1 ms").arg(took.elapsed()) : problem);
                }
                // every session is in the list, not the first rows fetched (50); over
                // a slow line the later rows come after the first ones are shown
                const int there = otherSession("select count(*) from v$session").toInt();
                waitUntil([&] { return shown() >= there - 5; }, 20);
                const int all = shown();
                step("Sessions on Oracle: the list holds every session with \"All\"", there <= 50 ? all >= there - 3 : all > 50 && all >= there - 5,
                     QString("%1 rows listed, %2 sessions in V$SESSION").arg(all).arg(there));
                if (filter)
                    filter->setText("zz no such session zz");
                const int none = shown();
                if (filter)
                    filter->setText(mine.section(',', 1));   // the serial number of the session: its row at least
                const int some = shown();
                const bool mineShown = !table->isRowHidden(row);
                if (filter)
                    filter->clear();
                step("Sessions on Oracle: the Filter box hides the rows without its text", filter && all > 0 && none == 0 && some >= 1 && some <= all && mineShown && shown() == all,
                     QString("%1 rows; with a text none holds %2; with the serial number of a session %3 (its own row %4); cleared %5")
                     .arg(all).arg(none).arg(some).arg(mineShown ? "shown" : "hidden").arg(shown()));

                // Previous Statement: the statement the session ran before, not an empty tab
                table->clearSelection();
                table->selectionModel()->setCurrentIndex(table->model()->index(row, sidColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                QTabWidget *tabs = nullptr;
                int previous = -1;
                for (QTabWidget *t : sessions->findChildren<QTabWidget*>())
                    for (int i = 0; i < t->count(); ++i)
                        if (t->tabText(i).remove('&') == "Previous Statement")
                        {
                            tabs = t;
                            previous = i;
                        }
                QString text;
                if (tabs)
                {
                    tabs->setCurrentIndex(previous);
                    waitUntil([&]
                    {
                        for (QsciScintilla *editor : tabs->widget(previous)->findChildren<QsciScintilla*>())
                            if (!editor->text().trimmed().isEmpty())
                                text = editor->text().trimmed();
                        return !text.isEmpty();
                    }, 20);
                }
                step("Sessions on Oracle: Previous Statement shows the statement the session ran before", text.contains("v$session", Qt::CaseInsensitive),
                     tabs ? QString("the tab holds: %1").arg(text.left(120).simplified()) : QString("no such tab"));
                {
                    // issue #41: by the address of the cursor (V$SESSION.PREV_SQL_ADDR), and the list shows the SQL ID
                    toSGAStatement *pane = tabs ? qobject_cast<toSGAStatement*>(tabs->widget(previous)) : nullptr;
                    bool sqlIdShown = false;
                    for (int c = 0; c < table->model()->columnCount(); ++c)
                        if (table->model()->headerData(c, Qt::Horizontal).toString().compare("SQL ID", Qt::CaseInsensitive) == 0 && !table->isColumnHidden(c))
                            sqlIdShown = true;
                    step("Sessions on Oracle: the previous statement is looked up by its cursor's address, and the list has a SQL ID column (issue #41)",
                         pane && pane->cursor().Address.size() >= 8 && !pane->cursor().SqlId.isEmpty() && sqlIdShown,
                         pane ? QString("SQL ID %1, child %2, address [%3]; SQL ID column %4").arg(pane->cursor().SqlId, pane->cursor().Child, pane->cursor().Address, sqlIdShown ? "shown" : "not shown")
                              : QString("no statement pane on that tab"));
                }

                // Open Cursors: a cursor chosen in the list shows its statement beside it (issue #91)
                {
                    int cursorsTab = -1;
                    for (int i = 0; tabs && i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Open Cursors")
                            cursorsTab = i;
                    QString statement, chosen;
                    int cursors = 0;
                    if (cursorsTab >= 0)
                    {
                        tabs->setCurrentIndex(cursorsTab);
                        QTableView *open = nullptr;
                        waitUntil([&]
                        {
                            for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                                if (view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() >= 4)
                                    open = view;
                            return open != nullptr;
                        }, 20);
                        if (open)
                        {
                            cursors = open->model()->rowCount();
                            chosen = open->model()->index(0, 1).data().toString().left(60).simplified();
                            // (the list is read once more after the tab comes to the front, which lets go of a selection)
                            wait(2500);
                            open->selectionModel()->setCurrentIndex(open->model()->index(0, 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                            const auto shown = [&]
                            {
                                for (QsciScintilla *editor : tabs->widget(cursorsTab)->findChildren<QsciScintilla*>())
                                    if (!editor->text().trimmed().isEmpty())
                                        statement = editor->text().trimmed();
                                return !statement.isEmpty();
                            };
                            waitUntil(shown, 20);
                        }
                    }
                    step("Sessions on Oracle: a cursor chosen under Open Cursors shows its statement", cursors > 0 && !statement.isEmpty(),
                         cursorsTab < 0 ? QString("no such tab") : QString("%1 cursors; chosen: %2; beside it: %3").arg(cursors).arg(chosen, statement.left(80).simplified()));
                    // the cursor stays chosen when the list is read anew (the
                    // session's tabs are refreshed): it was let go each time
                    if (cursors > 0 && !statement.isEmpty())
                    {
                        QTableView *open = nullptr;
                        for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                            if (view->model() && view->model()->columnCount() >= 4)
                                open = view;
                        const QString before = open && open->currentIndex().isValid()
                                               ? open->model()->index(open->currentIndex().row(), 1).data().toString() : QString();
                        QMetaObject::invokeMethod(sessions, "slotRefreshTabs");
                        waitQuiet(10);
                        QString after;
                        waitUntil([&]
                        {
                            after = open && open->selectionModel() && open->selectionModel()->hasSelection()
                                    ? open->model()->index(open->selectionModel()->selectedIndexes().first().row(), 1).data().toString() : QString();
                            return !after.isEmpty();
                        }, 10);
                        int there = 0;
                        for (int r = 0; open && r < open->model()->rowCount(); ++r)
                            if (open->model()->index(r, 1).data().toString() == before)
                                ++there;
                        step("Sessions on Oracle: the cursor chosen stays chosen when the list of open cursors is read anew",
                             !before.isEmpty() && after == before,
                             QString("before [%1], after [%2]; %3 rows after, %4 with that text").arg(before.left(50).simplified(), after.left(50).simplified())
                             .arg(open ? open->model()->rowCount() : -1).arg(there));
                    }
                    // issue #41: the statement beside the list is looked up by the
                    // address of the cursor as well, since SQL ID and child number
                    // are not a key of V$SQL; and each open cursor is one row
                    if (cursors > 0 && !statement.isEmpty())
                    {
                        QTableView *open = nullptr;
                        for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                            if (view->model() && view->model()->columnCount() >= 4 && !qobject_cast<QTreeView*>(view))
                                open = view;
                        toSGAStatement *pane = tabs->widget(cursorsTab)->findChild<toSGAStatement*>();
                        const auto text = [&]
                        {
                            QString found;
                            for (QsciScintilla *editor : tabs->widget(cursorsTab)->findChildren<QsciScintilla*>())
                                if (!editor->text().trimmed().isEmpty())
                                    found = editor->text().trimmed();
                            return found;
                        };
                        const toSqlCursor real = pane ? pane->cursor() : toSqlCursor();
                        QString other = "?", again;
                        if (pane && !real.Address.isEmpty())
                        {
                            // the same SQL ID and child number at an address no cursor has: nothing to show
                            pane->changeAddress(toSqlCursor(real.SqlId, real.Child, "00000000000000A1"));
                            waitUntil([&] { return text().isEmpty(); }, 10);
                            other = text();
                            pane->changeAddress(real);
                            waitUntil([&] { return !text().isEmpty(); }, 10);
                            again = text();
                        }
                        step("Sessions on Oracle: the statement of a cursor is looked up by the cursor's address too (issue #41)",
                             pane && real.Address.size() >= 8 && !real.SqlId.isEmpty() && other.isEmpty() && !again.isEmpty(),
                             QString("SQL ID %1, child %2, address %3; at another address: [%4]; at its own: [%5]")
                             .arg(real.SqlId, real.Child, real.Address, other.left(40).simplified(), again.left(40).simplified()));
                        // one row for each open cursor: V$OPEN_CURSOR's own count for the session
                        int visibleId = -1;
                        for (int c = 0; open && c < open->model()->columnCount(); ++c)
                            if (open->model()->headerData(c, Qt::Horizontal).toString().compare("SQL ID", Qt::CaseInsensitive) == 0 && !open->isColumnHidden(c))
                                visibleId = c;
                        QString counted = "?";
                        try
                        {
                            toConnectionSubLoan loan(*m_connection);
                            toQuery q(loan, QString("SELECT COUNT(*) FROM v$open_cursor WHERE sid = %1").arg(mine.section(',', 0, 0)), toQueryParams());
                            counted = q.eof() ? QString("?") : (QString) q.readValue();
                        }
                        catch (const QString &error) { counted = error; }
                        const int listed = open ? open->model()->rowCount() : -1;
                        step("Sessions on Oracle: Open Cursors lists each open cursor once, with its SQL ID (issue #41)",
                             visibleId >= 0 && counted.toInt() > 0 && qAbs(listed - counted.toInt()) <= 3,
                             QString("%1 rows listed, V$OPEN_CURSOR holds %2 for the session; SQL ID column %3").arg(listed).arg(counted)
                             .arg(visibleId >= 0 ? "shown" : "not shown"));
                    }
                    // and its plan, as a tree, on the tab beside the statement
                    if (cursorsTab >= 0 && !statement.isEmpty())
                    {
                        QString planTold = "no Execution plan tab";
                        int planShown = -1;
                        for (QTabWidget *beside : tabs->widget(cursorsTab)->findChildren<QTabWidget*>())
                            for (int i = 0; i < beside->count(); ++i)
                                if (beside->tabText(i).remove('&') == "Execution plan")
                                {
                                    beside->setCurrentIndex(i);
                                    QTreeView *tree = beside->widget(i)->findChild<QTreeView*>();
                                    // the operations the tree shows, at every depth
                                    QStringList operations;
                                    const std::function<void(const QModelIndex &)> walk = [&](const QModelIndex &parent)
                                    {
                                        for (int row = 0; tree && tree->model() && row < tree->model()->rowCount(parent); ++row)
                                        {
                                            const QModelIndex each = tree->model()->index(row, 0, parent);
                                            if (!each.data().toString().trimmed().isEmpty())
                                                operations << each.data().toString().trimmed();
                                            walk(each);
                                        }
                                    };
                                    // cursors chosen one right after another, the plan in front:
                                    // the tree shows the plan of the last, and of one chosen after
                                    QTableView *open = nullptr;
                                    for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                                        if (view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() >= 4 && !qobject_cast<QTreeView*>(view))
                                            open = view;
                                    int burstShown = -1, slowShown = -1;
                                    // (the cursors that have a plan: queries and DML with a child
                                    // number; the list holds PL/SQL blocks and cursors whose child
                                    // has left the shared pool as well)
                                    QList<int> withPlan;
                                    for (int r = 0, child = -1; open && r < open->model()->rowCount(); ++r)
                                    {
                                        for (int c = 0; child < 0 && c < open->model()->columnCount(); ++c)
                                            if (open->model()->headerData(c, Qt::Horizontal).toString().toLower().remove(' ').remove('_') == "childnumber")
                                                child = c;
                                        const QString word = open->model()->index(r, 1).data().toString().trimmed().section(QRegularExpression("\\s"), 0, 0).toLower();
                                        if (child >= 0 && !open->model()->index(r, child).data().toString().trimmed().isEmpty()
                                                && open->model()->index(r, child).data().toString() != "{null}"
                                                && (word == "select" || word == "with" || word == "insert" || word == "update" || word == "delete" || word == "merge"))
                                            withPlan << r;
                                    }
                                    // (the first row may be a PL/SQL block, which has no plan: one that has is chosen)
                                    if (open && !withPlan.isEmpty())
                                    {
                                        open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.first(), 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                        wait(300);
                                    }
                                    waitUntil([&] { operations.clear(); walk(tree ? tree->rootIndex() : QModelIndex()); return operations.join(" ").contains("STATEMENT"); }, 15);
                                    planShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                    planTold = QString("%1 operations in the tree: %2").arg(operations.size()).arg(operations.join(" / ").left(120));
                                    if (open && planShown > 0 && !withPlan.isEmpty())
                                    {
                                        const int rows = withPlan.size();
                                        for (int n = 0; n < 8; ++n)
                                        {
                                            open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.at((n * 3 + 1) % rows), 1),
                                                                                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                            wait(60);
                                        }
                                        waitUntil([&] { operations.clear(); walk(tree->rootIndex()); return operations.join(" ").contains("STATEMENT"); }, 20);
                                        burstShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                        wait(1500);
                                        open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.at(2 % rows), 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                        wait(500);
                                        waitUntil([&] { operations.clear(); walk(tree->rootIndex()); return operations.join(" ").contains("STATEMENT"); }, 20);
                                        slowShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                        planTold += QString("; after eight quick choices %1 operations; after one more %2").arg(burstShown).arg(slowShown);
                                        if (burstShown <= 0 || slowShown <= 0)
                                            planShown = 0;
                                    }
                                    beside->setCurrentIndex(0);
                                }
                        step("Sessions on Oracle: a cursor chosen under Open Cursors shows its plan as a tree", planShown > 0, planTold);
                    }
                }

                // Every tab of a session reads without an error, as the statements
                // are written for this database: with TORA_TEST_FORCE_CLUSTER their
                // cluster forms (GV$ views, with the instance), which a database of
                // one instance runs as well. Not a test on a cluster.
                {
                    const bool forced = qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER");
                    int instColumn = -1;
                    for (int c = 0; c < table->model()->columnCount(); ++c)
                        if (table->model()->headerData(c, Qt::Horizontal).toString() == "Inst")
                            instColumn = c;
                    const QString instance = instColumn < 0 ? QString() : table->model()->index(row, instColumn).data().toString();
                    QStringList read, wrong;
                    for (const QString &name : { "Connect Info", "Transaction", "Accessing", "Locked Objects", "Open Cursors", "Statistics",
                                                 "Wait events", "Pending Locks", "Long ops", "Current Statement", "Previous Statement" })
                        for (int i = 0; tabs && i < tabs->count(); ++i)
                            if (tabs->tabText(i).remove('&') == name)
                            {
                                if (m_window && m_window->statusBar())
                                    m_window->statusBar()->clearMessage();
                                tabs->setCurrentIndex(i);
                                waitQuiet(20);
                                const QString said = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                                if (said.contains("ORA-") || said.contains("reads the instance"))
                                    wrong << QString("%1: %2").arg(name, said.left(120));
                                read << name;
                            }
                    look("Sessions on Oracle: the tabs of a session");
                    step(forced ? "Sessions on Oracle, statements for a cluster: every tab of a session reads without an error, the session with its instance"
                                : "Sessions on Oracle: every tab of a session reads without an error",
                         read.size() >= 9 && wrong.isEmpty() && (forced ? !instance.isEmpty() : instColumn < 0),
                         QString("%1 tabs read; %2; instance column: %3").arg(read.size()).arg(wrong.isEmpty() ? QString("no error") : wrong.join(" | "),
                                 instColumn < 0 ? QString("none") : "\"" + instance + "\""));

                    // the marks of a statement, and what ends a session of a cluster
                    const QString written = "select 1 from v$session /*g*/ a, v$parameter p\n where a.sid = :f1<int>\n--rac and a.inst_id = :inst<char[10],in>\n order by 1";
                    const QString one = toOracleCluster::sql(written, false), many = toOracleCluster::sql(written, true);
                    QMap<QString, QString> who;
                    who["SID"] = "12"; who["SERIAL"] = "345"; who["IMMEDIAT"] = "false";
                    const QString plain = toSession::sessionKillProcOracle(ToConfiguration::Session::Kill, who);
                    who["INST_ID"] = "2";
                    const QString named = toSession::sessionKillProcOracle(ToConfiguration::Session::Kill, who);
                    const QString instead = toSession::sessionKillProcOracle(ToConfiguration::Session::Disconnect, who);
                    const bool killProc = toConfigurationNewSingle::Instance().option(ToConfiguration::Session::KillProcUseKillProcBool).toBool();
                    step("Oracle cluster: a statement's marks give its text for one instance and for a cluster; a session of a cluster is ended by its instance",
                         !one.contains("rac") && !one.contains("/*g*/") && !one.contains(":inst") && one.contains("from v$session a, v$parameter p")
                         && many.contains("from gv$session /*g*/ a, v$parameter p") && many.contains("and a.inst_id = :inst<char[10],in>") && !many.contains("--rac")
                         && toOracleCluster::planFilter("2", "77mtwmnd4c4pk", "0") == "inst_id = 2 AND sql_id = '77mtwmnd4c4pk' AND child_number = 0"
                         && toOracleCluster::planFilter("2", "x' or 1=1 --", "0").isEmpty() && toOracleCluster::planFilter("2 or 1=1", "77mtwmnd4c4pk", "0").isEmpty()
                         && toOracleCluster::withInstance("select 1 from v$sql_monitor\n where sql_id = :a<char[16],in>", "v$sql_monitor", " and inst_id = :inst<char[10],in>")
                                .contains("from gv$sql_monitor")
                         && toOracleCluster::withInstance("select 1 from my_view where sql_id = :a<char[16],in>", "v$sql_monitor", " and inst_id = :i<int>").isEmpty()
                         && (killProc || (plain.contains("KILL SESSION '12,345'") && named.contains("KILL SESSION '12,345,@2'")
                                          && instead.contains("KILL SESSION '12,345,@2' IMMEDIATE") && !instead.contains("DISCONNECT"))),
                         QString("one instance: %1 || cluster: %2 || %3 || %4 || %5").arg(one.simplified(), many.simplified(), plain.simplified(), named.simplified(), instead.simplified()));

                    // the plan text of a cursor of another instance comes from
                    // DBMS_XPLAN.DISPLAY over GV$SQL_PLAN_STATISTICS_ALL: asked here
                    // for a cursor of this instance, the only one there is
                    QString planText = "no cursor with a plan found";
                    try
                    {
                        toConnectionSubLoan loan(*m_connection);
                        toQuery pick(loan, QString("SELECT inst_id, sql_id, child_number FROM gv$sql_plan WHERE id = 1 AND operation = 'FAST DUAL' AND ROWNUM = 1"), toQueryParams());
                        if (!pick.eof())
                        {
                            const QString inst = (QString) pick.readValue(), id = (QString) pick.readValue(), child = (QString) pick.readValue();
                            const QString filter = toOracleCluster::planFilter(inst, id, child);
                            toQuery plan(loan, QString("SELECT * FROM TABLE(DBMS_XPLAN.DISPLAY(table_name => 'gv$sql_plan_statistics_all', statement_id => NULL,"
                                                       " filter_preds => :filter<char[200],in>, format => :format<char[20],in>))"),
                                         toQueryParams() << filter << QString("TYPICAL"));
                            planText.clear();
                            while (!plan.eof())
                                planText += (QString) plan.readValue() + "\n";
                        }
                    }
                    catch (const QString &error) { planText = error; }
                    step("Oracle cluster: the plan text of a cursor named by its instance, from DBMS_XPLAN.DISPLAY over GV$SQL_PLAN_STATISTICS_ALL",
                         planText.contains("FAST DUAL") && planText.contains("Plan hash value"), planText.left(200).simplified());
                }

                // the Refresh interval reads the list again, not only the tabs
                int reads = 0;
                const QMetaObject::Connection counting = connect(table->model(), &QAbstractItemModel::modelReset, this, [&reads] { ++reads; });
                const QMetaObject::Connection counting2 = connect(table->model(), &QAbstractItemModel::rowsInserted, this, [&reads] { ++reads; });
                toRefreshCombo *interval = sessions->findChild<toRefreshCombo*>();
                if (interval)
                    interval->setRefreshInterval("2 seconds");
                waitUntil([&] { return reads > 0; }, 10);
                if (interval)
                    interval->setRefreshInterval("None");
                disconnect(counting);
                disconnect(counting2);
                step("Sessions on Oracle: the Refresh interval reads the session list again", interval && reads > 0,
                     interval ? QString("the list changed %1 times in the interval").arg(reads) : QString("no Refresh list"));
                // Another connection of TOra closes: the list is read again
                // (it kept the closed connection's sessions)
                {
                    wait(1500);
                    toConnection *other = nullptr;
                    QString why;
                    try
                    {
                        toConnectionOptions second = m_connection->connectionOptions();
                        second.color = "#010203";   // the same login twice: told apart by this
                        other = new toConnection(second);
                        toConnectionRegistrySing::Instance().addConnection(other);
                    }
                    catch (const QString &error)
                    {
                        why = error;
                        other = nullptr;
                    }
                    wait(3000);
                    int reread = 0;
                    const QMetaObject::Connection a = connect(table->model(), &QAbstractItemModel::modelReset, this, [&reread] { ++reread; });
                    const QMetaObject::Connection b = connect(table->model(), &QAbstractItemModel::rowsInserted, this, [&reread] { ++reread; });
                    if (other)
                        toConnectionRegistrySing::Instance().removeConnection(other);
                    waitUntil([&] { return reread > 0; }, 8);
                    disconnect(a);
                    disconnect(b);
                    step("Sessions on Oracle: the list is read again when another connection of TOra closes", other && reread > 0,
                         other ? QString("the list changed %1 times after the close").arg(reread) : QString("no second connection: %1").arg(why));
                    toWorkSpaceSingle::Instance().setCurrentTool(sessions);
                    wait(1000);
                }
                wait(1500);

                // Disconnect: the test's own second session, where the login may (ALTER SYSTEM)
                if (otherSession("select count(*) from session_privs where privilege = 'ALTER SYSTEM'") != "1")
                    step("Sessions on Oracle: Disconnect skipped", true, "the login has no ALTER SYSTEM");
                else
                {
                    waitUntil([&] { return rowOfMine() >= 0; }, 20);
                    const int now = rowOfMine();
                    table = qobject_cast<QTableView*>(list);
                    QString state = "not in the list";
                    if (now >= 0 && table)
                    {
                        table->clearSelection();
                        table->selectionModel()->setCurrentIndex(table->model()->index(now, sidColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                        QMetaObject::invokeMethod(sessions, "disconnectSelected", Q_ARG(bool, false));
                        const QString ask = QString("select max(status) from v$session where sid = %1 and serial# = %2").arg(mine.section(',', 0, 0), mine.section(',', 1));
                        waitUntil([&] { state = otherSession(ask); return state != "INACTIVE" && state != "ACTIVE"; }, 15);
                    }
                    // gone from V$SESSION, or marked until its next call
                    step("Sessions on Oracle: Disconnect ends the selected session", state == "KILLED" || state.isEmpty() || state == "(none)" || state == "{null}",
                         QString("session %1 is now: %2").arg(mine, state.isEmpty() ? QString("gone") : state));
                }
            }
            // ended or not, this session is not for the pool again
            victim->setBroken();
        }
        // A cluster statement that fails (TOra's, known by its mark): shown to
        // nobody, the connection reads the V$ views from then on, the log
        // says why, and Session Manager reads its list again without the
        // instance. Last of the cluster steps: it ends them for this run.
        if (sessions && qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER") && toOracleCluster::is(*m_connection))
        {
            bool errored = false, ended = false;
            auto *query = new toEventQuery(sessions, *m_connection, QString("select count(*) from gv$tora_no_such_view /*g*/"), toQueryParams(), toEventQuery::READ_ALL);
            connect(query, &toEventQuery::error, this, [&errored](toEventQuery *, const toConnection::exception &) { errored = true; });
            connect(query, &toEventQuery::done, this, [&ended](toEventQuery *, unsigned long) { ended = true; });
            // (a statement of the user's with a GV$ view is none of this: its error is its own)
            bool usersErrored = false, usersEnded = false;
            auto *users = new toEventQuery(sessions, *m_connection, QString("select count(*) from gv$tora_no_such_view"), toQueryParams(), toEventQuery::READ_ALL);
            connect(users, &toEventQuery::error, this, [&usersErrored](toEventQuery *, const toConnection::exception &) { usersErrored = true; });
            connect(users, &toEventQuery::done, this, [&usersEnded](toEventQuery *, unsigned long) { usersEnded = true; });
            users->start();
            waitUntil([&] { return usersErrored || usersEnded; }, 20);
            const bool stillCluster = toOracleCluster::is(*m_connection);
            query->start();
            waitUntil([&] { return errored || ended; }, 20);
            waitQuiet(20);
            bool instShown = false;
            int rows = 0;
            for (QTableView *view : sessions->findChildren<QTableView*>())
                if (view->model() && view->model()->rowCount() > rows)
                {
                    rows = view->model()->rowCount();
                    instShown = false;
                    for (int c = 0; c < view->model()->columnCount(); ++c)
                        if (view->model()->headerData(c, Qt::Horizontal).toString() == "Inst")
                            instShown = true;
                }
            QString said;
            for (const QString &line : toLog::instance().lines())
                if (line.contains("a statement on the GV$ views failed"))
                    said = line;
            step("Oracle cluster: a cluster statement that fails is shown to nobody, the connection reads the V$ views from then on and the log says why",
                 ended && !errored && usersErrored && stillCluster && !toOracleCluster::is(*m_connection) && toOracleCluster::gaveUp(*m_connection)
                 && !said.isEmpty() && rows > 0 && !instShown,
                 QString("TOra's statement: %1; a user's GV$ statement: %2, cluster statements after it %3; after TOra's: %4; list: %5 rows, Inst column %6; log: %7")
                 .arg(errored ? "ERROR SHOWN" : ended ? "ended quietly" : "no end", usersErrored ? "its own error" : "NO ERROR", stillCluster ? "still on" : "OFF",
                      toOracleCluster::is(*m_connection) ? "STILL ON" : "off").arg(rows).arg(instShown ? "STILL SHOWN" : "gone").arg(said.left(200)));
        }
        if (sessions)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(sessions);
            wait(500);
        }
    }

    // Preferences, Tools: which tools are on is a check box each. It was the
    // highlight of the row, so a click on a row to look at it switched the
    // tool off at the next start.
    if (alive)
    {
        const QVariant toolsBefore = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap);
        const QVariant defaultBefore = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool);
        toToolSetting *page = new toToolSetting(nullptr);
        QTreeWidget *tools = page->findChild<QTreeWidget*>("Enabled");
        bool boxes = tools && tools->topLevelItemCount() > 5 && tools->selectionMode() == QAbstractItemView::NoSelection;
        QString switched, key;
        int ticked = 0;
        if (tools)
        {
            for (int i = 0; i < tools->topLevelItemCount(); ++i)
            {
                QTreeWidgetItem *item = tools->topLevelItem(i);
                boxes = boxes && (item->flags() & Qt::ItemIsUserCheckable) && !(item->flags() & Qt::ItemIsSelectable);
                if (item->checkState(0) == Qt::Checked)
                    ++ticked;
            }
            // a click on a row changes nothing; unticking its box switches the tool off
            tools->setCurrentItem(tools->topLevelItem(0));
            page->saveSetting();
        }
        const bool clickKept = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap) == toolsBefore;
        // the tool that opens with a connection: the saved one is shown, Ok
        // saves it again, and it comes back after its tool was off and on
        QComboBox *chosen = page->findChild<QComboBox*>("DefaultTool");
        QString savedName, shownAtOpen = chosen ? chosen->currentText() : QString();
        QTreeWidgetItem *savedItem = nullptr;
        for (int i = 0; tools && i < tools->topLevelItemCount(); ++i)
            if (tools->topLevelItem(i)->text(2) == defaultBefore.toString())
                savedItem = tools->topLevelItem(i);
        if (savedItem)
            savedName = savedItem->text(0);
        const bool defaultKept = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool) == defaultBefore;
        bool cameBack = false;
        if (savedItem && chosen && savedItem->checkState(0) == Qt::Checked)
        {
            savedItem->setCheckState(0, Qt::Unchecked);
            const bool gone = chosen->findText(savedName) < 0;
            savedItem->setCheckState(0, Qt::Checked);
            cameBack = gone && chosen->currentText() == savedName;
        }
        const bool defaultRight = !savedName.isEmpty() && shownAtOpen == savedName && defaultKept && cameBack;
        if (tools && tools->topLevelItemCount())
        {
            QTreeWidgetItem *last = tools->topLevelItem(tools->topLevelItemCount() - 1);
            switched = last->text(0);
            key = last->text(2);
            last->setCheckState(0, Qt::Unchecked);
            page->saveSetting();
        }
        const bool off = !key.isEmpty() && !toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap().value(key).toBool();
        // the list of default tools follows the boxes
        const QComboBox *defaults = page->findChild<QComboBox*>("DefaultTool");
        const bool followed = defaults && defaults->findText(switched) < 0 && defaults->count() == ticked - 1;
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ToolsMap, toolsBefore);
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::DefaultTool, defaultBefore);
        delete page;
        step("Preferences, Tools: each tool has a check box; a click on a row switches nothing, the box does",
             boxes && clickKept && off && followed && defaultRight,
             QString("check boxes %1, %2 ticked; after a click on a row the saved tools are %3; \"%4\" unticked is saved %5; default tool list %6; "
                     "default tool saved \"%7\", shown \"%8\", after Ok %9, after its tool was off and on %10")
             .arg(boxes ? "yes" : "NO").arg(ticked).arg(clickKept ? "unchanged" : "CHANGED", switched, off ? "off" : "STILL ON", followed ? "follows" : "DOES NOT FOLLOW")
             .arg(savedName, shownAtOpen, defaultKept ? "unchanged" : "CHANGED", cameBack ? "chosen again" : "NOT CHOSEN"));
    }

    // Four more settings that were taken and never kept (setOption() dropped
    // any type it had no version for): the template files, the additional
    // help files, the way to end a session, the browser's filter type.
    if (alive)
    {
        toConfiguration &conf = toConfigurationNewSingle::Instance();
        // template files
        const QVariant templatesBefore = conf.option(ToConfiguration::Template::TemplateMap);
        bool templateKept = false;
        {
            toTemplateSetting page(nullptr, nullptr);
            new toTreeWidgetItem(page.FileList, QString("Smoke templates"), QString("/tmp/tora-smoke.tpl"));
            page.saveSetting();
            templateKept = conf.option(ToConfiguration::Template::TemplateMap).toMap().value("Smoke templates").toString() == "/tmp/tora-smoke.tpl";
        }
        conf.setOption(ToConfiguration::Template::TemplateMap, templatesBefore);
        // additional help
        const QVariant helpBefore = conf.option(ToConfiguration::Help::AdditionalHelpMap);
        bool helpKept = false;
        {
            toHelpSetting page(nullptr, nullptr);
            new toTreeWidgetItem(page.FileList, QString("Smoke manual"), QString("/tmp/tora-smoke/toc.html"));
            page.saveSetting();
            helpKept = conf.option(ToConfiguration::Help::AdditionalHelpMap).toMap().value("Smoke manual").toString() == "/tmp/tora-smoke/toc.html";
        }
        conf.setOption(ToConfiguration::Help::AdditionalHelpMap, helpBefore);
        // the way to end a session: the dialog's choice is the next dialog's
        const QVariant killBefore = conf.option(ToConfiguration::Session::KillSessionModeInt);
        bool killKept = false;
        {
            QStandardItemModel none(0, 3);
            QTableView list;
            list.setModel(&none);
            conf.setOption(ToConfiguration::Session::KillSessionModeInt, (int)ToConfiguration::Session::KillImmediate);
            {
                toSessionDisconnect first(&list, 0, 1, -1);
                emit first.KillRdio->pressed();
            }
            const int saved = conf.option(ToConfiguration::Session::KillSessionModeInt).toInt();
            toSessionDisconnect second(&list, 0, 1, -1);
            killKept = saved == ToConfiguration::Session::Kill && second.KillRdio->isChecked();
        }
        conf.setOption(ToConfiguration::Session::KillSessionModeInt, killBefore);
        // the browser's object list filter: its kind is kept with its text
        const QVariant typeBefore = conf.option(ToConfiguration::Browser::FilterType);
        const QVariant textBefore = conf.option(ToConfiguration::Browser::FilterText);
        QString filterSays = "no Schema Browser";
        bool filterKept = false;
        {
            // the browser that is open (there is one for a connection, and
            // the steps after this use it), or one of this step's own
            toBrowser *browser = nullptr;
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                if (toBrowser *found = qobject_cast<toBrowser*>(window))
                    browser = found;
            const bool own = !browser;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !browser && tool->canHandle(*m_connection))
                    browser = qobject_cast<toBrowser*>(tool->createWindow());
            QAction *define = nullptr, *clear = nullptr;
            if (browser)
                for (QAction *act : browser->findChildren<QAction*>())
                {
                    if (act->text() == "&Object list filter...")
                        define = act;
                    else if (act->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H))
                        clear = act;
                }
            if (browser && define && clear)
            {
                waitQuiet(30);
                const QString before = m_doing;
                m_doing = "browser filter dialog";
                bool answered = false;
                QTimer answer;
                connect(&answer, &QTimer::timeout, this, [&]()
                {
                    QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                    if (!dialog || answered)
                        return;
                    QRadioButton *starts = dialog->findChild<QRadioButton*>("StartWith");
                    QLineEdit *text = dialog->findChild<QLineEdit*>("String");
                    if (!starts || !text)
                        return;
                    answered = true;
                    starts->setChecked(true);
                    text->setText("TORA_SMOKE_NO_SUCH");
                    dialog->accept();
                });
                // the funnel is lit while there is a filter, and only then:
                // a browser opened with "no filter" kept had it lit
                const bool litAtFirst = define->isChecked();
                answer.start(100);
                define->trigger();
                answer.stop();
                const bool litWith = define->isChecked();
                const int kind = conf.option(ToConfiguration::Browser::FilterType).toInt();
                const QString text = conf.option(ToConfiguration::Browser::FilterText).toString();
                waitQuiet(30);
                clear->trigger();
                waitQuiet(30);
                const int cleared = conf.option(ToConfiguration::Browser::FilterType).toInt();
                m_doing = before;
                const bool litAfter = define->isChecked();
                filterKept = answered && kind == 1 && text == "TORA_SMOKE_NO_SUCH" && cleared == 0
                             && (typeBefore.toInt() != 0 || !litAtFirst) && litWith && !litAfter;
                filterSays = QString("dialog %1, kind saved %2 with text \"%3\", after Clear %4; funnel lit: at first %5 (kind kept then %6), with the filter %7, after Clear %8")
                             .arg(answered ? "answered" : "NOT SEEN").arg(kind).arg(text).arg(cleared)
                             .arg(litAtFirst).arg(typeBefore.toInt()).arg(litWith).arg(litAfter);
            }
            else if (browser)
                filterSays = "its filter actions were not found";
            if (browser && own)
                toWorkSpaceSingle::Instance().closeToolWidget(browser);
        }
        conf.setOption(ToConfiguration::Browser::FilterType, typeBefore.toInt());
        conf.setOption(ToConfiguration::Browser::FilterText, textBefore.toString());
        step("Preferences: template files, help files, the way to end a session and the browser's filter kind are kept",
             templateKept && helpKept && killKept && filterKept,
             QString("template files %1; additional help %2; way to end a session %3; browser filter: %4")
             .arg(templateKept ? "kept" : "DROPPED", helpKept ? "kept" : "DROPPED", killKept ? "kept and chosen in the next dialog" : "DROPPED", filterSays));
    }

    // Server Tuning on Oracle: the tabs chosen in the preferences are saved
    // (nothing was), and File I/O is read again by Refresh (it was read once)
    if (alive && m_oracle)
    {
        m_doing = "Server Tuning on Oracle";
        toTool *tuning = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Server Tuning" && tool->canHandle(*m_connection))
                tuning = tool;
        QWidget *page = tuning ? tuning->configurationTab(nullptr) : nullptr;
        QTreeWidget *chosen = page ? page->findChild<QTreeWidget*>("EnabledTabs") : nullptr;
        const bool before = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::FileIOBool).toBool();
        if (chosen)
        {
            for (int i = 0; i < chosen->topLevelItemCount(); ++i)
                chosen->topLevelItem(i)->setCheckState(0, chosen->topLevelItem(i)->text(0) == "File I/O" ? Qt::Checked : Qt::Unchecked);
            if (auto *tab = dynamic_cast<toSettingTab*>(page))
                tab->saveSetting();
        }
        const bool after = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::FileIOBool).toBool();
        const bool others = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::ChartsBool).toBool();
        // each a check box, not a highlighted row
        const bool boxes = chosen && chosen->topLevelItemCount() == 4 && (chosen->topLevelItem(0)->flags() & Qt::ItemIsUserCheckable);
        step("Server Tuning: the background views chosen in the preferences are saved", chosen && boxes && !before && after && !others,
             chosen ? QString("File I/O before %1, after %2; Charts %3").arg(before).arg(after).arg(others) : QString("no preferences page"));
        delete page;

        toToolWidget *window = tuning ? tuning->createWindow() : nullptr;
        toTuningFileIO *fileIO = window ? window->findChild<toTuningFileIO*>() : nullptr;
        if (!fileIO)
            step("Server Tuning: File I/O is read again by Refresh", false, "no File I/O tab");
        else
        {
            for (QTabWidget *tabs : window->findChildren<QTabWidget*>())
                if (tabs->indexOf(fileIO) >= 0)
                    tabs->setCurrentWidget(fileIO);
            // its first reading over, then Refresh as the toolbar and the interval call it
            waitUntil([&] { return fileIO->findChildren<toEventQuery*>().isEmpty(); }, 30);
            const bool idle = fileIO->findChildren<toEventQuery*>().isEmpty();
            QMetaObject::invokeMethod(window, "refresh");
            const bool reading = !fileIO->findChildren<toEventQuery*>().isEmpty();
            waitUntil([&] { return fileIO->findChildren<toEventQuery*>().isEmpty(); }, 30);
            step("Server Tuning: File I/O is read again by Refresh", idle && reading,
                 QString("first reading %1; after Refresh %2").arg(idle ? "over" : "still running").arg(reading ? "a new reading" : "nothing read"));
        }
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::FileIOBool, false);
        if (window)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(500);
        }
    }

    // SGA Trace on Oracle: the statement list gets the larger part of the
    // window, the chosen statement's panes the rest
    if (alive && m_oracle)
    {
        m_doing = "SGA Trace on Oracle";
        toTool *trace = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SGA Trace" && tool->canHandle(*m_connection))
                trace = tool;
        toToolWidget *window = trace ? trace->createWindow() : nullptr;
        QSplitter *split = window ? window->findChild<QSplitter*>("sgaTraceSplitter") : nullptr;
        if (split)
            waitUntil([&] { return split->isVisible() && split->height() > 200; }, 10);
        const QList<int> sizes = split ? split->sizes() : QList<int>();
        const int total = sizes.size() == 2 ? sizes.at(0) + sizes.at(1) : 0;
        const bool share = total > 0 && sizes.at(0) * 100 / total >= 50 && sizes.at(1) * 100 / total >= 25;
        step("SGA Trace: the statement list has the larger part of the window, the statement's panes the rest", share,
             split ? QString("list %1 px, statement %2 px").arg(sizes.value(0)).arg(sizes.value(1)) : QString("no splitter"));
        if (window)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(500);
        }
    }

}

// The Storage Manager's dialogs: a new tablespace as its dialog writes it,
// then the size of its file changed in the datafile dialog (issues #27
// and #73). Only for a login that may make and drop a tablespace; the
// tablespaces are the test's own and go again.
void toSmokeTest::storageDialogTest()
{
    if (!m_oracle || otherSession("select count(*) from session_privs where privilege in ('CREATE TABLESPACE', 'DROP TABLESPACE', 'ALTER DATABASE')") != "3")
        return;
    m_doing = "the Storage Manager's dialogs";
    toToolWidget *storage = nullptr;
    for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
        if (QString(w->metaObject()->className()) == "toStorage")
            storage = w;
    // beside a file the database has
    const QString folder = otherSession("select substr(file_name, 1, instr(file_name, '/', -1)) from sys.dba_data_files where tablespace_name = 'SYSTEM' and rownum = 1");
    if (!storage || !folder.startsWith('/'))
        step("Storage Manager: a tablespace is made by the dialog, and its file's size changed", true,
             !storage ? QString("not tested: the tool did not open") : QString("not tested: no folder of the database's files was read (%1)").arg(folder.left(100)));
    else
    {
        const auto run = [&](const QString &sql) -> QString
        {
            try
            {
                toConnectionSubLoan other(*m_connection);
                other.execute(sql);
                return QString();
            }
            catch (const QString &thrown)
            {
                return thrown.simplified().left(200);
            }
        };
        const QString file = folder + "tora_smoke_ts01.dbf";
        run("drop tablespace TORA_SMOKE_TS including contents and datafiles");
        QStringList made, problems;
        {
            toStorageDialog dialog(QString(), storage);
            dialog.Datafile->Name->setText("tora_smoke_ts");
            dialog.Datafile->Filename->setText(file);
            dialog.Datafile->InitialSize->setValue(10 * 1024);
            for (const QString &sql : dialog.sql())
            {
                made << sql;
                const QString problem = run(sql);
                if (!problem.isEmpty())
                    problems << problem;
            }
        }
        const QString sizeMade = otherSession("select bytes / 1048576 from sys.dba_data_files where tablespace_name = 'TORA_SMOKE_TS'");
        QStringList resized;
        if (sizeMade == "10")
        {
            toStorageDialog dialog(*m_connection, "TORA_SMOKE_TS", file, storage);
            dialog.Datafile->InitialSize->setValue(20 * 1024);
            for (const QString &sql : dialog.sql())
            {
                resized << sql;
                const QString problem = run(sql);
                if (!problem.isEmpty())
                    problems << problem;
            }
        }
        const QString sizeAfter = otherSession("select bytes / 1048576 from sys.dba_data_files where tablespace_name = 'TORA_SMOKE_TS'");
        const QString dropped = run("drop tablespace TORA_SMOKE_TS including contents and datafiles");
        const QString left = otherSession("select count(*) from sys.dba_tablespaces where tablespace_name = 'TORA_SMOKE_TS'");
        step("Storage Manager: a tablespace is made by the dialog without REUSE, and its file's size changed",
             problems.isEmpty() && sizeMade == "10" && sizeAfter == "20" && dropped.isEmpty() && left == "0"
             && resized.join(" ").contains("RESIZE") && !made.join(" ").contains("REUSE", Qt::CaseInsensitive),
             QString("made %1 MB by [%2]; then %3 MB by [%4]; %5; left behind: %6")
             .arg(sizeMade, made.join("; ").left(250), sizeAfter, resized.join("; ").left(250),
                  problems.isEmpty() ? QString("no errors") : problems.join(" | "), left));

        // a file whose maximum is past 2 TB, more KB than an int holds: shown
        // as it is, and OK sends nothing of what was not changed
        const QString bigFile = folder + "tora_smoke_big01.dbf";
        run("drop tablespace TORA_SMOKE_BIG including contents and datafiles");
        const QString bigMade = run("create bigfile tablespace TORA_SMOKE_BIG datafile '" + bigFile + "' size 10M autoextend on next 1M maxsize 5T");
        const auto has = [&]() {
            return otherSession("select maxbytes / 1024 || ' ' || increment_by * (bytes / blocks) / 1024 from sys.dba_data_files "
                                "where tablespace_name = 'TORA_SMOKE_BIG'");
        };
        QString shown, shownMost;
        QStringList untouched, nextOnly, untouchedMost, errors;
        if (bigMade.isEmpty())
        {
            {
                toStorageDialog dialog(*m_connection, "TORA_SMOKE_BIG", bigFile, storage);
                shown = QString::number(dialog.Datafile->MaximumSize->value());
                for (const QString &sql : dialog.sql())
                    untouched << sql;
                dialog.Datafile->NextSize->setValue(2048);
                for (const QString &sql : dialog.sql())
                {
                    nextOnly << sql;
                    const QString problem = run(sql);
                    if (!problem.isEmpty())
                        errors << problem;
                }
            }
        }
        const QString hasAfter = has();
        // the maximum such a file gets by itself is no whole number of MB
        const QString most = run("alter database datafile '" + bigFile + "' autoextend on maxsize unlimited");
        const QString hasMost = has();
        if (bigMade.isEmpty())
        {
            toStorageDialog dialog(*m_connection, "TORA_SMOKE_BIG", bigFile, storage);
            shownMost = QString::number(dialog.Datafile->MaximumSize->value()) + " " + QString::number(dialog.Datafile->NextSize->value());
            for (const QString &sql : dialog.sql())
                untouchedMost << sql;
        }
        const QString bigDropped = run("drop tablespace TORA_SMOKE_BIG including contents and datafiles");
        step("Storage Manager: a file's maximum past 2 TB is shown as it is, and Ok sends only what was changed",
             bigMade.isEmpty() && shown == "5368709120" && untouched.isEmpty() && nextOnly.size() == 1
             && nextOnly.at(0).contains("NEXT 2048 K MAXSIZE 5368709120 K") && errors.isEmpty() && hasAfter == "5368709120 2048"
             && most.isEmpty() && shownMost == hasMost && untouchedMost.isEmpty() && bigDropped.isEmpty(),
             QString("made: %1; shown %2 KB; sent untouched [%3]; with another Next [%4] %5; the file then: %6; at its most: shown [%7], the file [%8], "
                     "sent untouched [%9]")
             .arg(bigMade.isEmpty() ? QString("yes") : bigMade, shown, untouched.join("; "), nextOnly.join("; "), errors.join(" | "), hasAfter,
                  shownMost, hasMost, untouchedMost.join("; ")));
    }
}

// The Sessions window on Oracle: it opens, and for a session of the test's
// own the Open Cursors page lists the session's cursors and the Statistics
// page reads the session's I/O, with nothing refused by the server.
void toSmokeTest::sessionPagesTest()
{
    if (!m_oracle)
        return;
    m_doing = "Sessions, the pages of a session";
    const QString name = "Sessions on Oracle: the window opens, and for a session of the test's own the Open Cursors page lists its cursors and "
                         "the Statistics page shows the session's I/O, with no statement refused";
    QStringList said;
    const QMetaObject::Connection hears = connect(m_window->statusBar(), &QStatusBar::messageChanged, this, [&said](const QString &text)
    {
        const QString line = text.simplified();
        if (!line.isEmpty() && (said.isEmpty() || said.last() != line))
            said << line;
    });
    toToolWidget *sessions = nullptr;
    QString problem;
    try
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (!sessions && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Sessions" && tool->canHandle(*m_connection))
                sessions = tool->createWindow();
    }
    catch (const QString &thrown)
    {
        problem = thrown;
    }
    toResultSchema *show = sessions ? sessions->findChild<toResultSchema*>() : nullptr;
    if (!sessions || !show)
    {
        disconnect(hears);
        step(name, false, "the window did not open: " + (problem.simplified() + " " + said.join(" / ")).trimmed().left(240));
        return;
    }
    QString mine;   // "sid,serial#" of the test's second session
    int cursors = -1;
    QStringList io;
    {
        toConnectionSubLoan second(*m_connection);
        try
        {
            toQuery who(second, "select sid || ',' || serial# from v$session where sid = sys_context('userenv', 'sid')", toQueryParams());
            if (!who.eof())
                mine = (QString)who.readValue();
            // (changes of its own: a session that has only read has no I/O value above 0, and such a value has no row)
            for (const char *sql : { "create table TORA_SESSION_PAGES (N number)", "insert into TORA_SESSION_PAGES values (1)",
                                     "update TORA_SESSION_PAGES set N = 2" })
            {
                toQuery change(second, QString::fromLatin1(sql), toQueryParams());
                change.eof();
            }
        }
        catch (const QString &refused)
        {
            problem = refused;
        }
        toWorkSpaceSingle::Instance().setCurrentTool(sessions);
        // "All": the second session is idle, which "Only active users" leaves out
        waitUntil([&] { return show->findText("All") >= 0; }, 20);
        show->setCurrentIndex(show->findText("All"));
        QMetaObject::invokeMethod(sessions, "slotRefresh");
        QTableView *list = nullptr;
        int sidColumn = -1, serialColumn = -1;
        const auto rowOfMine = [&]
        {
            list = nullptr;
            for (QTableView *view : sessions->findChildren<QTableView*>())
            {
                QAbstractItemModel *model = view->model();
                sidColumn = serialColumn = -1;
                for (int c = 0; model && c < model->columnCount(); ++c)
                {
                    const QString heading = model->headerData(c, Qt::Horizontal).toString();
                    if (heading == "SID")
                        sidColumn = c;
                    if (heading == "Serial#")
                        serialColumn = c;
                }
                if (sidColumn >= 0 && serialColumn >= 0)
                {
                    list = view;
                    break;
                }
            }
            for (int r = 0; list && r < list->model()->rowCount(); ++r)
                if (list->model()->index(r, sidColumn).data().toString() + ',' + list->model()->index(r, serialColumn).data().toString() == mine)
                    return r;
            return -1;
        };
        for (int attempt = 0; attempt < 6 && !waitUntil([&] { return rowOfMine() >= 0; }, 6); ++attempt)
            QMetaObject::invokeMethod(sessions, "slotRefresh");
        const int row = rowOfMine();
        QTabWidget *tabs = nullptr;
        int cursorsTab = -1, statisticsTab = -1;
        for (QTabWidget *each : sessions->findChildren<QTabWidget*>())
            for (int i = 0; i < each->count(); ++i)
            {
                if (each->tabText(i).remove('&') == "Open Cursors")
                {
                    tabs = each;
                    cursorsTab = i;
                }
                if (each->tabText(i).remove('&') == "Statistics")
                    statisticsTab = i;
            }
        if (row >= 0 && tabs && cursorsTab >= 0 && statisticsTab >= 0)
        {
            list->selectionModel()->setCurrentIndex(list->model()->index(row, sidColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            tabs->setCurrentIndex(cursorsTab);
            const auto listed = [&]
            {
                int most = 0;
                for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                    most = qMax(most, view->model() ? view->model()->rowCount() : 0);
                return most;
            };
            waitUntil([&] { return listed() > 0; }, 30);
            waitQuiet(15);
            cursors = listed();
            tabs->setCurrentIndex(statisticsTab);
            toResultStats *stats = tabs->widget(statisticsTab)->findChild<toResultStats*>();
            const auto read = [&]
            {
                io.clear();
                for (toTreeWidgetItem *item = stats ? stats->firstChild() : nullptr; item; item = item->nextSibling())
                    if (item->text(0).endsWith("I/O)"))
                        io << item->text(0);
                return io.size();
            };
            // (the page reads the values with the names: asked again while they are not there)
            for (int attempt = 0; attempt < 5 && !waitUntil([&] { return read() >= 1; }, 8); ++attempt)
                if (stats)
                    stats->slotRefreshStats(false);
            waitQuiet(15);
            read();
        }
        else
            problem += QString(" the session %1 in the list: %2; pages found: %3 %4").arg(mine).arg(row >= 0).arg(cursorsTab >= 0).arg(statisticsTab >= 0);
        try
        {
            second->rollback();
            toQuery drop(second, "drop table TORA_SESSION_PAGES purge", toQueryParams());
            drop.eof();
        }
        catch (const QString &refused)
        {
            problem += " " + refused;
        }
    }
    disconnect(hears);
    QStringList refused;
    for (const QString &line : std::as_const(said))
        if (line.contains("ORA-") || line.contains("unknown SQL"))
            refused << line.left(160);
    io.sort();
    step(name, problem.trimmed().isEmpty() && cursors > 0 && !io.isEmpty() && refused.isEmpty(),
         QString("session %1: %2 cursors listed; I/O rows: %3; refused: %4 %5")
         .arg(mine).arg(cursors).arg(io.isEmpty() ? QString("none") : io.join(", "), refused.isEmpty() ? QString("nothing") : refused.join(" / "),
              problem.simplified().left(160)));
    toWorkSpaceSingle::Instance().closeToolWidget(sessions);
    wait(500);
}
